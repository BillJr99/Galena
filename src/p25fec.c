// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the P25 Phase 1 codes. The constants are the standard's (TIA-102.BAAA-A): Golay g(x) = 6165 octal,
// the Hamming parity columns of table 5-4, BCH g(x) = 6331 1413 6723 5453 octal, GF(64) on x^6 + x + 1, Reed-Solomon
// generators with roots a^1..a^r, the low speed data's x^8 + x^5 + x^4 + x^3 + 1.
#include "p25fec.h"

static uint8_t gexp[126], glog[64];
static int ready;

void fec_init(void)
{
	if (ready) return;
	int x = 1;
	for (int i = 0; i < 63; i++) { gexp[i] = gexp[i + 63] = (uint8_t)x; glog[x] = (uint8_t)i; x <<= 1; if (x & 64) x ^= 0x43; }
	ready = 1;
}
uint8_t gf_mul(uint8_t a, uint8_t b) { return a && b ? gexp[glog[a] + glog[b]] : 0; }

static int parity_bit(uint32_t v) { v ^= v >> 16; v ^= v >> 8; v ^= v >> 4; v ^= v >> 2; v ^= v >> 1; return (int)(v & 1); }

uint32_t fec_golay23(uint16_t d12)
{
	uint32_t r = (uint32_t)(d12 & 0xFFF) << 11;
	for (int b = 22; b >= 11; b--) if (r & (1u << b)) r ^= 0xC75u << (b - 11);
	return (uint32_t)(d12 & 0xFFF) << 11 | (r & 0x7FF);
}
uint32_t fec_golay24(uint16_t d12)
{
	uint32_t c = fec_golay23(d12);
	return c << 1 | (uint32_t)parity_bit(c);
}
uint32_t fec_golay18(uint8_t d6) { return fec_golay24(d6 & 0x3F) & 0x3FFFF; }

// Hamming: each data bit's parity column, the top data bit first (table 5-4)
static const uint8_t col15[11] = { 0xF, 0xE, 0xD, 0xC, 0xB, 0xA, 0x9, 0x7, 0x6, 0x5, 0x3 };
static const uint8_t col10[6] = { 0xE, 0xD, 0xB, 0x7, 0x3, 0xC };
uint16_t fec_ham15(uint16_t d11)
{
	unsigned p = 0;
	for (int j = 0; j < 11; j++) if (d11 & (0x400u >> j)) p ^= col15[j];
	return (uint16_t)((d11 & 0x7FF) << 4 | p);
}
uint16_t fec_ham10(uint8_t d6)
{
	unsigned p = 0;
	for (int j = 0; j < 6; j++) if (d6 & (0x20u >> j)) p ^= col10[j];
	return (uint16_t)((d6 & 0x3F) << 4 | p);
}

uint64_t fec_nid(uint16_t nac, uint8_t duid)
{
	const uint64_t g = 0xCD930BDD3B2BULL;		// degree 47
	uint16_t d = (uint16_t)((nac & 0xFFF) << 4 | (duid & 15));
	uint64_t cw = (uint64_t)d << 47, r = cw;
	for (int i = 62; i >= 47; i--) if (r & (1ULL << i)) r ^= g << (i - 47);
	cw |= r & ((1ULL << 47) - 1);
	// the 64th bit: the last column of the generator matrix, set in the rows of the DUID's two low bits (8.5.2)
	return cw << 1 | (uint64_t)(((duid >> 1) ^ duid) & 1);
}

uint16_t fec_lsd(uint8_t d)
{
	uint16_t r = (uint16_t)(d << 8);
	for (int i = 0; i < 8; i++) r = (uint16_t)(r & 0x8000 ? (uint32_t)(r << 1) ^ 0x13900u : (uint32_t)(r << 1));
	return (uint16_t)(d << 8 | r >> 8);
}

// The caller's name in a P25 call's low speed data: the message's two check octets, Reed-Solomon parity over
// GF(256) (field polynomial 0x11D) with generator x^2 + 6x + 8, over the nine octets 08 c1..c8. The message
// format was learned from the air by lyra XE1POC and is ported from RadioFoundry's n2ugs-cps p25_lsd.c
// (MIT, The RadioFoundry Authors and lyra XE1POC, firmware-source 9240b786c) into Galena's own structure.
static uint8_t lsd_xtime(uint8_t a) { return (uint8_t)((a << 1) ^ ((a & 0x80) ? 0x1D : 0)); }
void fec_lsd_name_check(const uint8_t c[LSD_NAME_MAX], uint8_t k[2])
{
	uint8_t r0 = 0, r1 = 0;
	for (int i = 0; i <= LSD_NAME_MAX; i++) {
		uint8_t f = (uint8_t)((i == 0 ? 0x08 : c[i - 1]) ^ r0);
		uint8_t f2 = lsd_xtime(f), f4 = lsd_xtime(f2);
		r0 = (uint8_t)(r1 ^ f4 ^ f2);
		r1 = lsd_xtime(f4);
	}
	k[0] = r0; k[1] = r1;
}
void fec_lsd_name_message(const char *name, uint8_t msg[LSD_NAME_BYTES])
{
	msg[0] = 0x02; msg[1] = 0x08;
	for (int i = 0; i < LSD_NAME_MAX; i++) {
		uint8_t ch = (uint8_t)*name;
		if (ch) name++; else ch = ' ';
		msg[2 + i] = ch >= 0x20 && ch <= 0x7E ? ch : '?';
	}
	fec_lsd_name_check(msg + 2, msg + 10);
}

void fec_rs(uint8_t *hex, int n, int k)
{
	fec_init();
	int r = n - k;
	uint8_t g[17] = { 1 };				// g[i]: the x^i coefficient
	for (int j = 1; j <= r; j++) {
		uint8_t root = gexp[j];
		for (int i = j; i > 0; i--) g[i] = (uint8_t)(g[i - 1] ^ gf_mul(g[i], root));
		g[0] = gf_mul(g[0], root);
	}
	uint8_t *par = hex + k;
	for (int i = 0; i < r; i++) par[i] = 0;
	for (int i = 0; i < k; i++) {			// division by g: par[0] the x^(r-1) term
		uint8_t fb = (uint8_t)((hex[i] & 63) ^ par[0]);
		for (int j = 0; j + 1 < r; j++) par[j] = (uint8_t)(par[j + 1] ^ gf_mul(fb, g[r - 1 - j]));
		par[r - 1] = gf_mul(fb, g[0]);
	}
}

int fec_rs_clean(const uint8_t *hex, int n, int k)
{
	fec_init();
	for (int j = 1; j <= n - k; j++) {
		uint8_t acc = 0;
		for (int i = 0; i < n; i++) acc = (uint8_t)(gf_mul(acc, gexp[j]) ^ (hex[i] & 63));
		if (acc) return 0;
	}
	return 1;
}

// ---- the rate 1/2 trellis code of the control channel's blocks (7.1-7.3): 48 dibits (a 12-byte block) to 98 ----
// The state is the previous input dibit; the table gives the constellation point (table 7-2), each point two dibits
// on air (table 7-3 with the symbol map of 9-1); the 98 dibits are interleaved (table 7-4, written as its pattern).
static const uint8_t fsm[4][4] = { { 0, 15, 12, 3 }, { 4, 11, 8, 7 }, { 13, 2, 1, 14 }, { 9, 6, 5, 10 } };
static const uint8_t point[16] = { 0x2, 0xA, 0x7, 0xF, 0xE, 0x6, 0xB, 0x3, 0xD, 0x5, 0x8, 0x0, 0x1, 0x9, 0x4, 0xC };
static int il(int j)	// the air position of the jth coded dibit
{
	if (j < 26) return 8 * (j / 2) + (j & 1);
	int g = (j - 26) / 24, k = (j - 26) % 24;
	return 2 * (g + 1) + 8 * (k / 2) + (k & 1);
}
void tr_encode(const uint8_t *in48, uint8_t *out98)
{
	uint8_t raw[98];
	int state = 0;
	for (int t = 0; t < 49; t++) {
		int sym = t < 48 ? in48[t] & 3 : 0;
		int b = point[fsm[state][sym]];
		raw[2 * t] = (uint8_t)(b >> 2); raw[2 * t + 1] = (uint8_t)(b & 3);
		state = sym;
	}
	for (int j = 0; j < 98; j++) out98[j] = raw[il(j)];
}
int tr_decode(const uint8_t *in98, uint8_t *out48)	// Viterbi; returns the path's bit errors
{
	uint8_t raw[98];
	for (int j = 0; j < 98; j++) raw[il(j)] = in98[j];
	static uint8_t from[49][4];
	uint16_t m[4] = { 0, 0x4000, 0x4000, 0x4000 }, nm[4];
	for (int t = 0; t < 49; t++) {
		int rx = (raw[2 * t] & 3) << 2 | (raw[2 * t + 1] & 3);
		int nx = t < 48 ? 4 : 1;			// the flush step takes only 0
		for (int x = 0; x < nx; x++) {
			uint16_t best = 0xFFFF; int f = 0;
			for (int s = 0; s < 4; s++) {
				int d = (point[fsm[s][x]] ^ rx) & 15;
				uint16_t v = (uint16_t)(m[s] + ((d & 1) + ((d >> 1) & 1) + ((d >> 2) & 1) + ((d >> 3) & 1)));
				if (v < best) { best = v; f = s; }
			}
			nm[x] = best; from[t][x] = (uint8_t)f;
		}
		for (int x = 0; x < 4; x++) m[x] = x < nx ? nm[x] : 0xFFFF;
	}
	int s = 0;					// back from the flushed state 0
	int errs = m[0];
	for (int t = 48; t > 0; t--) { s = from[t][s]; out48[t - 1] = (uint8_t)s; }
	return errs;
}
uint16_t fec_crc_ccitt(const uint8_t *b, int n)	// x^16 + x^12 + x^5 + 1 from 0, inverted
{
	uint16_t r = 0;
	for (int i = 0; i < n; i++) { r ^= (uint16_t)(b[i] << 8); for (int k = 0; k < 8; k++) r = (uint16_t)(r & 0x8000 ? (r << 1) ^ 0x1021 : r << 1); }
	return (uint16_t)~r;
}
