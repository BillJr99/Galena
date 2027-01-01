// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: P25 Phase 1 transmit, the data units: header, LDU1 / LDU2 in turn with the voice, the terminator.
// The main loop encodes the microphone (IMBE) and builds units into a symbol queue; the physical layer's slot
// interrupt takes 144 symbols (36 bytes, one 30 ms slot) at a time.
#pragma once
#include <stdint.h>

typedef struct {
	uint16_t nac;
	uint32_t dst;		// a talkgroup (group) or a unit ID
	uint32_t src;		// this radio's unit ID
	uint8_t group;		// 1 group call, 0 unit to unit
	uint8_t ss;		// status symbols: 2 to a repeater / unknown, 0 talkaround
	const char *name;		// our name in the low speed data ("" none): the channel's talker alias switch
} p25tx_cfg_t;

typedef struct { uint32_t units, frames, silence, late, rescued; } p25tx_stats_t;	// rescued: LDUs the slot interrupt built (1.4)
extern p25tx_stats_t p25tx_stats;

void p25tx_start(const p25tx_cfg_t *cfg);	// the header goes in the queue
void p25tx_pcm(const int16_t *x, int n);	// microphone samples (8 kHz), any count
void p25tx_poll(void);				// main loop: encode, build the next LDU when the queue runs low
void p25tx_stop(void);				// finish: the terminator follows what is queued
int p25tx_chunk(uint8_t out[36]);		// interrupt: 1 a chunk, 2 the last one, 0 nothing ready
int p25tx_queued(void);				// symbols waiting
