// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: FLEX pager decoding (1600 bps, 2-level FSK: the Dutch P2000 on 169.650 MHz) from the receive audio
#pragma once
#include <stdint.h>
extern uint32_t flex_syncs;	// frames found: a sync word and a good frame information word
int flex_busy(void);	// inside a frame (synced)
void flex_samples(const int16_t *s, int n);	// 8 kHz audio; the pages go to the pager list (pocsag.h)
