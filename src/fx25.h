// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32 APRS: FX.25 (AX.25 inside a Reed-Solomon block) and the Reed-Solomon code it shares with IL2P.
// C port of the APRS LoRa+ tracker's fx25.cpp. Format as published by Stuart Longland VK4MSL (FX.25 specification)
// and as sent by Dire Wolf (WB2OSZ): a 64-bit correlation tag (LSB first), k data bytes (flag + bit-stuffed AX.25
// frame + FCS + flag, padded with flag bits), then 16, 32 or 64 check bytes of RS(255, 255 - nroots) over GF(2^8)
// (poly 0x11d, first root alpha^1). The data bytes that are not sent are zeros. Pure C: unit tested on the PC.
#pragma once
#include <stdint.h>

#define FX25_TAG_MIN	1
#define FX25_TAG_MAX	11
#define FX25_BLOCK	255
#define FX25_MAX_DATA	239
#define FX25_MAX_CHECK	64
#define FX25_TAG_ERRORS	8	// wrong bits allowed in the 64-bit tag (the closest tags differ in 32)

uint64_t fx25_tag_value(int tag);
int fx25_tag_data(int tag);		// data bytes on the air
int fx25_tag_check(int tag);		// check bytes: 16, 32 or 64
int fx25_pick_tag(int check, int dlen);	// the shortest block with that many check bytes that carries dlen bytes; 0 none
int fx25_match_tag(uint64_t reg);	// the tag within FX25_TAG_ERRORS bits of reg (oldest bit in bit 0); 0 none
// frame (AX.25, no FCS) -> flag + stuffed frame + FCS + flag, padded with flag bits to FX25_MAX_DATA bytes; returns
// the bytes used, 0 if it doesn't fit
int fx25_stuff(const uint8_t *frame, int len, uint8_t out[FX25_MAX_DATA]);

// Reed-Solomon over GF(256), shortened: n = data + nroots bytes; fcr = exponent of the first root (FX.25 1, IL2P 0)
void rs_encode(int fcr, int nroots, const uint8_t *data, int k, uint8_t *check);
int rs_decode(int fcr, int nroots, uint8_t *block, int n, int *positions);	// corrected bytes, or -1
// FX.25: block = 255 bytes (data, zero padding, check); corrections at [zero_from, 255 - nroots) make it fail
int fx25_decode_block(int nroots, uint8_t *block, int zero_from);
