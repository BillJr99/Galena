// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the P25 Phase 1 codes (TIA-102.BAAA-A clause 5 and 8.5): encoders for transmit, checks for receive
#pragma once
#include <stdint.h>

uint32_t fec_golay23(uint16_t d12);		// (23,12,7): data in bits 22..11
uint32_t fec_golay24(uint16_t d12);		// (24,12,8): the (23,12) word then the overall parity bit
uint32_t fec_golay18(uint8_t d6);		// (18,6,8): the (24,12,8) word of a 6-bit value, its 18 low bits
uint16_t fec_ham15(uint16_t d11);		// Hamming (15,11,3): data in bits 14..4
uint16_t fec_ham10(uint8_t d6);			// shortened Hamming (10,6,3): data in bits 9..4
uint64_t fec_nid(uint16_t nac, uint8_t duid);	// the 64-bit network ID: BCH (63,16,23), then the 64th bit
uint16_t fec_lsd(uint8_t d);			// low speed data: (16,8,5) cyclic
#define LSD_NAME_MAX 8			// the caller's name: eight characters
#define LSD_NAME_BYTES 12			// its low speed data message: 02 08, the name, two check octets
void fec_lsd_name_check(const uint8_t c[8], uint8_t k[2]);	// the message's two check octets (RS over GF(256), 0x11D)
void fec_lsd_name_message(const char *name, uint8_t msg[LSD_NAME_BYTES]);	// the whole message for a name
void fec_rs(uint8_t *hex, int n, int k);	// RS over GF(64), roots a^1..a^(n-k): hex[0..k-1] in, parity to hex[k..n-1]
int fec_rs_clean(const uint8_t *hex, int n, int k);	// all syndromes zero
uint8_t gf_mul(uint8_t a, uint8_t b);
void fec_init(void);
void tr_encode(const uint8_t *in48, uint8_t *out98);	// rate 1/2, dibits, interleaved
int tr_decode(const uint8_t *in98, uint8_t *out48);	// Viterbi: the bit errors on the path
uint16_t fec_crc_ccitt(const uint8_t *b, int n);
