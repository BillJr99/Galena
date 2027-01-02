// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: CTCSS tone and DCS code finder (tonefind.h).
//  - The 8 kHz audio goes down to 1 kHz through a second-order CIC (two sums of 8), which is enough for what is under
//    300 Hz, and loses its DC.
//  - CTCSS: a Goertzel filter per tone over one second (bins 1 Hz wide; the closest tones are 2.3 Hz apart) with a
//    triangular window, sample by sample. A tone is found when it stands well above the other bins and carries a real
//    part of the energy (the rule of the APRS LoRa+ app's detector), in one to three windows running by how plain it is.
//  - DCS: the sign of the audio sampled at 134.4 bit/s by a clock that the edges pull; the last 23 bits are a word when
//    their Golay (23,12) parity fits, bits 9 to 11 are 100 and the 9-bit code is one of the 104; three times the same.
#include "tonefind.h"

tonefind_t tonefind;
uint8_t tonefind_dcs_swap;
const uint16_t tonefind_ctcss[51] = { 0, 670, 693, 719, 744, 770, 797, 825, 854, 885, 915, 948, 974, 1000, 1035, 1072, 1109,
	1148, 1188, 1230, 1273, 1318, 1365, 1413, 1462, 1500, 1567, 1598, 1622, 1655, 1679, 1713, 1738, 1773, 1799, 1835,
	1862, 1899, 1928, 1966, 1995, 2035, 2065, 2107, 2181, 2257, 2291, 2336, 2418, 2503, 2541 };
const uint16_t tonefind_dcs[104] = { 023, 025, 026, 031, 032, 036, 043, 047, 051, 053, 054, 065, 071, 072, 073, 074,
	0114, 0115, 0116, 0122, 0125, 0131, 0132, 0134, 0143, 0145, 0152, 0155, 0156, 0162, 0165, 0172, 0174, 0205, 0212,
	0223, 0225, 0226, 0243, 0244, 0245, 0246, 0251, 0252, 0255, 0261, 0263, 0265, 0266, 0271, 0274, 0306, 0311, 0315,
	0325, 0331, 0332, 0343, 0346, 0351, 0356, 0364, 0365, 0371, 0411, 0412, 0413, 0423, 0431, 0432, 0445, 0446, 0452,
	0454, 0455, 0462, 0464, 0465, 0466, 0503, 0506, 0516, 0523, 0526, 0532, 0546, 0565, 0606, 0612, 0624, 0627, 0631,
	0632, 0654, 0662, 0664, 0703, 0712, 0723, 0731, 0732, 0734, 0743, 0754 };
// 2 cos(2 pi f / 1000) x 16384 for the 50 tones
static const int16_t coef[50] = { 29907, 29710, 29481, 29252, 29007, 28745, 28463, 28163, 27831, 27500, 27125, 26821,
	26510, 26080, 25612, 25130, 24607, 24055, 23460, 22833, 22160, 21437, 20680, 19888, 19261, 18128, 17593, 17174,
	16592, 16164, 15551, 15096, 14453, 13971, 13297, 12787, 12082, 11525, 10789, 10224, 9438, 8845, 8009, 6524, 4984,
	4291, 3371, 1688, -62, -844 };

#define WIN 1000			// samples at 1 kHz: one second
static int32_t s1[50], s2[50];
static uint32_t i1, i2, c1, c2;
static int32_t dc;	// the CIC's integrators and combs, the DC
static uint16_t phase8, wpos;
static uint64_t energy;
static uint8_t last_tone, same_tone, last_dcs[2], dcs_hits[2], dcs_state;	// (DCS: a candidate as heard, and one upside down)
static uint32_t dcs_reg, dcs_ph;

uint32_t tonefind_dcs_word(uint16_t code)
{
	uint32_t d = 0x800u | (code & 0x1FF), v = d << 11;
	for (int i = 22; i >= 11; i--) if (v >> i & 1) v ^= 0xC75u << (i - 11);
	return (v & 0x7FF) << 12 | d;
}
void tonefind_restart(void)		// 1.8: a new signal: listen from scratch, the last result kept until there is another
{
	for (int i = 0; i < 50; i++) s1[i] = s2[i] = 0;
	i1 = i2 = c1 = c2 = dc = 0; phase8 = wpos = 0; energy = 0;
	last_tone = same_tone = 0; last_dcs[0] = last_dcs[1] = 255; dcs_hits[0] = dcs_hits[1] = 0; dcs_state = 0; dcs_reg = 0; dcs_ph = 0;
}
void tonefind_reset(void)
{
	tonefind_restart();
	tonefind.kind = 0; tonefind.index = 0; tonefind.inverted = 0; tonefind.share = 0; tonefind.value = 0; tonefind.windows = 0;
	tonefind.heard = tonefind.hshare = tonefind.chip = 0;
}
static uint64_t bin_power(int i)		// s1^2 + s2^2 - coef s1 s2, scaled down to stay in 64 bits
{
	int64_t a = s1[i] >> 4, b = s2[i] >> 4;
	int64_t v = a * a + b * b - ((a * b * coef[i]) >> 14);
	return v > 0 ? (uint64_t)v : 0;
}
static void ctcss_window(void)
{
	uint64_t best = 0, total = 0;
	int bi = 0;
	for (int i = 0; i < 50; i++) { uint64_t p = bin_power(i); total += p; if (p > best) { best = p; bi = i; } }
	// the other bins, without the two beside the best (the window spreads a little into them)
	uint64_t rest = total - best; int nrest = 49;
	if (bi > 0) { rest -= bin_power(bi - 1); nrest--; }
	if (bi < 49) { rest -= bin_power(bi + 1); nrest--; }
	// 1.8 (the owner: "detects wrong tones"): a talker's low voice slides over several bins in a second and was taken
	// for a tone. A real one stands still: its bin well over the ones two and three away, and over the two beside it
	int still = 1;
	for (int d = -3; d <= 3; d++) if (d && bi + d >= 0 && bi + d < 50 && bin_power(bi + d) * (d == 1 || d == -1 ? 3u : 10u) > best) still = 0;
	for (int i = 0; i < 50; i++) s1[i] = s2[i] = 0;
	uint64_t others = rest / (uint64_t)nrest;
	// a pure tone gives best = energy x 3 WIN / 8 (triangular window): its part of the energy, in percent
	uint64_t full = (energy >> 8) * (3u * WIN / 8u);
	uint32_t share = full ? (uint32_t)(best * 100u / full) : 0;
	if (share > 100) share = 100;
	energy = 0;
	tonefind.windows++;
	tonefind.heard = (uint8_t)(bi + 1); tonefind.hshare = (uint8_t)share;
	int tone = still && best > 8 * others && share >= 2 ? bi + 1 : 0;
	same_tone = (uint8_t)(!tone ? 0 : tone == last_tone ? (same_tone < 9 ? same_tone + 1 : 9) : 1);
	// how many windows running: one for a plain tone (most of the audio), two for a fair one, three for one deep under voice
	int need = best > 40 * others && share >= 50 ? 1 : share >= 10 ? 2 : 3;
	if (tone && same_tone >= need && !dcs_hits[0] && !dcs_hits[1] && !tonefind.chip) {
		tonefind.kind = 1; tonefind.index = (uint8_t)tone; tonefind.value = tonefind_ctcss[tone]; tonefind.share = (uint8_t)share;
	}
	last_tone = (uint8_t)tone;
}
// Many codes upside down are another code the right way up (023 inverted is 047): the same signal with two names. The
// name the right way up is given when there is one; "inverted" only for a signal that has no such name.
static void dcs_bit(int bit)
{
	dcs_reg = (dcs_reg >> 1 | (uint32_t)bit << 22) & 0x7FFFFF;	// (sent lowest bit first)
	for (int inv = 0; inv < 2; inv++) {
		uint32_t w = inv ? dcs_reg ^ 0x7FFFFF : dcs_reg;
		if ((w & 0xE00) != 0x800 || tonefind_dcs_word((uint16_t)(w & 0x1FF)) != w) continue;
		int k = -1;
		for (int i = 0; i < 104; i++) if (tonefind_dcs[i] == (w & 0x1FF)) { k = i; break; }
		if (k < 0) continue;
		if (k == last_dcs[inv]) { if (dcs_hits[inv] < 250) dcs_hits[inv]++; } else { last_dcs[inv] = (uint8_t)k; dcs_hits[inv] = 1; }
	}
	int use = dcs_hits[0] >= 3 ? 0 : dcs_hits[1] >= 4 && !dcs_hits[0] ? 1 : -1;
	if (use < 0 || tonefind.chip) return;
	tonefind.kind = 2; tonefind.index = last_dcs[use]; tonefind.value = tonefind_dcs[last_dcs[use]];
	tonefind.inverted = (uint8_t)use;
}
static void sample_1k(int32_t x)
{
	dc += (x - dc) >> 8;			// (a quarter of a second)
	x -= dc;
	// CTCSS
	int32_t w = wpos < WIN / 2 ? wpos : WIN - wpos;	// triangular window, 0..500
	int32_t xw = (x * w) >> 9;
	energy += (uint64_t)((int64_t)xw * xw);
	for (int i = 0; i < 50; i++) {
		int32_t s0 = xw + (int32_t)(((int64_t)coef[i] * s1[i]) >> 14) - s2[i];
		s2[i] = s1[i]; s1[i] = s0;
	}
	if (++wpos >= WIN) { wpos = 0; ctcss_window(); }
	// DCS: 134.4 bit/s; an edge belongs on a bit boundary (the clock at 0)
	int st = x > 0;
	if (st != dcs_state) { dcs_state = (uint8_t)st; uint32_t p = dcs_ph; dcs_ph = p < 0x80000000u ? p - p / 4 : p + (0u - p) / 4; }
	uint32_t before = dcs_ph;
	dcs_ph += 577236829u;			// 134.4 / 1000 of a turn
	if ((before ^ dcs_ph) & 0x80000000u && !(dcs_ph & 0x80000000u)) {}	// (wrapped: a boundary)
	else if (!(before & 0x80000000u) && (dcs_ph & 0x80000000u)) dcs_bit(st ^ (tonefind_dcs_swap & 1));	// the middle of the bit
}
void tonefind_samples(const int16_t *s, int n)
{
	for (int k = 0; k < n; k++) {
		i1 += (uint32_t)s[k]; i2 += i1;			// (they wrap; the combs undo it)
		if (++phase8 < 8) continue;
		phase8 = 0;
		uint32_t d1 = i2 - c1; c1 = i2;
		int32_t d2 = (int32_t)(d1 - c2); c2 = d1;
		sample_1k(d2 >> 6);			// the CIC's gain is 64
	}
}
// 1.8: the code was read from audio that is the other way up (the chip's own decoder says so, or #): its right name
void tonefind_dcs_turn(void)
{
	if (tonefind.kind != 2) return;
	uint32_t w = tonefind_dcs_word(tonefind.value) ^ (tonefind.inverted ? 0u : 0x7FFFFFu);	// the bits as they really are
	for (int r = 0; r < 23; r++, w = (w >> 1 | (w & 1) << 22) & 0x7FFFFF)
		for (int i = 0; i < 104; i++) if (tonefind_dcs_word(tonefind_dcs[i]) == w) {
			tonefind.index = (uint8_t)i; tonefind.value = tonefind_dcs[i]; tonefind.inverted = 0; return;
		}
	tonefind.inverted ^= 1;
}
