// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: which CTCSS tone or DCS code a signal carries, found at once from the flat discriminator audio
// (the speaker audio has a 300 Hz high pass that takes them away). After the CTCSS detector of the APRS LoRa+ app
// (a Goertzel bank; here over the radio's 50 tones, in integers and with no buffer), plus DCS (Golay 23,12).
#pragma once
#include <stdint.h>

typedef struct {
	uint8_t kind;		// 0 nothing yet, 1 CTCSS, 2 DCS
	uint8_t index;		// CTCSS: 1..50 as the radio's tone list; DCS: 0..103 in its code list
	uint8_t inverted;	// DCS: 1 only for a signal with no name the right way up (every standard code upside down is another code)
	uint8_t share;		// CTCSS: the tone's part of the audio's energy, %
	uint16_t value;		// CTCSS: 0.1 Hz; DCS: the octal code
	uint16_t windows;	// one-second windows listened to
	uint8_t heard, hshare;	// test7: the last window's strongest tone (1..50) and its share, taken or not (shown small)
	uint8_t chip;		// test7: the result is the radio chip's own: the audio's reading doesn't replace it
} tonefind_t;
extern tonefind_t tonefind;
extern const uint16_t tonefind_ctcss[51];	// 0, 670 ... 2541 (0.1 Hz)
extern const uint16_t tonefind_dcs[104];	// 023 ... 0754 (octal)
extern uint8_t tonefind_dcs_swap;		// the discriminator's audio comes upside down: turn it over before reading (023 would read as 047)

void tonefind_reset(void);
void tonefind_restart(void);		// 1.8: a new signal: from scratch, the last result kept meanwhile
void tonefind_dcs_turn(void);		// 1.8: the code found, read from audio the other way up: its right name
void tonefind_samples(const int16_t *s, int n);	// 8 kHz
uint32_t tonefind_dcs_word(uint16_t code);		// the 23-bit word of a code (Golay parity, 100, the 9 bits)
