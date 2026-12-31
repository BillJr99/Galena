// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: decoded digital voice to the speaker, through the modem's prompt FIFO (DMR, NXDN, P25)
#pragma once
#include <stdint.h>
void voice_init(void);			// the 2 ms feeder timer (once)
int voice_room(void);			// room for another 160-sample frame
void voice_out(const int16_t *pcm);	// one 20 ms frame; playing starts after two are queued
void voice_idle_check(void);		// stops the speaker 200 ms after the last frame
void voice_stop(void);
void voice_agc(int on);			// Settings > Digital level: automatic gain on
void voice_gain_db(int db);		// EA7JRS (#76): the fixed gain with the AGC off, -6 .. +12 dB in steps of 3
// 1.7: the channel's receive filters (radio.c): 0 = the call now on the air doesn't play there (another NAC, RAN,
// DG-ID or CAN, or another talk group on a selective channel). Weak, so a decoder built on its own plays everything
extern int (*voice_gate)(void) __attribute__((weak));
static inline int voice_gated(void) { return &voice_gate && voice_gate && !voice_gate(); }
