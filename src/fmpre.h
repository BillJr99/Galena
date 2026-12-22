// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: FM radio presets. FMP_N slots in FMP_BYTES bytes: 9 bits each, the frequency in
// 100 kHz less 649 (650..1080 is 1..431), 0 empty. Kept packed: slot n is empty from the first empty one on, so a list
// is just 0..count-1.
#pragma once
#include <stdint.h>
// 1.5.1: 8 slots in saved.x[169..177] (ui.c FMP_AT). 1.5 kept 10 in x[166..177], where its last three Settings rows
// (Roger level, DMR replies, Text format) are kept too: every power-on wrote those rows over the first presets
#define FMP_N 8
#define FMP_BYTES 9
#define FMP_AT 169		// saved.x[FMP_AT..]
static inline int fmp_field(const uint8_t *x, int i)
{
	int v = 0;
	for (int k = 0; k < 9; k++) { int b = 9 * i + k; v |= (x[b >> 3] >> (b & 7) & 1) << k; }
	return v;
}
static inline void fmp_put(uint8_t *x, int i, int v)
{
	for (int k = 0; k < 9; k++) { int b = 9 * i + k; uint8_t m = (uint8_t)(1u << (b & 7)); if (v >> k & 1) x[b >> 3] |= m; else x[b >> 3] &= (uint8_t)~m; }
}
static inline int fmp_get(const uint8_t *x, int i) { int v = fmp_field(x, i); return v >= 1 && v <= 431 ? v + 649 : 0; }	// 100 kHz units
static inline int fmp_count(const uint8_t *x) { int n = 0; while (n < FMP_N && fmp_get(x, n)) n++; return n; }
// add a frequency (kHz): its place (1 on), -1 already there (as -place), 0 full or out of range
static inline int fmp_add(uint8_t *x, uint32_t khz)
{
	int v = (int)(khz / 100), n = fmp_count(x);
	if (v < 650 || v > 1080) return 0;
	for (int i = 0; i < n; i++) if (fmp_get(x, i) == v) return -(i + 1);
	if (n == FMP_N) return 0;
	fmp_put(x, n, v - 649);
	return n + 1;
}
static inline void fmp_del(uint8_t *x, int i)
{
	int n = fmp_count(x);
	for (; i < n - 1; i++) fmp_put(x, i, fmp_field(x, i + 1));
	if (n) fmp_put(x, n - 1, 0);
}
