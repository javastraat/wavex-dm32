// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: TETRA receive on the radio (tetra_radio.h). The 2 ms timer collects the discriminator's 32 kHz samples
// (c7000.c), the main loop decodes them and tunes. The search and the order of the work follow M17Forge's
// radio_tetra.c (Copyright (c) 2026 M17Forge contributors, lyra XE1POC), without its tasks
#include "tetra_radio.h"
#include "board.h"
#include "c7000.h"
#include "codec.h"
#include "mini.h"
#include "rf.h"

#define RATE		32000u
#define COUNTS_KHZ	1200u		// the discriminator's samples, a kHz of deviation (FM_DEV_COEF 0x40A25)
#define RING		16384u		// half a second: a screen redraw holds the main loop
#define BLOCK		128
#define PASS		16		// blocks a pass at most (64 ms of signal), so the keys and the screen get their turn
#define SCAN_MS		20u		// the search and the level

typedef struct {
	tetra_rx_t rx;
	tetra_scan_t scan;
	int16_t ring[RING];
} mem_t;

static mem_t *mem;			// in the codec's memory; 0: off
static uint32_t want_hz, tuned_hz, ticked, span, work;
static uint8_t load, flip;
static uint8_t band = 4;		// 420-430 MHz

// The receive chain's inverse up to 9 kHz (the IF filter and the tap's own low-pass), 16 taps at 32 kHz: M17Forge's,
// fitted on TETRA carriers' own symbols
static const int16_t wide_eq[16] = { 691, -2510, 4512, -4832, 2921, 3821, -13069, 17,
	3362, -3634, 3119, -1440, 297, 285, -305, 128 };

static void on_tune(void *ctx, uint32_t hz) { (void)ctx; want_hz = hz; }

static void retune(void)
{
	if (!want_hz || want_hz == tuned_hz) return;
	tuned_hz = want_hz;
	rf_quick_tune(tuned_hz);
	c7_wide_flush();
}

int tetra_start(void)
{
	uint32_t size = 0;
	if (mem) return 1;
	mem_t *m = codec_lend(&size);
	if (size < sizeof *m) { codec_start(); return 0; }
	memset(m, 0, sizeof *m);
	want_hz = tuned_hz = tetra_bands[band].lo_hz;
	if (!tetra_rx_open(&m->rx, RATE, COUNTS_KHZ, wide_eq, 16, on_tune, 0)) { codec_start(); return 0; }
	(void)tetra_scan_set_band(&m->scan, tetra_bands[band].lo_hz, tetra_bands[band].hi_hz);
	rf_wide(tuned_hz);
	if (!c7_wide_start(m->ring, RING)) { codec_start(); return 0; }
	ticked = millis(); span = board_ticks(); work = 0; load = 0;
	mem = m;
	return 1;
}

void tetra_stop(void)
{
	if (!mem) return;
	c7_wide_stop();			// (first: the interrupt writes into this memory)
	mem = 0;
	codec_start();
}

void tetra_poll(void)
{
	int16_t x[BLOCK];
	if (!mem) return;
	uint32_t t0 = board_ticks();
	for (int k = 0; k < PASS && c7_wide_take(x, BLOCK); k++) {
		if (flip) for (int i = 0; i < BLOCK; i++) x[i] = (int16_t)(x[i] == -32768 ? 32767 : -x[i]);
		tetra_rx_samples(&mem->rx, x, BLOCK);
		if (want_hz != tuned_hz) break;		// the rest is the old carrier's
	}
	retune();
	uint32_t now = millis();
	if (now - ticked >= SCAN_MS) {
		ticked = now;
		tetra_scan_tick(&mem->scan, &mem->rx, now, (int16_t)rf_level());
		retune();
	}
	uint32_t t1 = board_ticks();
	work += t1 - t0;
	if (t1 - span >= 1000u * TICK_MS) {
		load = (uint8_t)(work / ((t1 - span) / 100u));
		span = t1; work = 0;
	}
}

int tetra_band(void) { return band; }
void tetra_set_band(int b)
{
	band = (uint8_t)(b < 0 ? TETRA_BANDS - 1 : b >= (int)TETRA_BANDS ? 0 : b);
	if (mem) (void)tetra_scan_set_band(&mem->scan, tetra_bands[band].lo_hz, tetra_bands[band].hi_hz);
}
void tetra_find(void) { if (mem) { tetra_scan_cells(&mem->scan, &mem->rx, millis()); retune(); } }
void tetra_listen(uint32_t hz)
{
	if (!mem || !hz) return;
	tetra_scan_stop(&mem->scan);
	mem->scan.stay = true;		// no search by itself when nothing is there
	tetra_rx_start(&mem->rx, hz, millis());
	retune();
}
int tetra_found(int i, tetra_scan_cell_t *c)
{
	if (!mem || i < 0 || i >= mem->scan.found_n) return 0;
	*c = mem->scan.found[i];
	return 1;
}
int tetra_view(tetra_view_t *v)
{
	if (!mem) { memset(v, 0, sizeof *v); return 0; }
	tetra_rx_view(&mem->rx, v);
	v->scan = mem->scan.phase;
	v->scan_percent = mem->scan.percent;
	v->listing = mem->scan.listing;
	v->band = band;
	return 1;
}
int tetra_load(void) { return load; }
uint32_t tetra_lost(void) { return c7_wide_lost; }
int tetra_flip(int change) { if (change) flip ^= 1; return flip; }
