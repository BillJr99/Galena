// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 1.8: the received messages (inbox, pager pages) kept over power-off (msgkeep.c)
#pragma once
#include <stdint.h>
void msgkeep_load(void);		// at power-on, after the lists are cleared
void msgkeep_tick(uint32_t ms);		// from the main loop: writes a list a minute after it last changed
void msgkeep_flush(void);		// at power-off: what has changed, written now
