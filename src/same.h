// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: SAME, the digital header in front of every NOAA Weather Radio and Environment Canada alert (EAS):
// AFSK at 520.83 baud, mark 2083.3 Hz, space 1562.5 Hz, bytes LSB first after a 0xAB preamble, sent three times.
// The same demodulator as the APRS LoRa+ app and plotter (one-bit correlators, a DPLL, 2 of 3 or a majority vote),
// in integers for the 8 kHz receive audio. The header: ZCZC-ORG-EEE-PSSCCC(-PSSCCC)+TTTT-JJJHHMM-LLLLLLLL-
#pragma once
#include <stdint.h>

#define SAME_LOCS 8			// location codes kept of a header (up to 31 are sent)
typedef struct {
	char org[4], ev[4], sender[9];
	uint8_t nloc, nloc_sent;	// kept, sent
	uint32_t loc[SAME_LOCS];	// PSSCCC as a number
	uint16_t dur_min, jd;		// how long it is valid, minutes; the day of the year it was issued (UTC)
	uint8_t hh, mm;			// the hour it was issued, UTC
} same_msg_t;

void same_samples(const int16_t *x, int n);	// 8 kHz audio in
int same_busy(void);			// 1 while a header is coming in, or came in the last 8 s (keep listening)
int same_poll(same_msg_t *m);		// 1: a header (voted from its copies), once
int same_eom(void);			// 1: an end of message (NNNN) heard, once
void same_reset(void);

int same_parse(const char *h, same_msg_t *m);	// a header's text to its fields; 0 not a header
const char *same_event_name(const char *ev);	// "Tornado Warning"; 0 not known
int same_event_level(const char *ev);		// 3 extreme .. 0 a test or information
const char *same_org_name(const char *org);	// "National Weather Service"
// Whether a message is for one of your codes (PSSCCC): the same state, and the same county or the whole state
// (CCC 000), and the same part of it or the whole county (P 0). n 0: every message is yours
int same_matches(const same_msg_t *m, const uint32_t *mine, int n);
// A header as AFSK (tests and the simulator): 8 kHz samples, amplitude a, one burst (preamble and text) into out,
// up to max samples; how many written
int same_modulate(const char *text, int16_t a, int16_t *out, int max);
