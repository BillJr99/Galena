// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The RadioFoundry Authors (core/aprs/hdlc, MIT, from M17Forge), ported here by William Mongan
// HDLC framing (flags, bit stuffing, the FCS, NRZI) for 9600 bit/s AIS. The decoder takes the demodulator's level
// decisions and hands back frames whose FCS checks. Bits go out least significant first (ISO 3309), as AIS's HDLC
// does. No RTOS, no board.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define HDLC_FLAG		0x7Eu
#define HDLC_FRAME_MIN		18u		// AIS: 16 bytes with the FCS, the shortest a type 24 part B can be
#define HDLC_BUF_MAX		(64u + 2u)	// a frame and its FCS

typedef struct {
	uint8_t last;		// the previous level (NRZI)
	uint8_t ones;
	bool in_frame;		// a flag was seen: bits are collected
	uint32_t nbits;
	uint8_t buf[HDLC_BUF_MAX + 1];	// room for a full frame plus the closing flag's own six 1s
	uint32_t frames, fcs_errors, aborts;	// counters
} hdlc_dec_t;

void hdlc_dec_init(hdlc_dec_t *d);
// One level decision. Returns the length of a frame (without its FCS, in d->buf) when a closing flag ends one whose
// FCS checks, else 0. The frame is valid until the next call
size_t hdlc_dec_bit(hdlc_dec_t *d, bool mark);
uint16_t hdlc_fcs(const uint8_t *p, int n);		// the FCS-16 AIS's frames end with (as ax25_fcs)

// The same framing the other way, for a test: the frame and its FCS, stuffed and NRZI coded, no flags. False when
// the buffer is full
typedef struct { uint8_t *buf; uint32_t max_bits, nbits; uint8_t level, ones; } hdlc_enc_t;
void hdlc_enc_init(hdlc_enc_t *e, uint8_t *buf, size_t bytes);
// n flags (no stuffing)
bool hdlc_enc_flags(hdlc_enc_t *e, uint16_t n);
bool hdlc_enc_frame(hdlc_enc_t *e, const uint8_t *frame, size_t n);
