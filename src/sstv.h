// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: SSTV receive from the FM audio (8 kHz). Martin M1/M2, Scottie S1/S2/DX, PD 50/90/120/180,
// SC2 60/120/180, Robot 24/36/72, B&W 8/12, the mode found from the line length.
#pragma once
#include <stdint.h>
#define SSTV_W 220			// the picture on the screen: 220 x 176 (320 x 256 scaled)
#define SSTV_H 176
void sstv_reset(void);
void sstv_samples(const int16_t *x, int n);
const char *sstv_mode(void);		// the picture's mode ("" before the first)
int sstv_busy(void);			// a picture is coming in
int sstv_pct(void);			// how much of it (0..100)
uint32_t sstv_count(void);		// pictures received whole
int sstv_new(void);			// something to show changed since the last call
// the UI draws: rows y0..y1-1 of the picture, SSTV_W pixels (RGB565)
void sstv_row(const uint16_t *px, int y0, int y1);
