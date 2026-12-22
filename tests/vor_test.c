// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: the VOR list: records read back as OurAirports gives them, and the nearest search against a plain
// great-circle sort of all of them.
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include "../src/vor_rec.h"
static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static void has(const char *id, uint32_t khz, double lat, double lon, int ft)
{
	for (int i = 0; i < VOR_N; i++) {
		vor_t v; vor_get(i, &v);
		if (strcmp(v.id, id) || v.hz != khz * 1000) continue;
		CHECK(fabs(v.la / 1e5 - lat) < 3e-5 && fabs(v.lo / 1e5 - lon) < 3e-5, "%s %u: %.5f %.5f, want %.5f %.5f", id, khz, v.la / 1e5, v.lo / 1e5, lat, lon);
		CHECK(abs(v.elev_m - (int)(ft * 0.3048)) <= 12, "%s elevation %d m, want %d ft", id, v.elev_m, ft);
		return;
	}
	CHECK(0, "%s %u not in the list", id, khz);
}
static double gc(double la1, double lo1, double la2, double lo2)
{
	double r = M_PI / 180, a = sin((la2 - la1) * r / 2), b = sin((lo2 - lo1) * r / 2);
	return 2 * asin(sqrt(a * a + cos(la1 * r) * cos(la2 * r) * b * b));
}
static uint32_t gcm(int32_t a, int32_t b, int32_t c, int32_t d) { return (uint32_t)(6371008.8 * gc(a / 1e5, b / 1e5, c / 1e5, d / 1e5)); }
static void nearest(const char *name, double lat, double lon)
{
	int16_t got[8]; int n = vor_nearest((int32_t)(lat * 1e5), (int32_t)(lon * 1e5), (int32_t)(cos(lat * M_PI / 180) * 1024), got, 8);
	vor_sort_exact((int32_t)(lat * 1e5), (int32_t)(lon * 1e5), got, n, gcm); n = 5;
	int best[5] = { -1, -1, -1, -1, -1 }; double bd[5] = { 9, 9, 9, 9, 9 };
	for (int i = 0; i < VOR_N; i++) {
		vor_t v; vor_get(i, &v); double d = gc(lat, lon, v.la / 1e5, v.lo / 1e5);
		int j = 5; while (j > 0 && bd[j - 1] > d) j--;
		if (j < 5) { for (int k = 4; k > j; k--) { bd[k] = bd[k - 1]; best[k] = best[k - 1]; } bd[j] = d; best[j] = i; }
	}
	CHECK(n == 5 && got[0] == best[0] && got[1] == best[1], "%s: the nearest two are not the great circle's", name);
	int same = 0; for (int a = 0; a < 5; a++) for (int b = 0; b < 5; b++) same += got[a] == best[b];
	CHECK(same >= 4, "%s: %d of the nearest five in common", name, same);
}
int main(void)
{
	CHECK(VOR_N > 3600, "%d VOR", VOR_N);
	has("JFK", 115900, 40.63290, -73.77140, 11); has("AA", 114800, -37.00460, 174.81400, 13); has("NZ", 113900, -6.56833, 146.70900, 267);
	has("STV", 116000, -26.69673, 28.86744, 5412); has("SVL", 117900, 61.95270, 28.91410, 343); has("BZA", 116800, 32.76810, -114.60300, 130);
	int bad = 0; for (int i = 0; i < VOR_N; i++) { vor_t v; vor_get(i, &v); if (v.hz < 108000000 || v.hz > 117950000 || !v.id[1] || abs(v.la) > 9000000 || abs(v.lo) > 18000000) bad++; }
	CHECK(!bad, "%d records out of range", bad);
	nearest("New York", 40.7128, -74.006); nearest("Rota", 36.62, -6.36); nearest("Madrid", 40.42, -3.70);
	nearest("Auckland", -36.85, 174.76); nearest("Fiji, over the date line", -17.75, 179.9); nearest("Reykjavik", 64.15, -21.94);
	printf("vor_test: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
