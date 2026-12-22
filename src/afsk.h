// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32 APRS: the 1200 baud AFSK (Bell 202) demodulator on the HR_C7000's 8 kHz receive audio. WaveX's mark and
// space correlators, now followed by two slicers, each with its own bit clock and decoder (ax25.h): one with the
// threshold halfway between the mark and space levels (AX.25, FX.25 and IL2P), one with it a quarter of the gap higher
// (plain AX.25), which reads audio where the 2200 Hz tone comes out louder than the 1200 Hz one (little or no
// de-emphasis): in the tests it took 44 frames of 60 there against 6. A lower one found nothing more. EA7JRS: a third
// (plain AX.25) reads each tone against its own level, for audio with de-emphasis, where 2200 Hz comes out weaker (WA8LMF
// TNC Test CD, its de-emphasised track at 8 kHz: 520 frames -> 751). A frame found by more than one is handed over once.
// Pure C: the tests feed it synthetic audio on the PC.
#pragma once
#include <stdint.h>
#include "ax25.h"

#ifndef AFSK_SLICERS
#define AFSK_SLICERS 3		// (at most 5: the offsets in afsk.c; the third reads the high-passed audio)
#endif
typedef void (*afsk_frame_fn)(const uint8_t *frame, int len, int kind, int fixed);
void afsk_init(afsk_frame_fn cb);
void afsk_samples(const int16_t *x, int n);	// 8 kHz receive audio
typedef struct { uint32_t frames[3], fixed, dupes; } afsk_stats_t;	// by kind (RXK_*), corrected, found twice
extern afsk_stats_t afsk_stats;
int afsk_busy(void);		// 1.5: a packet is coming in now (its flags, then its bits; until 150 ms of audio after)
