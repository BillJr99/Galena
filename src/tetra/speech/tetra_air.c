// SPDX-License-Identifier: GPL-3.0-or-later
#include "tetra_air.h"

// Class bit positions of a speech frame (1-based), and the CRC masks over class 2.
static const uint8_t TAB0[51] = {35, 36, 37, 38, 39, 40, 41, 42, 43, 47, 48, 56, 61, 62, 63, 64, 65, 66,
	67, 68, 69, 70, 74, 75, 83, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 101, 102, 110, 115, 116,
	117, 118, 119, 120, 121, 122, 123, 124, 128, 129, 137};
static const uint8_t TAB1[56] = {58, 85, 112, 54, 81, 108, 135, 50, 77, 104, 131, 45, 72, 99, 126,
	55, 82, 109, 136, 5, 13, 34, 8, 16, 17, 22, 23, 24, 25, 26, 6, 14, 7, 15, 60, 87, 114, 46, 73,
	100, 127, 44, 71, 98, 125, 33, 49, 76, 103, 130, 59, 86, 113, 57, 84, 111};
static const uint8_t TAB2[30] = {18, 19, 20, 21, 31, 32, 53, 80, 107, 134, 1, 2, 3, 4, 9, 10, 11, 12,
	27, 28, 29, 30, 52, 79, 106, 133, 51, 78, 105, 132};
static const uint64_t CRC_MASK[8] = {0x00B79CACC1B5D191ull, 0x016F3959836BA322ull,
	0x02DE72B306D74644ull, 0x050B79CACC1B5D19ull, 0x0A16F3959836BA32ull, 0x042DE72B306D7464ull,
	0x085BCE5660DAE8C8ull, 0x0F928B9BBF6CB08Full};
static const uint32_t FS_CRC_MASK[4] = {0x07AC8F59u, 0x08F591EBu, 0x11EB23D6u, 0x23D647ACu};

// The three coded bits of each register value, G = {0x1F, 0x1B, 0x15}.
static const uint8_t BRANCH[32] = {0, 7, 3, 4, 5, 2, 6, 1, 3, 4, 0, 7, 6, 1, 5, 2,
	7, 0, 4, 3, 2, 5, 1, 6, 4, 3, 7, 0, 1, 6, 2, 5};

// Hard-decision branch cost; a received 1 that should be 0 costs more, as a soft decoder does.
static uint16_t air_cost(uint8_t b, unsigned v)
{
	return b == v ? 0 : (uint16_t)(1 + (b >> 1));
}

void tetra_air_slot(const uint8_t in[54], int stolen, uint8_t out[274], uint8_t bfi[2],
		    tetra_air_work *w)
{
	uint8_t *p = w->in;
	for (int i = 0; i < 432; i++)
		p[i] = (uint8_t)(in[i >> 3] >> (7 - (i & 7)) & 1u);
	uint8_t *c = w->c, *dec = w->dec;
	uint16_t *surv = w->surv;
	const uint8_t *s;
	int n0, n1, n2, ncrc, steps, k;

	if (!stolen) {
		for (int col = 0; col < 18; col++)
			for (int l = 0; l < 24; l++)
				c[l * 18 + col] = p[col * 24 + l];
		s = c;
	} else {
		for (int i = 0; i < 216; i++)
			c[i] = p[216 + (101 * (i + 1)) % 216];
		s = c;
	}
	n0 = stolen ? 51 : 102;
	n1 = stolen ? 56 : 112;
	n2 = stolen ? 30 : 60;
	ncrc = stolen ? 4 : 8;
	steps = n1 + n2 + ncrc + 4;
	uint16_t metric[16], next[16];
	for (k = 0; k < 16; k++) metric[k] = (uint16_t)(k ? 0x3FFF : 0);
	int pos = n0;
	int over = 0;
	for (k = 0; k < steps; k++) {
		unsigned have;
		uint16_t cost[8] = {0, 0, 0, 0, 0, 0, 0, 0};
		if (k < n1) {
			unsigned p = (unsigned)k & 7;
			have = (p & 1) == 0 ? 3u : 1u;
		} else {
			unsigned p = (unsigned)(k - n1) & 7;
			have = (p == 0 || (!stolen && p == 4)) ? 7u : 3u;
		}
		for (unsigned j = 0; j < 3; j++) if ((have >> j) & 1u) {
			uint8_t b;

			if (pos < 432) b = s[pos++];
			else { b = 0; over = 1; }
			for (unsigned v = 0; v < 8; v++)
				cost[v] = (uint16_t)(cost[v] + air_cost(b, (v >> j) & 1u));
		}
		uint16_t sv = 0;
		for (unsigned ns = 0; ns < 16; ns++) {
			unsigned ps = (ns << 1) & 0xEu;
			unsigned reg = ((ns & 8u) << 1) | ps;
			uint16_t m0 = (uint16_t)(metric[ps] + cost[BRANCH[reg]]);
			uint16_t m1 = (uint16_t)(metric[ps | 1u] + cost[BRANCH[reg | 1u]]);
			if (m1 < m0) { next[ns] = m1; sv = (uint16_t)(sv | (1u << ns)); }
			else next[ns] = m0;
		}
		surv[k] = sv;
		for (unsigned st = 0; st < 16; st++) metric[st] = next[st];
	}
	unsigned st = 0;
	for (k = steps - 1; k >= 0; k--) {
		dec[k] = (uint8_t)((st >> 3) & 1u);
		st = ((st << 1) & 0xEu) | ((surv[k] >> st) & 1u);
	}

	// CRC over class 2.
	int bad = over;
	{
		const uint8_t *c2 = dec + n1;
		for (int j = 0; j < ncrc; j++) {
			unsigned par = 0;
			for (int i = 0; i < n2; i++) {
				unsigned bit = stolen ? ((FS_CRC_MASK[j] >> i) & 1u)
						       : (unsigned)((CRC_MASK[j] >> i) & 1ull);
				par ^= bit & c2[i];
			}
			if (par != c2[n2 + j]) bad = 1;
		}
	}

	// Reorder into the codec's 137-bit order (frame 1 then frame 2).
	if (!stolen) {
		for (int i = 0; i < 51; i++) {
			out[TAB0[i] - 1] = (uint8_t)s[2 * i] & 1u;
			out[137 + TAB0[i] - 1] = (uint8_t)s[2 * i + 1] & 1u;
		}
		for (int i = 0; i < 56; i++) {
			out[TAB1[i] - 1] = dec[2 * i];
			out[137 + TAB1[i] - 1] = dec[2 * i + 1];
		}
		for (int i = 0; i < 30; i++) {
			out[TAB2[i] - 1] = dec[n1 + 2 * i];
			out[137 + TAB2[i] - 1] = dec[n1 + 2 * i + 1];
		}
		bfi[0] = bfi[1] = (uint8_t)bad;
	} else {
		uint8_t *o = out + 137;
		for (int i = 0; i < 51; i++) o[TAB0[i] - 1] = (uint8_t)s[i] & 1u;
		for (int i = 0; i < 56; i++) o[TAB1[i] - 1] = dec[i];
		for (int i = 0; i < 30; i++) o[TAB2[i] - 1] = dec[n1 + i];
		for (int i = 0; i < 137; i++) out[i] = 0;
		bfi[0] = 1;
		bfi[1] = (uint8_t)bad;
	}
}
