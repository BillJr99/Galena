// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: the VOR list (vor_db.h, made by tools/gen_vor.py): a record read, and the nearest to a place.
// Header-only, for vor.inc and tests/vor_test.c.
#pragma once
#include <stdint.h>
#include "vor_db.h"
typedef struct { char id[4]; uint32_t hz; int32_t la, lo; int16_t elev_m; } vor_t;	// la, lo in 1e-5 degrees
static void vor_get(int i, vor_t *v)
{
	const uint8_t *r = vor_db + i * 11;
	uint32_t w = r[0] | (uint32_t)r[1] << 8 | (uint32_t)r[2] << 16 | (uint32_t)r[3] << 24;
	int n = 0;
	for (int k = 0; k < 3; k++) { int c = (int)(w >> (12 - 6 * k)) & 63; if (c) v->id[n++] = (char)(c <= 26 ? 'A' + c - 1 : '0' + c - 27); }
	v->id[n] = 0;
	v->hz = 108000000u + ((w >> 18) & 255) * 50000u;
	v->elev_m = (int16_t)(r[4] * 64 * 3048 / 10000);
	int32_t la = (int32_t)(((uint32_t)r[5] | (uint32_t)r[6] << 8 | (uint32_t)r[7] << 16) << 8) >> 8;
	int32_t lo = (int32_t)(((uint32_t)r[8] | (uint32_t)r[9] << 8 | (uint32_t)r[10] << 16) << 8) >> 8;
	v->la = (int32_t)((int64_t)la * 9000000 / (1 << 23)); v->lo = (int32_t)((int64_t)lo * 18000000 / (1 << 23));
}
// The n nearest to (la, lo), nearest first, into out[]: a flat-earth pass over all of them in integers (the cosine of
// the latitude given x 1024, so no floating point here). Returns how many.
static int vor_nearest(int32_t la, int32_t lo, int32_t cos1024, int16_t *out, int n)
{
	int64_t key[32];
	int got = 0;
	if (n > 32) n = 32;
	for (int i = 0; i < VOR_N; i++) {
		vor_t v; vor_get(i, &v);
		int64_t dy = v.la - la, dx = v.lo - lo;
		if (dx > 18000000) dx -= 36000000; else if (dx < -18000000) dx += 36000000;
		dx = dx * cos1024 / 1024;
		int64_t d = dx * dx + dy * dy;
		if (got == n && d >= key[n - 1]) continue;
		int j = got < n ? got++ : n - 1;
		while (j > 0 && key[j - 1] > d) { key[j] = key[j - 1]; out[j] = out[j - 1]; j--; }
		key[j] = d; out[j] = (int16_t)i;
	}
	return got;
}
// The flat earth puts two VOR a few hundred km away in the wrong order now and then: the list sorted again by the true
// distance (a great-circle function given, in metres), which only the few found need
static void vor_sort_exact(int32_t la, int32_t lo, int16_t *v, int n, uint32_t (*metres)(int32_t, int32_t, int32_t, int32_t))
{
	uint32_t d[32];
	for (int i = 0; i < n; i++) { vor_t r; vor_get(v[i], &r); d[i] = metres(la, lo, r.la, r.lo); }
	for (int i = 1; i < n; i++) { uint32_t k = d[i]; int16_t x = v[i]; int j = i; while (j > 0 && d[j - 1] > k) { d[j] = d[j - 1]; v[j] = v[j - 1]; j--; } d[j] = k; v[j] = x; }
}
