// SPDX-License-Identifier: GPL-3.0-or-later
// A made-up TETRA cell as the 32 kHz tap gives it, for the simulator (SIM_TETRA in sim/sim_hw.c). The bursts are built
// as in tetra_test.c (Copyright (c) 2026 M17Forge contributors, EA1NK); no real network is in here.
//   tetra_gen file mcc mnc colour area carrier(25 kHz steps) offset(0..3) encryption(0/1) hiss(kHz) [s]
// s: a carrier with sync bursts only, its SYSINFO in their second half
#include <stdio.h>
#include "tetra_signal.h"

#define BURSTS 288			// four multiframes: 4.08 s, played round
static uint8_t tx[BURSTS * 510];
static int16_t pcm[BURSTS * 510];
static uint32_t ntx, code;
// What the radio's receive chain does to the signal, upside down too: the inverse of tetra_radio.c's wide_eq (least
// squares, 32 taps at 32 kHz), so that filter is tested with it
static const int16_t chain[32] = { -62, 403, -501, -660, -391, -1871, -11053, -17688, -7536, 3104, -4691, 4076, -5519, 5449,
	-5391, 4640, -3786, 2704, -1738, 661, 309, -1140, 1759, -2180, 2379, -2395, 2241, -1979, 1572, -1205, 741, -717 };

static void aach(unsigned v, uint8_t *b)	// the access assignment, Reed-Muller (30,14)
{
	static const uint16_t row[14] = { 0x9B60, 0x2DE0, 0xFC20, 0xE03C, 0x983A, 0x5436, 0x2C2E, 0xFFDF, 0x8339, 0x42B5, 0x21AD,
		0x1273, 0x096B, 0x04E7 };
	uint16_t p = 0;
	for (unsigned i = 0; i < 14; i++) { b[i] = (v >> (13 - i)) & 1u; if (b[i]) p ^= row[i]; }
	bits_put(b, 14, p, 16);
	scramble(b, 30, code);
}
static uint8_t *burst_new(void)
{
	uint8_t *b = tx + ntx;
	for (unsigned i = 0; i < 510; i++) b[i] = rnd() & 1u;
	ntx += 510;
	return b;
}
int main(int c, char **v)
{
	if (c < 10) { fprintf(stderr, "tetra_gen file mcc mnc colour area carrier offset encryption hiss\n"); return 2; }
	unsigned mcc = (unsigned)atoi(v[2]), mnc = (unsigned)atoi(v[3]), cc = (unsigned)atoi(v[4]);
	uint8_t si[124] = { 0 };
	code = ((mcc << 20 | mnc << 6 | cc) << 2) | 3u;
	bits_put(si, 0, 2, 2);			// broadcast, SYSINFO
	bits_put(si, 4, (uint32_t)atoi(v[6]), 12);
	bits_put(si, 16, 4, 4);			// 400 MHz band
	bits_put(si, 20, (uint32_t)atoi(v[7]), 2);
	bits_put(si, 82, (uint32_t)atoi(v[5]), 14);
	bits_put(si, 122 - 0, (uint32_t)atoi(v[8]), 1);	// the BS service details' air interface encryption bit
	for (unsigned i = 0; i < BURSTS; i++) {
		unsigned tn = i % 4 + 1, fn = i / 4 % 18 + 1, mn = i / 72 + 1;
		uint8_t *b = burst_new(), a[30], d[60] = { 0 };
		if (c > 10 || (tn == 1 && i % 8 == 0)) {
			bits_put(d, 4, cc, 6); bits_put(d, 10, tn - 1, 2); bits_put(d, 12, fn, 5); bits_put(d, 17, mn, 6);
			bits_put(d, 31, mcc, 10); bits_put(d, 41, mnc, 14);
			encode(d, 120, 11, 3, b + 94);
			encode(si, 216, 101, code, b + 282);
			train(b + 214, 0x30673A7067ull, 38);
			continue;
		}
		encode(si, 216, 101, code, b + 14);
		encode(si, 216, 101, code, b + 282);
		aach(0, a);
		memcpy(b + 230, a, 14); memcpy(b + 266, a + 14, 16);
		train(b + 244, 0x1E90DEu, 22);
	}
	unsigned n = modulate(tx, ntx, NULL, NULL, 0, pcm, 1200, 300, atof(v[9]));
	static int16_t out[BURSTS * 510];
	for (unsigned i = 0; i < n; i++) {	// (round and round: the start follows the end)
		double y = 0;
		for (unsigned k = 0; k < sizeof chain / sizeof *chain; k++) y += (double)pcm[(i + n - k) % n] * chain[k] / 16384;
		out[i] = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
	}
	FILE *f = fopen(v[1], "wb");
	if (!f || fwrite(out, 2, n, f) != n) { perror(v[1]); return 1; }
	return fclose(f) != 0;
}
