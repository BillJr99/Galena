// SPDX-License-Identifier: GPL-3.0-or-later
// Host test for the N2MP reader: a made-up town built from the published field facts, walked through
// src/aprs_map.c, plus the damaged-image refusals. No radio and no other project's code.
#include <stdio.h>
#include <string.h>
#include "../src/aprs_map.h"

static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

// One line in one cell: class, count, i16 x0, i16 y0, then i8 deltas (0x80 + i16 dx + i16 dy when
// the step does not fit a byte). The points are cell units, relative to the cell's south-west corner.
static int enc_line(uint8_t *o, int cls, const int16_t *pts, int n)
{
	int k = 0;
	o[k++] = (uint8_t)cls; o[k++] = (uint8_t)n;
	put16(o + k, (uint16_t)pts[0]); put16(o + k + 2, (uint16_t)pts[1]); k += 4;
	for (int i = 1; i < n; i++) {
		int dx = pts[2 * i] - pts[2 * i - 2], dy = pts[2 * i + 1] - pts[2 * i - 1];
		if (dx >= -127 && dx <= 127 && dy >= -127 && dy <= 127) {
			o[k++] = (uint8_t)(dx & 0xFF); o[k++] = (uint8_t)(dy & 0xFF);
		} else {
			o[k++] = 0x80; put16(o + k, (uint16_t)dx); put16(o + k + 2, (uint16_t)dy); k += 4;
		}
	}
	return k;
}

static uint32_t make_map(uint8_t *b)
{
	// Level 0: one 4000 m cell with a diagonal motorway (unit 4 m).
	const int16_t major[] = { 0, 0, 1000, 1000 };
	// Level 1: an 8x8 grid of 1000 m cells (unit 1 m), the street in cell x0 y2.
	const int16_t street[] = { 500, 500, 500, 900 };
	uint8_t d0[32], d1[32], idx0[8], idx1[8 * 8 * 4 + 4];
	int n0 = enc_line(d0, 0, major, 2), n1 = enc_line(d1, 5, street, 2);
	memset(idx0, 0, sizeof idx0); put32(idx0 + 4, n0);
	memset(idx1, 0, sizeof idx1);
	for (int c = 0; c <= 64; c++) put32(idx1 + c * 4, c < 17 ? 0 : (uint32_t)n1);
	uint32_t i1 = APRS_MAP_HEADER + sizeof idx0, d1at = i1 + sizeof idx1;
	uint32_t size = d1at + n1;
	put32(b, APRS_MAP_MAGIC); b[4] = APRS_MAP_VERSION; b[5] = 2; put16(b + 6, APRS_MAP_HEADER); put32(b + 8, size);
	memcpy(b + 16, "Made Up", 7);
	put32(b + 40, 429600000u); put32(b + 44, (uint32_t)-787000000);
	put32(b + 56, 8000); put32(b + 60, 8000);
	uint8_t *o = b + 64;
	put16(o, 4000); o[2] = 2; put16(o + 4, 1); put16(o + 6, 1); put32(o + 8, APRS_MAP_HEADER); put32(o + 12, APRS_MAP_HEADER + sizeof idx0);
	o += 16;
	put16(o, 1000); o[2] = 0; put16(o + 4, 8); put16(o + 6, 8); put32(o + 8, i1); put32(o + 12, d1at);
	memcpy(b + APRS_MAP_HEADER, idx0, sizeof idx0);
	memcpy(b + i1, idx1, sizeof idx1);
	memcpy(b + APRS_MAP_HEADER + sizeof idx0, d0, n0);
	memcpy(b + d1at, d1, n1);
	put32(b + 12, aprs_map_crc32(b + APRS_MAP_HEADER, size - APRS_MAP_HEADER));
	return size;
}

static int segs, bad;
static void seg(void *ctx, int cls, int x0, int y0, int x1, int y1)
{
	(void)ctx;
	segs++;
	if (cls == 0 && x0 == 0 && y0 == 0 && x1 == 4000 && y1 == 4000) return;
	if (cls == 5 && x0 == 500 && y0 == 2500 && x1 == 500 && y1 == 2900) return;
	bad++;
}

static uint32_t rng = 123456789u;
static uint32_t rnd(void) { rng = rng * 1664525u + 1013904223u; return rng; }

// A damaged file must never hang, read outside its area or call the callback unboundedly.
static int fuzz(uint8_t *base, uint32_t size, uint8_t *work)
{
	for (int it = 0; it < 4000; it++) {
		memcpy(work, base, size);
		uint32_t len = size;
		if (rnd() & 1) len = rnd() % (size + 1);			// a cut file: the size field will not match
		int nmut = 1 + rnd() % 8;
		for (int k = 0; k < nmut && len; k++) work[rnd() % len] = (uint8_t)rnd();
		aprs_map_t fm;
		if (!aprs_map_open(work, len, &fm)) continue;
		segs = 0; bad = 0;
		for (int k = 0; k < fm.nlev; k++) aprs_map_walk(&fm, k, seg, 0);
		if (segs > 1000000) { printf("FAIL fuzz: unbounded walk\n"); return 1; }
	}
	return 0;
}

int main(void)
{
	static uint8_t buf[APRS_MAP_HEADER + 8 + 8 * 8 * 4 + 4 + 64];
	uint32_t size = make_map(buf);
	aprs_map_t m;
	if (!aprs_map_open(buf, size, &m)) { printf("FAIL open\n"); return 1; }
	if (m.nlev != 2 || m.width != 8000 || m.height != 8000) { printf("FAIL header\n"); return 1; }
	aprs_map_walk(&m, 0, seg, 0);
	aprs_map_walk(&m, 1, seg, 0);
	if (segs != 2 || bad) { printf("FAIL walk: %d segments, %d unexpected\n", segs, bad); return 1; }
	buf[size - 1] ^= 1;
	if (aprs_map_open(buf, size, &m)) { printf("FAIL damaged image accepted\n"); return 1; }
	if (aprs_map_open(buf, 8, &m)) { printf("FAIL short image accepted\n"); return 1; }
	static uint8_t work[APRS_MAP_HEADER + 8 + 8 * 8 * 4 + 4 + 64];
	if (fuzz(buf, size, work)) return 1;
	printf("all passed\n");
	return 0;
}
