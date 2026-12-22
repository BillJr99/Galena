// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: dPMR conventional voice receive (AMBE+2: digivoice.h)
#pragma once
#include <stdint.h>
typedef struct { uint32_t frames, voice, bad, id, to; uint8_t active; } dpmr_state_t;	// 1.5 (#83): id the caller's own ID, to the called ID (0: not both halves yet)
extern dpmr_state_t dpmr;
void dpmr_start(void);
void dpmr_samples(const int16_t *x, int n);
void dpmr_poll(void);
