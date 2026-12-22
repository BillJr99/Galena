// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the GPS track logger (1.1), see track.c
#pragma once
#include <stdint.h>
void track_set(uint32_t every_s);	// log a point every this many seconds with a fix (0 off)
uint32_t track_every(void);
void track_tick(uint32_t ms);
void track_flush(void);			// what is still in memory, to the flash (power off)
uint32_t track_points(void);
void track_clear(void);
