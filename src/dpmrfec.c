// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 1.7: dPMR's channel coding (ETSI TS 102 658 clauses 6 and 7), for dpmr.c and dpmrtx.c (dpmrfec.h).
// Written from the standard. Its scrambler drawing leaves the phase open; the sequence here (nine ones first, then
// each bit the sum of the bits nine and five places before it) is the one dpmr.c has always used, as DSDcc's dPMR
// decoder does.
#include "dpmrfec.h"

const int8_t dpmr_fs1[24] = { 3, 3, 3, -3, -3, -3, -3, -3, 3, 3, -3, -3, 3, -3, 3, 3, -3, 3, 3, 3, 3, -3, 3, -3 };	// 57 FF 5F 75 D5 77
const int8_t dpmr_fs2[12] = { 3, 3, -3, -3, -3, -3, 3, -3, 3, -3, -3, 3 };	// 5F F7 7D
const int8_t dpmr_fs3[12] = { 3, -3, -3, 3, -3, 3, -3, -3, -3, -3, 3, 3 };	// 7D DF F5
int dpmr_sync_errs(const int8_t *s, const int8_t *sync, int n)
{
	int e = 0;
	for (int k = 0; k < n; k++) e += (s[k] > 0) != (sync[k] > 0);
	return e;
}

// Table 6.1, as printed: each dibit 01 (+3) or 11 (-3)
static const uint32_t cc_tab[64] = {
	0x575F77, 0x577577, 0x57DD75, 0x57F775, 0x55577D, 0x557D7D, 0x55D57F, 0x55FF7F,
	0x5F555F, 0x5F7F5F, 0x5FD75D, 0x5FFD5D, 0x5D5D55, 0x5D7755, 0x5DDF57, 0x5DF557,
	0x775DD7, 0x7777D7, 0x77DFD5, 0x77F5D5, 0x7555DD, 0x757FDD, 0x75D7DF, 0x75FDDF,
	0x7F57FF, 0x7F7DFF, 0x7FD5FD, 0x7FFFFD, 0x7D5FF5, 0x7D75F5, 0x7DDDF7, 0x7DF7F7,
	0xD755F7, 0xD77FF7, 0xD7D7F5, 0xD7FDF5, 0xD55DFD, 0xD577FD, 0xD5DFFF, 0xD5F5FF,
	0xDF5FDF, 0xDF75DF, 0xDFDDDD, 0xDFF7DD, 0xDD57D5, 0xDD7DD5, 0xDDD5D7, 0xDDFFD7,
	0xF75757, 0xF77D57, 0xF7D555, 0xF7FF55, 0xF55F5D, 0xF5755D, 0xF5DD5F, 0xF5F75F,
	0xFF5D7F, 0xFF777F, 0xFFDF7D, 0xFFF57D, 0xFD5575, 0xFD7F75, 0xFDD777, 0xFDFD77,
};
uint32_t dpmr_cc24(int cc) { return cc_tab[cc & 63]; }
int dpmr_cc_find(uint32_t bits24, int *errs)
{
	int best = 0, be = 13;
	for (int i = 0; i < 64; i++) {
		uint32_t x = (bits24 ^ cc_tab[i]) & 0xAAAAAAu;	// (a symbol's sign is its dibit's first bit)
		int e = 0; while (x) { x &= x - 1; e++; }
		if (e < be) { be = e; best = i; }
	}
	if (errs) *errs = be;
	return best;
}

uint8_t dpmr_crc7(const uint8_t *d, int nbits)
{
	uint8_t r = 0;
	for (int i = 0; i < nbits; i++) {
		int fb = ((r >> 6) ^ (d[i >> 3] >> (7 - (i & 7)))) & 1;
		r = (uint8_t)(((r << 1) & 0x7F) ^ (fb ? 0x09 : 0));
	}
	return r;
}
uint8_t dpmr_crc8(const uint8_t *d, int nbits)
{
	uint8_t r = 0;
	for (int i = 0; i < nbits; i++) {
		int fb = ((r >> 7) ^ (d[i >> 3] >> (7 - (i & 7)))) & 1;
		r = (uint8_t)((r << 1) ^ (fb ? 0x07 : 0));
	}
	return r;
}

// 7.2: the shortened Hamming (12,8) code, generator X^4 + X + 1. For each of a word's 12 bits (the data's most
// significant first, then the parity bits C3..C0), the parity bits it sets: data bit X7 sets C3 C2 C1 (14), and so on
static const uint8_t syn[12] = { 14, 7, 10, 5, 11, 12, 6, 3, 8, 4, 2, 1 };
static uint16_t ham(uint8_t b)
{
	uint8_t p = 0;
	for (int j = 0; j < 8; j++) if (b & (0x80 >> j)) p ^= syn[j];
	return (uint16_t)(b << 4 | p);
}
static int next_pn(uint16_t *pn)	// 7.3: the scrambling bit, then the register moves on
{
	int b = *pn & 1;
	*pn = (uint16_t)((*pn >> 1) | (((*pn ^ (*pn >> 4)) & 1u) << 8));
	return b;
}
// 7.4: transmitted, the words go into the columns of a 12 x n matrix and come out by rows: bit k of the block is bit
// k / n of word k mod n (the TCH matrix, table 7.3, for n = 6; the MI / HI matrix, table 7.4, for n = 10)
static int where(int k, int n, int ilv, int *bit) { *bit = ilv ? k / n : k % 12; return ilv ? k % n : k / 12; }

void dpmr_code(const uint8_t *d, int n, int ilv, uint8_t *air)
{
	uint16_t w[10], pn = 0x1FF;
	for (int i = 0; i < n && i < 10; i++) w[i] = ham(d[i]);
	for (int k = 0; k < 12 * n; k++) {
		int b, i = where(k, n, ilv, &b);
		int v = ((w[i] >> (11 - b)) & 1) ^ next_pn(&pn);
		if (v) air[k >> 3] |= (uint8_t)(0x80 >> (k & 7)); else air[k >> 3] &= (uint8_t)~(0x80 >> (k & 7));
	}
}
int dpmr_decode(const uint8_t *air, int n, int ilv, uint8_t *d)
{
	uint16_t w[10] = { 0 }, pn = 0x1FF;
	int fixed = 0;
	for (int k = 0; k < 12 * n; k++) {
		int b, i = where(k, n, ilv, &b);
		if ((((air[k >> 3] >> (7 - (k & 7))) & 1) ^ next_pn(&pn)) && i < 10) w[i] |= (uint16_t)(0x800u >> b);
	}
	for (int i = 0; i < n && i < 10; i++) {
		uint8_t s = 0;
		for (int j = 0; j < 12; j++) if (w[i] & (0x800u >> j)) s ^= syn[j];
		if (s) {
			int j = 0; while (j < 12 && syn[j] != s) j++;
			if (j == 12) return -1;		// (syndromes 9, 13 and 15: two errors at least)
			w[i] ^= (uint16_t)(0x800u >> j); fixed++;
		}
		d[i] = (uint8_t)(w[i] >> 4);
	}
	return fixed;
}

void dpmr_bits(uint8_t *m, int at, int n, uint32_t v)
{
	for (int i = 0; i < n; i++) {
		int k = at + i;
		if ((v >> (n - 1 - i)) & 1) m[k >> 3] |= (uint8_t)(0x80 >> (k & 7)); else m[k >> 3] &= (uint8_t)~(0x80 >> (k & 7));
	}
}
uint32_t dpmr_field(const uint8_t *m, int at, int n)
{
	uint32_t v = 0;
	for (int i = 0; i < n; i++) { int k = at + i; v = v << 1 | (uint32_t)((m[k >> 3] >> (7 - (k & 7))) & 1); }
	return v;
}
