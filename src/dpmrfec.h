// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 1.7: dPMR's channel coding (ETSI TS 102 658 clauses 6 and 7; TS 102 490, dPMR446, the same), shared by
// the receiver (dpmr.c) and the transmitter (dpmrtx.c). Bits go most significant first, eight to a byte; on the air
// each two bits are a symbol: 01 +3, 00 +1, 10 -1, 11 -3 (table 14.1, as DMR and NXDN).
#pragma once
#include <stdint.h>

// The frame syncs (6.1.1 - 6.1.3) as symbols: FS1 (57 FF 5F 75 D5 77) begins the header, FS2 (5F F7 7D) frames 1
// and 3 of a superframe, FS3 (7D DF F5) the end frame
extern const int8_t dpmr_fs1[24], dpmr_fs2[12], dpmr_fs3[12];
int dpmr_sync_errs(const int8_t *s, const int8_t *sync, int n);	// the received symbols whose sign isn't the sync's

// The channel code (6.1.5.1, table 6.1: called the colour code by most radios): 0-63 as 12 symbols of +3 / -3, sent
// in frames 2 and 4 of each superframe and in the header between its two copies
uint32_t dpmr_cc24(int cc);			// its 24 bits
int dpmr_cc_find(uint32_t bits24, int *errs);	// the code nearest 24 received bits (each symbol by its sign)

uint8_t dpmr_crc7(const uint8_t *d, int nbits);	// 7.1: X^7 + X^3 + 1 (the CCH and the end information)
uint8_t dpmr_crc8(const uint8_t *d, int nbits);	// X^8 + X^2 + X + 1 (the header)

// A block: n data bytes (their CRC in the last bits) as n Hamming (12,8) words (7.2), interleaved 12 x n (7.4: the CCH
// n = 6, the header n = 10) or, ilv 0, one word after another (7.7: the end information, n = 3), and scrambled with
// X^9 + X^5 + 1 from all ones (7.3; the scrambler starts again for every block): 12 n bits
void dpmr_code(const uint8_t *d, int n, int ilv, uint8_t *air);
int dpmr_decode(const uint8_t *air, int n, int ilv, uint8_t *d);	// bits corrected; -1 if a word is beyond correction

void dpmr_bits(uint8_t *m, int at, int n, uint32_t v);	// n bits of v into m from bit at (the fields of a message)
uint32_t dpmr_field(const uint8_t *m, int at, int n);
