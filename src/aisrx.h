// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32, Tools > Ships AIS: the ships around, from their AIS transmissions on 161.975 and 162.025 MHz
// (ais.c, fsk9600.c). Receive only: nothing here keys a transmitter. The 9600 bit/s GMSK needs the discriminator
// from near 0 Hz to about 5 kHz, so the app runs on the wide tap (src/widetap.c) and never on the 8 kHz voice-band
// tap. ITU-R M.1371-5 annex 8. Receiver and messages: Copyright (c) 2026 The RadioFoundry Authors (MIT, from
// M17Forge).
#pragma once
#include <stdint.h>
#include "ais.h"

#define AIS_SHIPS	16u		// the list: the nearest heard, its messages joined
#define AIS_DWELL_MS	20000u		// a position report is at most every 10 s (every 2 s at sea): hear each channel

typedef struct {
	ais_msg_t m;			// all it has said, joined
	uint32_t ms;			// last heard (board_ticks)
	uint16_t heard;
} ais_ship_t;

// The receiver's state, in the shared dvmem (the sort works on this copy: no other static RAM)
typedef struct {
	ais_ship_t ship[AIS_SHIPS];
	uint32_t nship, frames, bad;
	uint32_t ms;			// board_ticks of the last frame, for the order
	uint8_t chan;			// 0 A, 1 B
	uint8_t running;		// the wide tap is on
	uint8_t refused;		// the wide tap would not open
} ais_rx_t;

// 1: the app is listening (the wide tap is on, the receiver built). 0: leave it
int ais_open(int listen);
void ais_samples(const int16_t *s, int n);	// the wide tap's samples
const ais_ship_t *ais_ship(int i);	// the list, last heard first, 0 past the end
int ais_refuse(void);			// 0 listening, else 1 (the wide tap would not open)
int ais_running(void);			// 1 the receiver is built on the wide tap
void ais_tick(uint32_t ms);			// the two channels in turn
