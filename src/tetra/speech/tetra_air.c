// SPDX-License-Identifier: GPL-3.0-or-later
// TETRA traffic-slot channel decoder (EN 300 395-2 clauses 5 and 6), adapted from arancormonk's
// dsd-neo: src/protocol/tetra/tetra_fec.c commit bb75dedb0e95ce278b06d67c029476b20216ee9a for the
// deinterleaver, RCPC depuncturing, generator polynomials, Viterbi and CRC, and
// src/protocol/tetra/tetra_voice.c commit cd217bd7ba6a2ac0b59004364f808de2be160057 for the
// sensitivity-class bit order. Both are GPL-3.0; see NOTICE and THIRD-PARTY-LICENSES.md.
// Galena's demodulator gives hard bits, so the soft costs of the source become 0/1 with punctured
// positions absent; no float and no table longer than the three class bit lists.
#include "tetra_air.h"

// EN 300 395-2 clause 5.4.3.1: register bit 3 = D, G1 = 1 + D + D^2 + D^3 + D^4,
// G2 = 1 + D + D^3 + D^4, G3 = 1 + D^2 + D^4.
static const uint8_t TAPS[3] = {0x1F, 0x1B, 0x15};

// Type-3 puncturing schemes: P(1)..P(t) and the mother-bit period. EN 300 395-2 clauses
// 5.5.2.1, 5.5.2.2 and 5.6.2.1.
typedef struct { const uint8_t *p; uint8_t t, period; } air_punct;
static const uint8_t P_8_12[] = {1, 2, 4};
static const uint8_t P_8_18[] = {1, 2, 3, 4, 5, 7, 8, 10, 11};
static const uint8_t P_8_17[] = {1, 2, 3, 4, 5, 7, 8, 10, 11, 13, 14, 16, 17, 19, 20, 22, 23};
static const air_punct PUNC_8_12 = {P_8_12, 3, 6};
static const air_punct PUNC_8_18 = {P_8_18, 9, 12};
static const air_punct PUNC_8_17 = {P_8_17, 17, 24};

// Speech frame bit numbers (B1 = 1) of each sensitivity class, in the order the classes occur in
// the type-1 bits (EN 300 395-2 table 4 assigns the classes; tables 5 and 6 order them).
static const uint8_t CLASS0_BITS[51] = {
	35, 36, 37, 38, 39, 40, 41, 42, 43, 47, 48, 56, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 74, 75,
	83, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 101, 102, 110, 115, 116, 117, 118, 119, 120, 121,
	122, 123, 124, 128, 129, 137};
static const uint8_t CLASS1_BITS[56] = {
	58, 85, 112, 54, 81, 108, 135, 50, 77, 104, 131, 45, 72, 99, 126, 55, 82, 109, 136, 5, 13, 34, 8,
	16, 17, 22, 23, 24, 25, 26, 6, 14, 7, 15, 60, 87, 114, 46, 73, 100, 127, 44, 71, 98, 125, 33,
	49, 76, 103, 130, 59, 86, 113, 57, 84, 111};
static const uint8_t CLASS2_BITS[30] = {
	18, 19, 20, 21, 31, 32, 53, 80, 107, 134, 1, 2, 3, 4, 9, 10, 11, 12, 27, 28, 29, 30, 52, 79,
	106, 133, 51, 78, 105, 132};

#define CLASS0_FULL	102
#define CLASS1_FULL	112
#define CLASS2_FULL	60
#define PARITY_FULL	8
#define CLASS0_HALF	51
#define CLASS1_HALF	56
#define CLASS2_HALF	30
#define PARITY_HALF	4
#define TAIL		4

#define INF	0x3FFFFFFFu

static uint8_t parity5(uint8_t v)
{
	v ^= (uint8_t)(v >> 4);
	v ^= (uint8_t)(v >> 2);
	v ^= (uint8_t)(v >> 1);
	return v & 1u;
}

// Mother-code position (one-based) of type-3 bit j (one-based); the type-3 schemes are i = j.
static int puncture_k(const air_punct *p, int j)
{
	int block = (j - 1) / p->t;
	return p->period * block + p->p[(j - 1) - p->t * block];
}

typedef struct {
	const uint8_t *c;	// deinterleaved coded bits
	int off1, coded1;	// class 1 group: offset in c and transmitted count
	int off2, coded2;	// class 2 + parity + tail group
	const air_punct *p1, *p2;
} air_group;

// Received mother bit k (one-based, within its group); -1 when the puncture removed it.
static int mother_recv(const air_group *g, int group, int k)
{
	const air_punct *p = group ? g->p2 : g->p1;
	int off = group ? g->off2 : g->off1;
	int coded = group ? g->coded2 : g->coded1;
	int block = (k - 1) / p->period, local = (k - 1) % p->period;

	for (int m = 0; m < p->t; m++)
		if (p->p[m] == local + 1) {
			int j = block * p->t + m + 1;
			if (j < 1 || j > coded) return -1;
			return g->c[off + j - 1];
		}
	return -1;
}

// Expected coded word (lane 0 in bit 0) on the edge into state with input bit and predecessor.
static uint8_t expected_bits(const uint8_t *exp, int pred, int bit)
{
	return exp[(bit << 4) | pred];
}

static void build_expected(uint8_t *exp)
{
	for (int pred = 0; pred < 16; pred++)
		for (int bit = 0; bit < 2; bit++) {
			unsigned involved = (unsigned)((bit << 4) | pred);
			uint8_t v = 0;

			for (int l = 0; l < 3; l++)
				v |= (uint8_t)(parity5((uint8_t)(involved & TAPS[l])) << l);
			exp[(bit << 4) | pred] = v;
		}
}

// Hard-decision Viterbi over nbits inputs, three mother bits each. Group 0 is class 1, group 1 is
// class 2, the parity and the tail. Survivors: surv[n] bit `to` set when the higher predecessor won.
static void viterbi_run(const air_group *g, int nbits, int n1, uint8_t *out, uint16_t *surv)
{
	uint8_t exp[32];
	uint32_t cur[16], next[16];

	build_expected(exp);
	for (int n = 0; n < nbits; n++) surv[n] = 0;
	for (int s = 0; s < 16; s++) cur[s] = s ? INF : 0;
	for (int n = 1; n <= nbits; n++) {
		int group = n <= n1 ? 0 : 1;
		int rel = n <= n1 ? n : n - n1;

		for (int to = 0; to < 16; to++) {
			int low = (to << 1) & 15, high = low + 1;
			int bit = to >> 3;
			uint8_t el = expected_bits(exp, low, bit);
			uint8_t eh = expected_bits(exp, high, bit);
			unsigned costl = 0, costh = 0;

			for (int l = 0; l < 3; l++) {
				int r = mother_recv(g, group, (rel - 1) * 3 + l + 1);

				if (r >= 0) {
					costl += ((el >> l) & 1u) != (unsigned)r;
					costh += ((eh >> l) & 1u) != (unsigned)r;
				}
			}
			uint32_t a = cur[low] + costl, b = cur[high] + costh;
			next[to] = b < a ? b : a;
			if (b < a) surv[n - 1] |= (uint16_t)(1u << to);
		}
		for (int s = 0; s < 16; s++) cur[s] = next[s];
	}
	int state = 0;

	if (cur[0] == INF)
		for (int s = 1; s < 16; s++)
			if (cur[s] < cur[state]) state = s;
	for (int n = nbits - 1; n >= 0; n--) {
		out[n] = (uint8_t)(state >> 3);
		int low = (state << 1) & 15;

		state = (surv[n] >> state) & 1u ? low + 1 : low;
	}
}

// Equations 43 to 45: F(X) = X^degree I(X) mod G(X), @p low the terms below X^degree.
static uint8_t speech_crc(const uint8_t *bits, int len, int degree, uint8_t low)
{
	uint8_t top = (uint8_t)(1u << (degree - 1)), mask = (uint8_t)((1u << degree) - 1u), reg = 0;

	for (int i = len - 1; i >= 0; i--) {
		int feedback = ((reg & top) != 0) != ((bits[i] & 1u) != 0);

		reg = (uint8_t)((reg << 1) & mask);
		if (feedback) reg ^= low;
	}
	return reg;
}

// Re-encode the decoded inputs and count coded bits that disagree with what was received.
static int mismatch_count(const air_group *g, int nbits, int n1, const uint8_t *dec, uint8_t *enc)
{
	int state = 0, bad = 0;

	for (int n = 1; n <= nbits; n++) {
		int bit = dec[n - 1] & 1u;
		unsigned involved = (unsigned)((bit << 4) | state);

		for (int l = 0; l < 3; l++)
			enc[(n - 1) * 3 + l] = parity5((uint8_t)(involved & TAPS[l]));
		state = (bit << 3) | (state >> 1);
	}
	for (int group = 0; group < 2; group++) {
		const air_punct *p = group ? g->p2 : g->p1;
		int coded = group ? g->coded2 : g->coded1;
		int off = group ? g->off2 : g->off1;
		int base = group ? n1 : 0;

		for (int j = 1; j <= coded; j++) {
			int k = puncture_k(p, j);

			if (enc[(base + (k - 1) / 3) * 3 + (k - 1) % 3] != g->c[off + j - 1]) bad++;
		}
	}
	return bad;
}

static void reorder_class(const uint8_t **in, const uint8_t *tab, int count, int nframes, uint8_t *frames)
{
	for (int bit = 0; bit < count; bit++)
		for (int f = 0; f < nframes; f++)
			frames[f * 137 + tab[bit] - 1] = (*in)[bit * nframes + f];
	*in += count * nframes;
}

static void reorder(const uint8_t *type1, int nframes, uint8_t *frames)
{
	const uint8_t *in = type1;

	reorder_class(&in, CLASS0_BITS, 51, nframes, frames);
	reorder_class(&in, CLASS1_BITS, 56, nframes, frames);
	reorder_class(&in, CLASS2_BITS, 30, nframes, frames);
}

void tetra_air_slot(const uint8_t in[54], int stolen, uint8_t out[274], uint8_t bfi[2],
		    tetra_air_work *w)
{
	int class0 = stolen ? CLASS0_HALF : CLASS0_FULL;
	int class1 = stolen ? CLASS1_HALF : CLASS1_FULL;
	int class2 = stolen ? CLASS2_HALF : CLASS2_FULL;
	int parity = stolen ? PARITY_HALF : PARITY_FULL;
	int coded = stolen ? 216 : 432;
	int n1 = class1, nbits = class1 + class2 + parity + TAIL;
	uint8_t *p = w->in, *c = w->c;
	air_group g;

	for (int i = 0; i < 432; i++)
		p[i] = (uint8_t)(in[i >> 3] >> (7 - (i & 7)) & 1u);
	if (!stolen)
		for (int col = 0; col < 18; col++)
			for (int line = 0; line < 24; line++)
				c[line * 18 + col] = p[col * 24 + line];
	else
		for (int i = 0; i < 216; i++)
			c[i] = p[216 + (101 * (i + 1)) % 216];

	g.c = c;
	g.off1 = class0;
	g.coded1 = class1 * 3 / 2;
	g.off2 = class0 + g.coded1;
	g.coded2 = coded - class0 - g.coded1;
	g.p1 = &PUNC_8_12;
	g.p2 = stolen ? &PUNC_8_17 : &PUNC_8_18;

	for (int i = 0; i < class0; i++) w->type1[i] = c[i];
	viterbi_run(&g, nbits, n1, w->dec, w->surv);
	for (int i = 0; i < nbits; i++) w->type1[class0 + i] = w->dec[i];

	// Class 2 starts after class 0 and class 1; its parity follows.
	const uint8_t *c2 = w->type1 + class0 + class1;
	uint8_t crc;
	int crc_ok;

	if (!stolen)
		crc = speech_crc(c2, 60, 7, 0x09);
	else
		crc = speech_crc(c2, 30, 4, 0x03);
	int crcbits = stolen ? PARITY_HALF : PARITY_FULL - 1;
	crc_ok = 1;
	for (int i = 0; i < crcbits && crc_ok; i++)
		crc_ok = ((crc >> i) & 1u) == (c2[class2 + i] & 1u);
	if (crc_ok) {
		if (!stolen) {
			// Clause 5.5.1: b8 is the sum of the 60 class-2 bits and the seven CRC bits.
			uint8_t sum = 0;

			for (int i = 0; i < 67; i++) sum ^= (uint8_t)(c2[i] & 1u);
			crc_ok = sum == (c2[67] & 1u);
		}
		int mismatches = mismatch_count(&g, nbits, n1, w->dec, w->enc);

		crc_ok = mismatches <= (stolen ? 16 : 28);
	}

	bfi[0] = stolen ? 1 : (uint8_t)!crc_ok;
	bfi[1] = (uint8_t)!crc_ok;
	if (!stolen)
		reorder(w->type1, 2, out);
	else {
		reorder(w->type1, 1, out + 137);
		for (int i = 0; i < 137; i++) out[i] = 0;
	}
}
