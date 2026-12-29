// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: FM signalling: DTMF (send and decode), MDC-1200 (PTT ID send and decode), Morse decode, VOX
#pragma once
#include <stdint.h>

// Decoders: 8 kHz receive audio in (the decoder route), what was heard out
void an_samples(const int16_t *x, int n);
typedef struct {
	char dtmf[24];		// the last DTMF digits heard
	uint16_t mdc_unit;	// the last MDC-1200 ID
	uint8_t mdc_op, mdc_arg;
	uint32_t mdc_count, dtmf_count;
	char cw[40];		// Morse text heard (the newest at the end)
	uint16_t cw_wpm;
	uint32_t seq;		// changes on reception and when the user clears the history
} an_heard_t;
extern an_heard_t an_heard;
void an_clear(void);
extern volatile uint32_t an_1050_ms;	// the weather alert tone: heard this long without a break (ms)

// MDC-1200: a PTT ID burst (op 0x01, arg 0x80 at the start or 0x00 at the end), as 208 tone bits: 1 = 1200 Hz
// (the bit repeats), 0 = 1800 Hz (it changes). 1200 baud
int mdc_tones(uint8_t op, uint8_t arg, uint16_t unit, uint8_t tones[26]);

// DTMF: the pair of a key, 0 if it isn't one
int dtmf_pair(char key, uint16_t *low, uint16_t *high);

// VOX: the microphone's level in; vox_level 0 off, 1 (most sensitive) .. 5
void vox_level_in(int v);	// 1.5: the mic level (ADC channel 1, 0..1023), every 10 ms while VOX is on (radio.c)
int vox_keyed(int level, uint32_t ms, int tx);	// main loop: 1 while speech is on (with a hang time); tx: VOX is transmitting
int vox_meter(void);		// 1.5: the mic level VOX reads now, -1 when none comes (the meter under Settings > FM > VOX)
int vox_thr(int level);		// a VOX level's threshold (ADC units)
