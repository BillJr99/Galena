// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: NXDN 4800 (NXDN48) receive: frames from the 4FSK demodulator, voice in AMBE+2 (digivoice.h)
#pragma once
#include <stdint.h>
typedef struct { uint8_t group; uint16_t src, dst, chan, ofn; } nxdn_grant_t;	// Type-C VCALL_ASSGN (channel: 10 bits; ofn: DFA)
typedef struct { uint32_t frames, voice, bad_lich, bad_frames, ids, cac_ok, cac_bad; uint8_t ran, active, group; uint16_t src, dst;
		 nxdn_grant_t gq[4]; volatile uint32_t gq_h, gq_t; } nxdn_state_t;
extern nxdn_state_t nxdn;
void nxdn_start(void);
void nxdn_start_rate(int r9600);		// 4800 (0) or 9600 bit/s			// the demodulator on the NXDN48 profile
void nxdn_samples(const int16_t *x, int n);
void nxdn_poll(void);			// main loop: voice frames to the speaker
