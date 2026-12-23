// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: NXDN frame channels. Facts from NXDN TS 1-A (as tabulated in RadioFoundry's nxdn.md / nxdn_frame.c):
//  - Scrambling: the high bit of every symbol after the FSW XORed with X^9 + X^4 + 1 from 0 1 1 1 0 0 1 0 0.
//  - LICH: 7 bits + even parity over the top four, each bit an outer symbol (0 = +3, 1 = -3).
//  - CRC: MSB first, register of ones; SACCH CRC-6 x^6+x^5+x^2+x+1, FACCH1 CRC-12 x^12+x^11+x^3+x^2+x+1.
//  - Convolutional code K = 5, G1 = 1 + D^3 + D^4, G2 = 1 + D + D^2 + D^4, 4 tail bits.
//  - SACCH: 26 + 6 + 4 = 36 bits -> 72, G2 punctured 110110 per 6 -> 60 bits, interleaved 5 x 12 at symbol 18.
//  - FACCH1: 80 + 12 + 4 = 96 -> 192, G2 kept every second (01) -> 144, interleaved 9 x 16 over two VCH.
//  - VCH n at symbol 48 + 36 n: 72 bits in order.
#include "nxdnfec.h"

static const uint8_t fsw[10] = { 3, 0, 3, 1, 3, 3, 1, 1, 2, 1 };	// -3 +1 -3 +3 -3 -3 +3 +3 -1 +3 as dibits
static uint8_t pn[182];
static int pn_ready;
static void pn_init(void)
{
	uint8_t st[9] = { 0, 1, 1, 1, 0, 0, 1, 0, 0 };
	for (int i = 0; i < 182; i++) {
		pn[i] = st[8];
		uint8_t fb = st[8] ^ st[4];
		for (int k = 8; k > 0; k--) st[k] = st[k - 1];
		st[0] = fb;
	}
	pn_ready = 1;
}
static uint8_t pnb(int s) { if (!pn_ready) pn_init(); return s >= 10 && s < 192 ? pn[s - 10] : 0; }

// frame bit j (0..383): odd = a symbol's low bit; even = its high bit, descrambled
static uint8_t fget(const uint8_t *f, int j)
{
	uint8_t d = f[j >> 1];
	return (j & 1) ? (d & 1) : (uint8_t)(((d >> 1) ^ pnb(j >> 1)) & 1);
}
static void fput(uint8_t *f, int j, uint8_t b)
{
	int s = j >> 1;
	if (j & 1) f[s] = (uint8_t)((f[s] & 2) | (b & 1));
	else f[s] = (uint8_t)((((b ^ pnb(s)) & 1) << 1) | (f[s] & 1));
}
static uint8_t bget(const uint8_t *p, int i) { return (p[i >> 3] >> (7 - (i & 7))) & 1; }
static void bput(uint8_t *p, int i, uint8_t b) { uint8_t m = (uint8_t)(0x80u >> (i & 7)); p[i >> 3] = (uint8_t)(b ? p[i >> 3] | m : p[i >> 3] & ~m); }

static uint8_t lpar(uint8_t l) { return ((l >> 6) ^ (l >> 5) ^ (l >> 4) ^ (l >> 3)) & 1; }
void nx_begin(uint8_t *f, uint8_t lich)
{
	for (int i = 0; i < 10; i++) f[i] = fsw[i];
	uint8_t l8 = (uint8_t)((lich & 0x7F) << 1 | lpar(lich));
	for (int i = 0; i < 8; i++) { fput(f, 2 * (10 + i), (l8 >> (7 - i)) & 1); fput(f, 2 * (10 + i) + 1, 1); }
}
int nx_lich(const uint8_t *f)
{
	uint8_t l8 = 0;
	for (int i = 0; i < 8; i++) l8 = (uint8_t)(l8 << 1 | fget(f, 2 * (10 + i)));
	if (lpar((uint8_t)(l8 >> 1)) != (l8 & 1)) return -1;
	return l8 >> 1;
}

static uint16_t crc(const uint8_t *bits, int n, int width, uint16_t poly)
{
	uint16_t mask = (uint16_t)((1u << width) - 1), r = mask;
	for (int i = 0; i < n; i++) {
		uint8_t fb = (uint8_t)(bget(bits, i) ^ ((r >> (width - 1)) & 1));
		r = (uint16_t)((r << 1) & mask);
		if (fb) r ^= poly;
	}
	return r;
}
static uint8_t par5(unsigned x) { x &= 0x1F; x ^= x >> 4; x ^= x >> 2; x ^= x >> 1; return x & 1; }
static uint8_t branch(unsigned r) { return (uint8_t)(par5(r & 0x19) << 1 | par5(r & 0x17)); }	// G1, G2

typedef struct { uint8_t data, cw; uint16_t poly; uint8_t period, keep, cols; int sym0; uint16_t coded; } chan_t;
static const chan_t sacch = { 26, 6, 0x27, 6, 0x36, 12, 18, 60 };
static const chan_t facch = { 80, 12, 0x80F, 2, 0x01, 16, 48, 144 };
// CAC, the outbound control channel (RCCH): SR + a 144-bit message = 155 bits, CRC-16 (x^16+x^12+x^5+1), 4 tail ->
// 350, of each 14 coded bits the G2 of inputs 1 and 5 of 7 not sent -> 300, interleaved 25 x 12 behind the LICH
static const chan_t cac = { 155, 16, 0x1021, 7, 0x5D, 12, 18, 300 };
static int kept(const chan_t *c, int i) { return (c->keep >> (c->period - 1 - i % c->period)) & 1; }
static int ileave(const chan_t *c, int y) { int rows = c->coded / c->cols; return (y % c->cols) * rows + y / c->cols; }

static void chan_put(const chan_t *c, uint8_t *f, int sym0, const uint8_t *data)
{
	uint8_t in[24] = { 0 };
	int n = c->data + c->cw + 4, y = 0;
	for (int i = 0; i < c->data; i++) bput(in, i, bget(data, i));
	uint16_t cr = crc(in, c->data, c->cw, c->poly);
	for (int i = 0; i < c->cw; i++) bput(in, c->data + i, (cr >> (c->cw - 1 - i)) & 1);
	unsigned r = 0;
	for (int i = 0; i < n; i++) {
		r = ((r << 1) | bget(in, i)) & 0x1F;
		uint8_t o = branch(r);
		fput(f, 2 * sym0 + ileave(c, y++), o >> 1);
		if (kept(c, i)) fput(f, 2 * sym0 + ileave(c, y++), o & 1);
	}
}

// EA7JRS: how sure each symbol of the frame is (fsk4.c), set by the receiver (nxdn.c); 0: hard decision (tests)
const uint8_t *nx_soft_rel;
static uint8_t fw(int j) { if (!nx_soft_rel) return 1; uint8_t r = nx_soft_rel[j >> 1]; int v = (j & 1) ? (r & 15) : (r >> 4); return (uint8_t)((v > 4 ? 4 : v) + 1); }
// (1..5: a sure symbol weighs no more than five doubtful ones; past that the clicks of an FM discriminator near threshold,
// sure and wrong, cost more than they give)	// a bit's weight
// Viterbi with the punctured G2 bits as erasures (they cost nothing either way). EA7JRS: soft decision: a bit that
// disagrees with a path costs how sure the demodulator was of it, so the doubtful ones are the first corrected
static int chan_get(const chan_t *c, const uint8_t *f, int sym0, uint8_t *data)
{
	static int8_t rx[2 * 176];
	uint8_t rw[2 * 176];		// (1.7: on the stack, for this one decode: RAM)
	int n = c->data + c->cw + 4, y = 0;
	for (int i = 0; i < n; i++) {
		int j = 2 * sym0 + ileave(c, y++);
		rx[2 * i] = (int8_t)fget(f, j); rw[2 * i] = fw(j);
		if (kept(c, i)) { j = 2 * sym0 + ileave(c, y++); rx[2 * i + 1] = (int8_t)fget(f, j); rw[2 * i + 1] = fw(j); }
		else { rx[2 * i + 1] = -1; rw[2 * i + 1] = 0; }
	}
	static uint16_t surv[176];			// per step: bit s = the input bit's predecessor choice for state s
	uint32_t m[16], nm[16];
	for (int s = 0; s < 16; s++) m[s] = s ? 0x3FFFFFFF : 0;
	for (int i = 0; i < n; i++) {
		uint16_t sv = 0;
		for (int s = 0; s < 16; s++) {		// new state s: the last four inputs, the newest in bit 0
			int b = s & 1;
			uint32_t best = 0xFFFFFFFF; int pick = 0;
			for (int h = 0; h < 2; h++) {	// the old state: (s >> 1) | h << 3
				int ps = (s >> 1) | (h << 3);
				unsigned reg = (unsigned)(ps << 1 | b) & 0x1F;
				uint8_t o = branch(reg);
				uint32_t d = m[ps] + ((o >> 1) != rx[2 * i] ? rw[2 * i] : 0) + (rx[2 * i + 1] >= 0 && (o & 1) != rx[2 * i + 1] ? rw[2 * i + 1] : 0);
				if (d < best) { best = d; pick = h; }
			}
			nm[s] = best;
			if (pick) sv |= (uint16_t)(1u << s);
		}
		for (int s = 0; s < 16; s++) m[s] = nm[s];
		surv[i] = sv;
	}
	uint8_t out[24] = { 0 };
	int s = 0;					// the tail brings the coder to state 0
	for (int i = n - 1; i >= 0; i--) {
		bput(out, i, (uint8_t)(s & 1));
		int h = (surv[i] >> s) & 1;
		s = (s >> 1) | (h << 3);
	}
	uint16_t got = 0;
	for (int i = 0; i < c->cw; i++) got = (uint16_t)(got << 1 | bget(out, c->data + i));
	for (int i = 0; i < (c->data + 7) / 8; i++) data[i] = 0;
	for (int i = 0; i < c->data; i++) bput(data, i, bget(out, i));
	return crc(out, c->data, c->cw, c->poly) == got ? 0 : -1;
}

void nx_sacch_put(uint8_t *f, const uint8_t in[4]) { chan_put(&sacch, f, 18, in); }
int nx_sacch_get(const uint8_t *f, uint8_t out[4]) { return chan_get(&sacch, f, 18, out); }
void nx_facch1_put(uint8_t *f, int half, const uint8_t in[10]) { chan_put(&facch, f, half ? 48 + 72 : 48, in); }
int nx_facch1_get(const uint8_t *f, int half, uint8_t out[10]) { return chan_get(&facch, f, half ? 48 + 72 : 48, out); }
void nx_vch_put(uint8_t *f, int n, const uint8_t in[9]) { for (int i = 0; i < 72; i++) fput(f, 2 * (48 + 36 * n) + i, bget(in, i)); }
void nx_vch_get(const uint8_t *f, int n, uint8_t out[9]) { for (int i = 0; i < 9; i++) out[i] = 0; for (int i = 0; i < 72; i++) bput(out, i, fget(f, 2 * (48 + 36 * n) + i)); }
void nx_cac_put(uint8_t *f, const uint8_t in[20]) { chan_put(&cac, f, 18, in); }
int nx_cac_get(const uint8_t *f, uint8_t out[20]) { return chan_get(&cac, f, 18, out); }
