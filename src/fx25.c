// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32 APRS: FX.25 and Reed-Solomon (see fx25.h). Port of the APRS LoRa+ tracker's fx25.cpp.
#include "fx25.h"
#include "mini.h"

static const struct { uint64_t value; uint8_t data, check; } tags[FX25_TAG_MAX + 1] = {
	{ 0, 0, 0 },					// (tag 0 is not used)
	{ 0xB74DB7DF8A532F3EULL, 239, 16 },		// 0x01 RS(255,239)
	{ 0x26FF60A600CC8FDEULL, 128, 16 },		// 0x02 RS(144,128)
	{ 0xC7DC0508F3D9B09EULL,  64, 16 },		// 0x03 RS(80,64)
	{ 0x8F056EB4369660EEULL,  32, 16 },		// 0x04 RS(48,32)
	{ 0x6E260B1AC5835FAEULL, 223, 32 },		// 0x05 RS(255,223)
	{ 0xFF94DC634F1CFF4EULL, 128, 32 },		// 0x06 RS(160,128)
	{ 0x1EB7B9CDBC09C00EULL,  64, 32 },		// 0x07 RS(96,64)
	{ 0xDBF869BD2DBB1776ULL,  32, 32 },		// 0x08 RS(64,32)
	{ 0x3ADB0C13DEAE2836ULL, 191, 64 },		// 0x09 RS(255,191)
	{ 0xAB69DB6A543188D6ULL, 128, 64 },		// 0x0A RS(192,128)
	{ 0x4A4ABEC4A724B796ULL,  64, 64 },		// 0x0B RS(128,64)
};

// GF(2^8), x^8 + x^4 + x^3 + x^2 + 1 (0x11d): powers of alpha and their logarithms, in flash (RAM is short)
static const uint8_t gexp[512] = {
	1, 2, 4, 8, 16, 32, 64, 128, 29, 58, 116, 232, 205, 135, 19, 38, 76, 152, 45, 90, 180, 117, 234, 201,
	143, 3, 6, 12, 24, 48, 96, 192, 157, 39, 78, 156, 37, 74, 148, 53, 106, 212, 181, 119, 238, 193, 159, 35,
	70, 140, 5, 10, 20, 40, 80, 160, 93, 186, 105, 210, 185, 111, 222, 161, 95, 190, 97, 194, 153, 47, 94, 188,
	101, 202, 137, 15, 30, 60, 120, 240, 253, 231, 211, 187, 107, 214, 177, 127, 254, 225, 223, 163, 91, 182, 113, 226,
	217, 175, 67, 134, 17, 34, 68, 136, 13, 26, 52, 104, 208, 189, 103, 206, 129, 31, 62, 124, 248, 237, 199, 147,
	59, 118, 236, 197, 151, 51, 102, 204, 133, 23, 46, 92, 184, 109, 218, 169, 79, 158, 33, 66, 132, 21, 42, 84,
	168, 77, 154, 41, 82, 164, 85, 170, 73, 146, 57, 114, 228, 213, 183, 115, 230, 209, 191, 99, 198, 145, 63, 126,
	252, 229, 215, 179, 123, 246, 241, 255, 227, 219, 171, 75, 150, 49, 98, 196, 149, 55, 110, 220, 165, 87, 174, 65,
	130, 25, 50, 100, 200, 141, 7, 14, 28, 56, 112, 224, 221, 167, 83, 166, 81, 162, 89, 178, 121, 242, 249, 239,
	195, 155, 43, 86, 172, 69, 138, 9, 18, 36, 72, 144, 61, 122, 244, 245, 247, 243, 251, 235, 203, 139, 11, 22,
	44, 88, 176, 125, 250, 233, 207, 131, 27, 54, 108, 216, 173, 71, 142, 1, 2, 4, 8, 16, 32, 64, 128, 29,
	58, 116, 232, 205, 135, 19, 38, 76, 152, 45, 90, 180, 117, 234, 201, 143, 3, 6, 12, 24, 48, 96, 192, 157,
	39, 78, 156, 37, 74, 148, 53, 106, 212, 181, 119, 238, 193, 159, 35, 70, 140, 5, 10, 20, 40, 80, 160, 93,
	186, 105, 210, 185, 111, 222, 161, 95, 190, 97, 194, 153, 47, 94, 188, 101, 202, 137, 15, 30, 60, 120, 240, 253,
	231, 211, 187, 107, 214, 177, 127, 254, 225, 223, 163, 91, 182, 113, 226, 217, 175, 67, 134, 17, 34, 68, 136, 13,
	26, 52, 104, 208, 189, 103, 206, 129, 31, 62, 124, 248, 237, 199, 147, 59, 118, 236, 197, 151, 51, 102, 204, 133,
	23, 46, 92, 184, 109, 218, 169, 79, 158, 33, 66, 132, 21, 42, 84, 168, 77, 154, 41, 82, 164, 85, 170, 73,
	146, 57, 114, 228, 213, 183, 115, 230, 209, 191, 99, 198, 145, 63, 126, 252, 229, 215, 179, 123, 246, 241, 255, 227,
	219, 171, 75, 150, 49, 98, 196, 149, 55, 110, 220, 165, 87, 174, 65, 130, 25, 50, 100, 200, 141, 7, 14, 28,
	56, 112, 224, 221, 167, 83, 166, 81, 162, 89, 178, 121, 242, 249, 239, 195, 155, 43, 86, 172, 69, 138, 9, 18,
	36, 72, 144, 61, 122, 244, 245, 247, 243, 251, 235, 203, 139, 11, 22, 44, 88, 176, 125, 250, 233, 207, 131, 27,
	54, 108, 216, 173, 71, 142, 1, 2
};
static const uint8_t glog[256] = {
	0, 0, 1, 25, 2, 50, 26, 198, 3, 223, 51, 238, 27, 104, 199, 75, 4, 100, 224, 14, 52, 141, 239, 129,
	28, 193, 105, 248, 200, 8, 76, 113, 5, 138, 101, 47, 225, 36, 15, 33, 53, 147, 142, 218, 240, 18, 130, 69,
	29, 181, 194, 125, 106, 39, 249, 185, 201, 154, 9, 120, 77, 228, 114, 166, 6, 191, 139, 98, 102, 221, 48, 253,
	226, 152, 37, 179, 16, 145, 34, 136, 54, 208, 148, 206, 143, 150, 219, 189, 241, 210, 19, 92, 131, 56, 70, 64,
	30, 66, 182, 163, 195, 72, 126, 110, 107, 58, 40, 84, 250, 133, 186, 61, 202, 94, 155, 159, 10, 21, 121, 43,
	78, 212, 229, 172, 115, 243, 167, 87, 7, 112, 192, 247, 140, 128, 99, 13, 103, 74, 222, 237, 49, 197, 254, 24,
	227, 165, 153, 119, 38, 184, 180, 124, 17, 68, 146, 217, 35, 32, 137, 46, 55, 63, 209, 91, 149, 188, 207, 205,
	144, 135, 151, 178, 220, 252, 190, 97, 242, 86, 211, 171, 20, 42, 93, 158, 132, 60, 57, 83, 71, 109, 65, 162,
	31, 45, 67, 216, 183, 123, 164, 118, 196, 23, 73, 236, 127, 12, 111, 246, 108, 161, 59, 82, 41, 157, 85, 170,
	251, 96, 134, 177, 187, 204, 62, 90, 203, 89, 95, 176, 156, 169, 160, 81, 11, 245, 22, 235, 122, 117, 44, 215,
	79, 174, 213, 233, 230, 231, 173, 232, 116, 214, 244, 234, 168, 80, 88, 175
};
static inline uint8_t gmul(uint8_t a, uint8_t b) { return a && b ? gexp[glog[a] + glog[b]] : 0; }
static inline uint8_t gdiv(uint8_t a, uint8_t b) { return a ? gexp[glog[a] + 255 - glog[b]] : 0; }	// b != 0
static int pop64(uint64_t v) { int n = 0; while (v) { v &= v - 1; n++; } return n; }

uint64_t fx25_tag_value(int t) { return t >= FX25_TAG_MIN && t <= FX25_TAG_MAX ? tags[t].value : 0; }
int fx25_tag_data(int t) { return t >= FX25_TAG_MIN && t <= FX25_TAG_MAX ? tags[t].data : 0; }
int fx25_tag_check(int t) { return t >= FX25_TAG_MIN && t <= FX25_TAG_MAX ? tags[t].check : 0; }

int fx25_pick_tag(int check, int dlen)
{
	int best = 0;
	for (int t = FX25_TAG_MIN; t <= FX25_TAG_MAX; t++)
		if (tags[t].check == check && dlen <= tags[t].data && (!best || tags[t].data < tags[best].data)) best = t;
	return best;
}

int fx25_match_tag(uint64_t reg)
{
	int best = 0, err = FX25_TAG_ERRORS + 1;
	for (int t = FX25_TAG_MIN; t <= FX25_TAG_MAX; t++) { int e = pop64(reg ^ tags[t].value); if (e < err) { err = e; best = t; } }
	return best;
}

int fx25_stuff(const uint8_t *frame, int len, uint8_t out[FX25_MAX_DATA])
{
	memset(out, 0, FX25_MAX_DATA);
	const int max = FX25_MAX_DATA * 8;
	int nb = 0, over = 0, ones = 0;
#define PUT(b) do { if (nb >= max) over = 1; else { if (b) out[nb >> 3] |= (uint8_t)(1 << (nb & 7)); nb++; } } while (0)
	for (int i = 0; i < 8; i++) PUT((0x7E >> i) & 1);	// opening flag
	uint16_t c = 0xFFFF;					// the FCS (CRC-16/X.25)
	for (int i = 0; i < len; i++) { c ^= frame[i]; for (int b = 0; b < 8; b++) c = c & 1 ? (uint16_t)((c >> 1) ^ 0x8408) : (uint16_t)(c >> 1); }
	c = (uint16_t)~c;
	for (int i = 0; i < len + 2; i++) {
		uint8_t v = i < len ? frame[i] : i == len ? (uint8_t)c : (uint8_t)(c >> 8);
		for (int b = 0; b < 8; b++) {
			int x = (v >> b) & 1;
			PUT(x);
			if (x) { if (++ones == 5) { PUT(0); ones = 0; } } else ones = 0;
		}
	}
	for (int i = 0; i < 8; i++) PUT((0x7E >> i) & 1);	// closing flag
#undef PUT
	if (over) return 0;
	int used = (nb + 7) >> 3;
	uint8_t m = 1;						// pad with flag bits (the pattern keeps turning, as an idle line)
	while (nb < max) { if (0x7E & m) out[nb >> 3] |= (uint8_t)(1 << (nb & 7)); nb++; m = (uint8_t)(m << 1 | m >> 7); }
	return used;
}

void rs_encode(int fcr, int nroots, const uint8_t *data, int k, uint8_t *check)
{
	uint8_t g[FX25_MAX_CHECK + 1], r[FX25_MAX_CHECK];
	memset(g, 0, sizeof g); g[0] = 1;
	for (int i = 0; i < nroots; i++) {			// times (x + alpha^(fcr + i))
		uint8_t root = gexp[fcr + i];
		for (int m = i + 1; m > 0; m--) g[m] = (uint8_t)(g[m - 1] ^ gmul(g[m], root));
		g[0] = gmul(g[0], root);
	}
	memset(r, 0, sizeof r);
	for (int i = 0; i < k; i++) {
		uint8_t fb = (uint8_t)(data[i] ^ r[0]);
		for (int j = 0; j < nroots - 1; j++) r[j] = (uint8_t)(r[j + 1] ^ gmul(fb, g[nroots - 1 - j]));
		r[nroots - 1] = gmul(fb, g[0]);
	}
	memcpy(check, r, (size_t)nroots);
}

static int syndromes(int fcr, int nroots, const uint8_t *block, int n, uint8_t *s)
{
	int any = 0;
	for (int j = 0; j < nroots; j++) {			// S_j = c(alpha^(fcr + j))
		uint8_t x = gexp[fcr + j], acc = 0;
		for (int i = 0; i < n; i++) acc = (uint8_t)(gmul(acc, x) ^ block[i]);
		s[j] = acc; any |= acc;
	}
	return any;
}

int rs_decode(int fcr, int nroots, uint8_t *block, int n, int *positions)
{
	uint8_t s[FX25_MAX_CHECK];
	if (!syndromes(fcr, nroots, block, n, s)) return 0;
	// Berlekamp-Massey
	uint8_t lam[FX25_MAX_CHECK + 2], bp[FX25_MAX_CHECK + 2], tmp[FX25_MAX_CHECK + 2];
	memset(lam, 0, sizeof lam); memset(bp, 0, sizeof bp);
	lam[0] = 1; bp[0] = 1;
	int L = 0, m = 1;
	uint8_t bb = 1;
	for (int i = 0; i < nroots; i++) {
		uint8_t d = s[i];
		for (int j = 1; j <= L; j++) d ^= gmul(lam[j], s[i - j]);
		if (!d) { m++; continue; }
		uint8_t coef = gdiv(d, bb);
		if (2 * L <= i) {
			memcpy(tmp, lam, sizeof lam);
			for (int j = 0; j + m <= nroots; j++) lam[j + m] ^= gmul(coef, bp[j]);
			L = i + 1 - L;
			memcpy(bp, tmp, sizeof lam);
			bb = d; m = 1;
		} else {
			for (int j = 0; j + m <= nroots; j++) lam[j + m] ^= gmul(coef, bp[j]);
			m++;
		}
	}
	if (L == 0 || L > nroots / 2) return -1;
	uint8_t om[FX25_MAX_CHECK];				// Omega = S * Lambda mod x^nroots
	for (int i = 0; i < nroots; i++) { uint8_t v = 0; for (int j = 0; j <= i && j <= L; j++) v ^= gmul(lam[j], s[i - j]); om[i] = v; }
	// Chien search and Forney: the byte at index i has the locator alpha^(n - 1 - i)
	int found = 0, pos[FX25_MAX_CHECK / 2 + 1];
	uint8_t val[FX25_MAX_CHECK / 2 + 1];
	for (int i = 0; i < n; i++) {
		int e = n - 1 - i;
		uint8_t xinv = gexp[(255 - e % 255) % 255], sum = 0, xp = 1;
		for (int j = 0; j <= L; j++) { sum ^= gmul(lam[j], xp); xp = gmul(xp, xinv); }
		if (sum) continue;
		if (found >= L) return -1;
		uint8_t num = 0, den = 0; xp = 1;
		for (int j = 0; j < nroots; j++) { num ^= gmul(om[j], xp); xp = gmul(xp, xinv); }
		xp = 1;
		for (int j = 1; j <= L; j += 2) { den ^= gmul(lam[j], xp); xp = gmul(xp, gmul(xinv, xinv)); }	// odd terms
		if (!den) return -1;
		uint8_t v = gdiv(num, den);
		if (fcr == 0) v = gmul(v, gexp[e % 255]);	// X^(1 - fcr)
		pos[found] = i; val[found] = v; found++;
	}
	if (found != L) return -1;
	for (int f = 0; f < found; f++) block[pos[f]] ^= val[f];
	if (syndromes(fcr, nroots, block, n, s)) { for (int f = 0; f < found; f++) block[pos[f]] ^= val[f]; return -1; }
	if (positions) for (int f = 0; f < found; f++) positions[f] = pos[f];
	return found;
}

int fx25_decode_block(int nroots, uint8_t *block, int zero_from)
{
	int pos[FX25_MAX_CHECK / 2 + 1];
	int r = rs_decode(1, nroots, block, FX25_BLOCK, pos);
	if (r > 0)
		for (int f = 0; f < r; f++)
			if (pos[f] >= zero_from && pos[f] < FX25_BLOCK - nroots) {	// a byte never sent can't have been wrong
				return -1;				// (the caller's copy is discarded)
			}
	return r;
}
