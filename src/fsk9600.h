// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The RadioFoundry Authors (core/data9600/fsk9600.c, MIT, from M17Forge), ported here by William
// Mongan. 9600 bit/s two-level FSK receive on discriminator samples: AIS (ITU-R M.1371: GMSK, BT 0.4, NRZI, no
// scrambler). Ends in HDLC frames with the FCS (hdlc.h).
//
// The tap must be flat from near DC to about 5 kHz, so a voice-band tap of 8 kHz can't feed it: this takes the 32 kHz
// wide tap (c7_wide_open). The receive filter is only worked out at each bit's center and edge: two 16-tap sums a
// bit, so the cost hardly depends on the tap's rate. Both ways up decode: NRZI doesn't care which level is high.
// Integer only. No RTOS, no board.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "hdlc.h"

#define FSK9600_BAUD		9600u
#define FSK9600_RATE_MIN	24000u
#define FSK9600_RATE_MAX	48000u
#define FSK9600_TAPS		16u
#define FSK9600_PHASES		16u
#define FSK9600_HIST		32u	// samples kept, a power of two
#define FSK9600_WIN		24u	// bits the slicing level is found over: under AIS's lead-in of 32

// A frame whose FCS checks, without the FCS. ctx as given to fsk9600_init
typedef void (*fsk9600_frame_fn)(const uint8_t *frame, size_t n, void *ctx);

typedef struct {
	int16_t taps[FSK9600_PHASES][FSK9600_TAPS];	// the receive filter at the tap's rate, Q15
	int16_t hist[FSK9600_HIST];
	uint32_t n;			// samples taken
	uint32_t half;			// half a bit in samples, Q16
	uint32_t wait;			// samples from now to the next half-bit point, Q16
	bool edge;			// the next point is an edge (else a center)
	int32_t center, mid;		// the filter at the last center, and at the edge after it
	int32_t dc;			// the slicing level
	int32_t win[FSK9600_WIN];	// the last centers
	hdlc_dec_t hdlc;
	fsk9600_frame_fn fn;
	void *ctx;
	uint32_t bits, frames;		// counters
	uint32_t rate;			// the rate the filter was built for, 0 none
} fsk9600_t;

// False when the rate is out of range
bool fsk9600_init(fsk9600_t *d, uint32_t rate_hz, fsk9600_frame_fn fn, void *ctx);
void fsk9600_rx(fsk9600_t *d, const int16_t *s, size_t n);
uint32_t fsk9600_rate(const fsk9600_t *d);	// the rate the filter was built for, 0 none
