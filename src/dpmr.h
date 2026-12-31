// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: dPMR conventional voice receive (AMBE+2 through the codec)
#pragma once
#include <stdint.h>
// Frames 0 and 1 carry the called ID, frames 2 and 3 the caller ID. Both are 24 bits.
// cc is the channel code (-1 until received), fmt the call's format (0 a
// call to all, 1 peer to peer), heads the headers read, ends the end frames
typedef struct { uint32_t frames, voice, bad, id, to; uint8_t active; int8_t cc; uint8_t fmt; uint32_t heads, ends; } dpmr_state_t;
extern dpmr_state_t dpmr;
void dpmr_start(void);
void dpmr_samples(const int16_t *x, int n);
void dpmr_poll(void);
