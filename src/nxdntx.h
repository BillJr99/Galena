// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: NXDN transmit (conventional, EHR voice at 4800 or 9600 bit/s): preamble, the call's first frame
// (VCALL in FACCH1), superframes with the VCALL in the SACCH and voice in the VCH, the release frame (TX_REL).
// Symbols go to the physical layer (phy.c) at 4800 a second: at 4800 bit/s each one twice.
#pragma once
#include <stdint.h>

typedef struct { uint16_t src, dst; uint8_t group, ran, rate9600; } nxdntx_cfg_t;
typedef struct { uint32_t frames, voice, silence; } nxdntx_stats_t;
extern nxdntx_stats_t nxdntx_stats;

void nxdntx_start(const nxdntx_cfg_t *c);
void nxdntx_pcm(const int16_t *x, int n);	// microphone (interrupt)
void nxdntx_poll(void);				// main loop: encode, build frames
void nxdntx_stop(void);
int nxdntx_chunk(uint8_t out[36]);		// physical layer interrupt: 1 / 2 (last) / 0
