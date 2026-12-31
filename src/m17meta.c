// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: M17's LSF META field, GNSS position and text (m17meta.h)
#include "m17meta.h"

static int32_t s24(const uint8_t *p) { int32_t v = (int32_t)((uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2]); return v & 0x800000 ? v - 0x1000000 : v; }
static void p24(uint8_t *p, int32_t v) { uint32_t u = (uint32_t)v & 0xFFFFFF; p[0] = (uint8_t)(u >> 16); p[1] = (uint8_t)(u >> 8); p[2] = (uint8_t)u; }

int m17_gnss_decode(const uint8_t m[14], m17_gnss_t *g)
{
	g->type = m[0] & 15;
	g->flags = (uint8_t)((m[1] & 0x80 ? M17G_POS : 0) | (m[1] & 0x40 ? M17G_ALT : 0) | (m[1] & 0x20 ? M17G_VEL : 0));
	int32_t la = s24(m + 3), lo = s24(m + 6);
	// degrees x 1e5: v / 8388607 of 90 (180); rounded
	g->lat_e5 = (int32_t)(((int64_t)la * 9000000 + (la < 0 ? -4194303 : 4194303)) / 8388607);
	g->lon_e5 = (int32_t)(((int64_t)lo * 18000000 + (lo < 0 ? -4194303 : 4194303)) / 8388607);
	int32_t ar = (int32_t)(m[9] << 8 | m[10]) - 1000;	// 0.5 m steps from -500 m: round the half, not truncate
	g->alt_m = (int16_t)(ar >= 0 ? (ar + 1) / 2 : (ar - 1) / 2);
	g->course = (int16_t)((m[1] & 1) << 8 | m[2]);
	int32_t sr = (int32_t)(m[11] << 4 | m[12] >> 4);	// 0.5 km/h steps, never negative: round the half up
	g->speed_kmh = (int16_t)((sr + 1) / 2);
	if (!(g->flags & M17G_ALT)) g->alt_m = -32768;
	if (!(g->flags & M17G_VEL) || g->course > 359) g->course = g->speed_kmh = -1;
	if (!(g->flags & M17G_POS) || la == -0x800000 || lo == -0x800000) return 0;
	return g->lat_e5 >= -9000000 && g->lat_e5 <= 9000000 && g->lon_e5 >= -18000000 && g->lon_e5 <= 18000000;
}
void m17_gnss_encode(uint8_t m[14], const m17_gnss_t *g)
{
	for (int i = 0; i < 14; i++) m[i] = 0;
	m[0] = (uint8_t)(0xF0 | (g->type & 15));
	int alt = g->alt_m != -32768, vel = g->course >= 0 && g->speed_kmh >= 0;
	m[1] = (uint8_t)(0x80 | (alt ? 0x40 : 0) | (vel ? 0x20 : 0) | (vel ? (g->course >> 8) & 1 : 0));
	m[2] = (uint8_t)(vel ? g->course : 0);
	p24(m + 3, (int32_t)(((int64_t)g->lat_e5 * 8388607 + (g->lat_e5 < 0 ? -4500000 : 4500000)) / 9000000));
	p24(m + 6, (int32_t)(((int64_t)g->lon_e5 * 8388607 + (g->lon_e5 < 0 ? -9000000 : 9000000)) / 18000000));
	if (alt) { int a = (g->alt_m + 500) * 2; if (a < 0) a = 0; if (a > 65535) a = 65535; m[9] = (uint8_t)(a >> 8); m[10] = (uint8_t)a; }
	if (vel) { int s = g->speed_kmh * 2; if (s > 4095) s = 4095; m[11] = (uint8_t)(s >> 4); m[12] = (uint8_t)((s & 15) << 4); }
}

int m17_text_add(m17_text_t *t, const uint8_t m[14])
{
	uint8_t want = m[0] >> 4, bit = m[0] & 15;
	if ((want != 1 && want != 3 && want != 7 && want != 15) || !bit || (bit & (bit - 1)) || !(bit & want)) return 0;
	if (want != t->want) { t->want = want; t->have = 0; t->done = 0; }
	int idx = bit == 1 ? 0 : bit == 2 ? 1 : bit == 4 ? 2 : 3;
	char nb[13]; for (int i = 0; i < 13; i++) { uint8_t c = m[1 + i]; nb[i] = (char)(c == 0 ? ' ' : c < 32 || c > 126 ? '?' : c); }
	if (idx == 0 && t->done) {	// a new first block restarts the text (same count, another message)
		int n = 13; while (n > 0 && nb[n - 1] == ' ') n--;	// (trimmed, like the whole text)
		int same = 1; for (int i = 0; i < n; i++) if (t->text[i] != nb[i]) { same = 0; break; }
		if (n > 0 && !same) { t->have = 0; t->done = 0; }
	}
	for (int i = 0; i < 13; i++) t->text[13 * idx + i] = nb[i];
	t->have |= bit;
	int n = want == 1 ? 13 : want == 3 ? 26 : want == 7 ? 39 : 52;
	if (t->done || t->have == want) {		// (blocks are padded: the end trimmed again after each one)
		t->text[n] = 0;
		while (n > 0 && t->text[n - 1] == ' ') t->text[--n] = 0;
	}
	if (t->have != want) return 0;
	t->have = 0; t->done = n > 0;
	return t->done;
}
