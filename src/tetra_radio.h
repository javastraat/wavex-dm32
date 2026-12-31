// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: TETRA receive, networks only (the cells of a band, or one cell). The decoder is src/tetra/ (M17Forge
// contributors, EA1NK, lyra XE1POC: see src/tetra/THIRD_PARTY). It runs in the voice codec's memory, so there is no
// digital voice while it is on, and nothing transmits. An encrypted cell is shown as encrypted; nothing here opens it
#pragma once
#include <stdint.h>
#include "tetra/tetra_scan.h"

int radio_tetra(int on);		// radio.c: the receiver to TETRA and back; 0 if it can't
uint32_t radio_tetra_vfo(void);		// radio.c: the channel's or VFO's receive frequency

int tetra_start(void);			// (radio_tetra's: the memory, the RF chip and the tap)
void tetra_stop(void);
void tetra_poll(void);			// every main loop pass while it is on

int tetra_band(void);			// tetra_bands[]
void tetra_set_band(int band);
void tetra_find(void);			// list the cells of the band
void tetra_listen(uint32_t hz);		// stay on a carrier
int tetra_found(int i, tetra_scan_cell_t *c);	// the cells listed, the strongest first; 0 past the end
int tetra_view(tetra_view_t *v);	// 0: not running
int tetra_load(void);			// the decoder's share of the CPU in the last second, percent
uint32_t tetra_lost(void);		// samples lost since the start, in blocks of 8 ms
int tetra_flip(int change);		// the discriminator upside down, as a test; returns how it is
