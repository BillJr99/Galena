// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: NXDN frame channels (NXDN TS 1-A 4.4-4.6): scrambling, LICH, SACCH and FACCH1 (CRC, K=5 convolutional
// code, puncturing, interleaving), VCH. A frame is 192 symbols held as dibits (01 +3, 00 +1, 10 -1, 11 -3).
#pragma once
#include <stdint.h>

#define NX_SYMS		192
#define NX_LICH(rf, usc, opt, dir)	((uint8_t)((rf) << 5 | (usc) << 3 | (opt) << 1 | (dir)))
#define NX_SR(part, ran)	((uint8_t)((3 - (part)) << 6 | ((ran) & 0x3F)))

void nx_begin(uint8_t *f, uint8_t lich);			// FSW and LICH (the rest left)
int nx_lich(const uint8_t *f);					// the LICH, or -1 if its parity fails
void nx_sacch_put(uint8_t *f, const uint8_t in[4]);		// 26 bits, first in in[0] bit 7
int nx_sacch_get(const uint8_t *f, uint8_t out[4]);		// 0 good, -1 CRC failed
void nx_facch1_put(uint8_t *f, int half, const uint8_t in[10]);	// 80 bits into VCH 1-2 (half 0) or 3-4
int nx_facch1_get(const uint8_t *f, int half, uint8_t out[10]);
void nx_vch_put(uint8_t *f, int n, const uint8_t in[9]);	// a 72-bit voice frame (the DMR AMBE+2 frame)
void nx_vch_get(const uint8_t *f, int n, uint8_t out[9]);
void nx_cac_put(uint8_t *f, const uint8_t in[20]);		// outbound CAC: SR (8) + a 144-bit message, from in[0] bit 7
int nx_cac_get(const uint8_t *f, uint8_t out[20]);		// 0 good, -1 CRC failed
