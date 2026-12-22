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
