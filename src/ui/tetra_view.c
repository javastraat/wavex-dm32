// SPDX-License-Identifier: GPL-3.0-or-later
// TETRA (Digital list): the networks on the air. A band is measured, its strong carriers are tried, and every cell
// found is listed: frequency, network (country and network code), level, and whether it has encryption. OK stays on
// one and shows it in detail; digits type a frequency. It opens on the last cell heard. Receive only, and no voice
// yet (tetra_radio.h)
#include "support_tools.h"
#include "board.h"
#include "chrome.h"
#include "draw.h"
#include "fonts.h"
#include "format.h"
#include "mini.h"
#include "radio.h"
#include "overlay.h"
#include "route.h"
#include "settings.h"
#include "tetra_radio.h"
#include "ui.h"

#define ROWS	5
#define ROW_Y	92
#define ROW_H	38
#define LINES	8			// the detail page's
#define LINE_Y	126
#define LINE_H	18
#define TETRA_LO 380000000u		// what can be typed
#define TETRA_HI 470000000u

static uint8_t detail, failed, typing;
static char typed[10];
static uint32_t chosen;			// listened to since OK, a typed frequency or 0; 0: kept already
// The bands in the order # goes through them (tetra_bands[] has halves of some too)
static const uint8_t order[8] = { 7, 2, 3, 4, 10, 8, 9, 5 };

// What is kept over power-off, in the 8 bytes of the third point of WaveX 1.6 (waypts.c brought those over in 1.7):
// x[246] the band + 1, x[249] 0x7F, x[250..253] the last cell's frequency. The 0x7F makes it no valid latitude
#define KEEP 246
static int kept(void) { return saved.x[KEEP + 3] == 0x7F; }
static uint32_t kept_hz(void)
{
	uint32_t hz = 0;
	if (kept()) memcpy(&hz, &saved.x[KEEP + 4], 4);
	return hz >= TETRA_LO && hz <= TETRA_HI ? hz : 0;
}
static void keep(uint32_t hz)			// hz 0: only the band
{
	uint8_t b[8] = { (uint8_t)(tetra_band() + 1), 0, 0, 0x7F };
	if (!hz) hz = kept_hz();
	memcpy(b + 4, &hz, 4);
	if (memcmp(b, &saved.x[KEEP], 8)) { memcpy(&saved.x[KEEP], b, 8); settings_dirty(); }
}
static int8_t sel, top, shown_n;
static uint32_t since;

static char *put_dbm(char *p, int d) { if (d < 0) { *p++ = '-'; d = -d; } p = put_u(p, (uint32_t)d, 1, ' '); return put_s(p, " dBm"); }
static char *put_net(char *p, int mcc, int mnc) { p = put_u(p, (uint32_t)mcc, 3, '0'); *p++ = '-'; return put_u(p, (uint32_t)mnc, 1, ' '); }
static char *put_band(char *p)
{
	const tetra_band_t *b = &tetra_bands[tetra_band()];
	p = put_u(p, b->lo_hz / 1000000u, 1, ' '); *p++ = '-';
	p = put_u(p, b->hi_hz / 1000000u, 1, ' ');
	return put_s(p, " MHz");
}
static void centre(const font_t *f, int y, int h, const char *s, color_t fg, color_t bg)	// in a card's width, painted once
{
	gfx_text_box(f, CARD_X + 6, y, CARD_W - 12, h, (CARD_W - 12 - gfx_text_w(f, s)) / 2, 0, s, fg, bg);
}

static void row_draw(int i)			// one cell: two lines
{
	char t[48], *p;
	tetra_scan_cell_t c;
	int y = ROW_Y + (i - top) * ROW_H, on = i == sel;
	if (!tetra_found(i, &c)) { gfx_fill(0, y, SAFE_W, ROW_H, C_BG); return; }
	color_t bg = on ? C_SELBG : C_CARD, fg = on ? C_SELTX : C_TEXT, dim = on && SEL_ON ? C_SELTX : C_DIM;
	gfx_round(CARD_X, y, CARD_W, ROW_H - 3, 8, bg, C_BG);
	put_freq(t, c.hz, 4);
	gfx_text(&f_small, CARD_X + 8, y + 2, t, fg, bg);
	put_net(t, c.mcc, c.mnc);
	gfx_text_r(&f_small, CARD_X + CARD_W - 8, y + 2, t, fg, bg);
	p = put_dbm(t, c.dbm); if (c.sysinfo) { p = put_s(p, "  LA "); put_u(p, c.la, 1, ' '); }
	gfx_text(&f_tiny, CARD_X + 8, y + 19, t, dim, bg);
	gfx_text_r(&f_tiny, CARD_X + CARD_W - 8, y + 19, !c.sysinfo ? "not known" : c.air_enc ? "encryption" : "clear", on && SEL_ON ? C_SELTX : !c.sysinfo ? C_DIM : c.air_enc ? C_ORANGE : C_GREEN, bg);
}
static void rows_draw(void)
{
	int n = 0; tetra_scan_cell_t c;
	while (tetra_found(n, &c)) n++;
	shown_n = (int8_t)n;
	if (sel >= n) sel = (int8_t)(n ? n - 1 : 0);
	if (sel < top) top = sel;
	if (sel >= top + ROWS) top = (int8_t)(sel - ROWS + 1);
	for (int i = 0; i < ROWS; i++) row_draw(top + i);
	scroll_bar(ROW_Y, ROWS * ROW_H - 3, top, ROWS, n);
}
static void list_head(void)			// what the search does now
{
	char t[48], *p;
	tetra_view_t v; tetra_view(&v);
	int pc = v.scan_percent;
	if (v.scan == TETRA_SCAN_LEVELS) { p = put_s(t, "Measuring  "); p = put_u(p, (uint32_t)pc, 1, ' '); put_s(p, " %"); }
	else if (v.scan == TETRA_SCAN_TRYING) { p = put_s(t, "Trying "); p = put_freq(p, v.hz, 4); p = put_s(p, "  "); p = put_u(p, (uint32_t)pc, 1, ' '); put_s(p, " %"); }
	else if (v.scan == TETRA_SCAN_DONE) { if (shown_n) { p = put_u(t, (uint32_t)shown_n, 1, ' '); put_s(p, shown_n == 1 ? " cell found" : " cells found"); } else put_s(t, "No cell found"); }
	else put_s(t, shown_n ? "Search stopped" : "*: search this band");
	centre(&f_small, 56, 18, t, C_TEXT, C_BG);
	int w = v.scan == TETRA_SCAN_LEVELS || v.scan == TETRA_SCAN_TRYING ? CARD_W * pc / 100 : 0;
	gfx_fill(CARD_X, 80, w, 4, C_BLUE);
	gfx_fill(CARD_X + w, 80, CARD_W - w, 4, C_CARD);
}

static void detail_line(int i, const char *name, const char *value, color_t c)
{
	int y = LINE_Y + i * LINE_H;
	gfx_text_box(&f_tiny, CARD_X + 8, y, 84, LINE_H, 0, 1, name, C_DIM, C_CARD);
	int w = CARD_W - 16 - 84;
	gfx_text_box(&f_tiny, CARD_X + 92, y, w, LINE_H, w - gfx_text_w(&f_tiny, value), 1, value, c, C_CARD);
}
static void detail_draw(void)
{
	char t[48], *p;
	tetra_view_t v; tetra_view(&v);
	if (v.cell) put_net(t, v.mcc, v.mnc); else put_s(t, v.state == TETRA_LOST ? "No TETRA here" : "Listening...");
	centre(v.cell ? &f_big : &f_med, 62, 34, t, v.cell ? C_GREEN : C_DIM, C_CARD);
	p = put_freq(t, v.hz, 4); put_s(p, " MHz");
	centre(&f_small, 100, 20, t, C_TEXT, C_CARD);
	put_dbm(t, v.rssi_dbm); detail_line(0, "Signal", t, C_TEXT);
	if (v.quality == 0xFF) put_s(t, "-"); else { p = put_u(t, v.quality, 1, ' '); put_s(p, " %"); }
	detail_line(1, "Quality", t, v.quality == 0xFF ? C_DIM : v.quality >= 80 ? C_GREEN : C_ORANGE);
	detail_line(2, "Encryption", !v.sysinfo ? "not known" : v.air_enc ? "yes" : "no", !v.sysinfo ? C_DIM : v.air_enc ? C_ORANGE : C_GREEN);
	if (v.sysinfo) put_u(t, v.la, 1, ' '); else put_s(t, "-");
	detail_line(3, "Area (LA)", t, C_TEXT);
	if (v.cell) put_u(t, v.cc, 1, ' '); else put_s(t, "-");
	detail_line(4, "Colour code", t, C_TEXT);
	if (v.sysinfo) put_freq(t, v.main_hz, 4); else put_s(t, "-");
	detail_line(5, "Main carrier", t, C_TEXT);
	p = t; { int o = v.off_hz; if (o < 0) { *p++ = '-'; o = -o; } p = put_u(p, (uint32_t)o, 1, ' '); } put_s(p, " Hz");
	detail_line(6, "Offset", t, C_TEXT);
	p = put_u(t, (uint32_t)tetra_load(), 1, ' '); p = put_s(p, " %, lost "); p = put_u(p, tetra_lost(), 1, ' '); if (tetra_flip(0)) put_s(p, ", flip");
	detail_line(7, "Decoder", t, C_DIM);
}

static int has_dot(void) { for (int i = 0; typed[i]; i++) if (typed[i] == '.') return 1; return 0; }
static void typing_draw(int full)
{
	char t[16]; int dot = has_dot(), n = 0;
	if (full) {
		app_title("TETRA frequency");
		gfx_round(CARD_X, 90, CARD_W, 90, 14, C_CARD, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 152, "380 to 470 MHz", C_DIM, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 286, "OK: listen    Back: delete", C_DIM, C_BG);
	}
	for (int i = 0; typed[i]; i++) { if (i == 3 && !dot) t[n++] = '.'; t[n++] = typed[i]; }	// (three digits of MHz)
	t[n] = 0;
	centre(&f_big, 108, 34, t, C_TEXT, C_CARD);
}
static void page_draw(void)
{
	char t[32], *p;
	if (failed) {
		app_title("TETRA");
		empty_card_at(110, 0, C_ORANGE, "Can't start", "The receiver is busy", "or not as expected");
		return;
	}
	if (typing) { typing_draw(1); return; }
	if (detail) {
		app_title("TETRA cell");
		gfx_round(CARD_X, 54, CARD_W, LINE_Y + LINES * LINE_H + 8 - 54, 14, C_CARD, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 286, "*: search    Back: list    1-9: type MHz", C_DIM, C_BG);
		detail_draw();
		return;
	}
	p = put_s(t, "TETRA "); put_band(p);
	app_title(t);
	gfx_text_c(&f_tiny, SAFE_W / 2, 281, "*: again   #: band   0: this channel", C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 294, "Or type a frequency", C_DIM, C_BG);
	rows_draw();
	list_head();
}

void tetra_draw(void) { page_draw(); }

static void find(void) { detail = typing = 0; chosen = 0; sel = top = 0; tetra_find(); page_draw(); }
static void listen(uint32_t hz) { tetra_listen(hz); chosen = hz; detail = 1; typing = 0; page_draw(); }
void tetra_open(void)			// (the screen is drawn by the caller)
{
	uint32_t hz = kept_hz();
	detail = typing = 0; since = 0; sel = top = 0; chosen = 0;
	if (kept()) tetra_set_band(saved.x[KEEP] - 1);
	else {					// nothing kept yet: the band the channel is in, but not 70 cm (a DMR channel)
		uint32_t at = radio_tetra_vfo();
		for (unsigned i = 0; i < sizeof order; i++) {
			const tetra_band_t *b = &tetra_bands[order[i]];
			if (order[i] != 10 && at >= b->lo_hz && at < b->hi_hz) { tetra_set_band(order[i]); break; }
		}
	}
	failed = !radio_tetra(1);
	if (failed) return;
	if (hz) { tetra_listen(hz); detail = 1; }
	else tetra_find();
}
void tetra_leave(void) { radio_tetra(0); }
int tetra_back(void)				// 1: a digit less, or from a cell back to the list
{
	if (failed) return 0;
	if (typing) {
		size_t n = strlen(typed);
		if (n > 1) { typed[n - 1] = 0; typing_draw(0); } else { typing = 0; page_draw(); }
		return 1;
	}
	if (!detail) return 0;
	detail = 0; page_draw();
	return 1;
}

static void typing_key(int k)
{
	size_t n = strlen(typed);
	if (k >= K_0 && k <= K_9 && n < sizeof typed - 1) { typed[n] = (char)('0' + k - K_0); typed[n + 1] = 0; }
	else if (k == K_STAR && n < sizeof typed - 1 && !has_dot()) { typed[n] = '.'; typed[n + 1] = 0; }
	else if (k == K_OK) {
		uint32_t hz = ui_parse_mhz(typed);
		if (hz < TETRA_LO || hz > TETRA_HI) { ui_toast("TETRA: 380 to 470 MHz"); return; }
		listen(hz);
		return;
	}
	typing_draw(0);
}
void tetra_key(int k)
{
	tetra_scan_cell_t c;
	if (failed) return;
	if (typing) { typing_key(k); return; }
	if (k >= K_1 && k <= K_9) { typed[0] = (char)('0' + k - K_0); typed[1] = 0; typing = 1; page_draw(); return; }
	if (k == K_STAR) { find(); return; }
	if (k == K_0) { listen(radio_tetra_vfo()); return; }
	if (detail) {
		if (k == K_HASH) { tetra_flip(1); detail_draw(); }	// a test, in the guide only
		return;
	}
	if ((k == K_UP || k == K_DOWN) && shown_n) {
		sel = (int8_t)((sel + (k == K_DOWN ? 1 : shown_n - 1)) % shown_n);
		rows_draw();
	}
	else if (k == K_OK && tetra_found(sel, &c)) listen(c.hz);
	else if (k == K_HASH) {
		unsigned i = 0;
		while (i < sizeof order && order[i] != tetra_band()) i++;
		tetra_set_band(order[(i + 1) % sizeof order]);
		keep(0);
		find();
	}
}

void tetra_tick(uint32_t ms)
{
	tetra_view_t v; tetra_scan_cell_t c;
	if (failed) return;
	if ((since += ms) < 250) return;
	since = 0;
	if (!tetra_view(&v)) { tetra_open(); page_draw(); return; }	// (the PC or an alert had the radio meanwhile)
	if (chosen && v.cell && !v.scan) { keep(chosen); chosen = 0; }	// a network is there: TETRA opens on it next time
	if (typing) return;
	if (detail) { detail_draw(); return; }
	if (tetra_found(shown_n, &c) || (shown_n && !tetra_found(shown_n - 1, &c))) rows_draw();
	list_head();
}
