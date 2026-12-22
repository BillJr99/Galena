// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: the satellite passes and the Doppler figures. Reference values: the sgp4 package of Python (Vallado's
// code, WGS-72) with its own look angles (WGS-84 observer at Rota), for the built-in elements of the ISS and SO-50.
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include "../src/sats.h"
double m_sin(double x) { return sin(x); } double m_cos(double x) { return cos(x); } double m_sqrt(double x) { return sqrt(x); }
double m_atan2(double y, double x) { return atan2(y, x); } double m_asin(double x) { return asin(x); }
double m_fmod(double x, double y) { return fmod(x, y); } double m_cbrt(double x) { return cbrt(x); } double m_fabs(double x) { return fabs(x); }
double m_acos(double x) { return acos(x); } double m_tan(double x) { return tan(x); } double m_floor(double x) { return floor(x); }
int flash_read(uint32_t a, void *b, uint32_t n) { (void)a; (void)b; (void)n; return 0; }	// no list from the website

static int checks, fails;
#define NEAR(v, want, tol, what) do { checks++; double _v = (v); if (fabs(_v - (want)) > (tol)) { fails++; printf("FAIL %s: %.5f, want %.5f\n", what, _v, (double)(want)); } } while (0)
#define CHECK(c, what) do { checks++; if (!(c)) { fails++; printf("FAIL %s\n", what); } } while (0)
#define LAT 36.62
#define LON (-6.36)

static void ref(int i, double jd, double az, double el, double rng, double rate, const char *what)
{
	look_t L; char w[64];
	look(&sats[i], jd, LAT, LON, 0.05, &L);
	double da = fabs(L.az - az); if (da > 180) da = 360 - da;
	snprintf(w, sizeof w, "%s az", what); NEAR(da, 0, 0.15, w);
	snprintf(w, sizeof w, "%s el", what); NEAR(L.el, el, 0.15, w);
	snprintf(w, sizeof w, "%s range", what); NEAR(L.range_km, rng, 5.0, w);
	snprintf(w, sizeof w, "%s range rate", what); NEAR(L.rate_kms, rate, 0.01, w);
}
static int find(int i, double from, pass_t *p)	// the looks it took
{
	psearch_t q; int n = 0;
	pass_begin(&q, &sats[i], p, from);
	while (!pass_step(&q, LAT, LON)) if (++n > 5000) break;
	return n;
}
int main(void)
{
	sats_init();
	CHECK(nsats == 8 && !sats_from_web() && !strcmp(satdefs[0].name, "ISS") && !strcmp(satdefs[2].name, "SO-50"), "the built-in list");
	// look angles against the reference propagator, below the horizon and in a pass
	ref(0, 2461385.5, 111.518, -35.389, 8067.80, -0.5123, "ISS 1");
	ref(0, 2461386.27, 88.131, -66.695, 12170.17, 0.5500, "ISS 2");
	ref(0, 2461385.767593, 132.270, 32.606, 724.64, 0.0650, "ISS at a peak");
	ref(0, 2461386.104, 299.415, 10.855, 1430.00, -6.5622, "ISS in a pass");
	ref(2, 2461386.27, 30.509, -12.154, 4608.98, 5.5938, "SO-50 1");
	ref(2, 2461386.192708, 296.934, 68.325, 714.38, -0.1792, "SO-50 at a peak");
	ref(2, 2461386.19, 219.465, 14.578, 1783.20, -6.2985, "SO-50 in a pass");
	// the passes of 11 December 2026 from Rota: rise, peak, set (the reference steps 10 s)
	static const double iss[3][4] = { { 2461385.764005, 2461385.767593, 2461385.771296, 32.61 }, { 2461385.831250, 2461385.834838, 2461385.838426, 24.35 },
		{ 2461385.899884, 2461385.902662, 2461385.905556, 7.53 } };
	double from = 2461385.5; pass_t p; look_t L;
	for (int k = 0; k < 3; k++) {
		int n = find(0, from, &p);
		CHECK(p.state == 2 && n < 800, "ISS pass found");
		NEAR((p.rise_jd - iss[k][0]) * 86400, 0, 12, "ISS rise (s)"); NEAR((p.set_jd - iss[k][2]) * 86400, 0, 12, "ISS set (s)");
		NEAR((p.max_jd - iss[k][1]) * 86400, 0, 25, "ISS peak (s)"); NEAR(p.max_el, iss[k][3], 0.4, "ISS highest");
		look(&sats[0], p.rise_jd, LAT, LON, 0.05, &L); NEAR(L.el, 0, 0.15, "at the horizon at the rise"); NEAR(L.az, p.rise_az, 1.0, "rise azimuth");
		look(&sats[0], p.set_jd, LAT, LON, 0.05, &L); NEAR(L.el, 0, 0.15, "at the horizon at the set"); NEAR(L.az, p.set_az, 1.0, "set azimuth");
		look(&sats[0], p.max_jd, LAT, LON, 0.05, &L); NEAR(L.az, p.max_az, 1.0, "peak azimuth");
		from = p.set_jd + 1.0 / 1440;
	}
	find(2, 2461386.15, &p);
	NEAR((p.rise_jd - 2461386.187963) * 86400, 0, 12, "SO-50 rise (s)"); NEAR((p.set_jd - 2461386.197685) * 86400, 0, 12, "SO-50 set (s)"); NEAR(p.max_el, 68.33, 0.5, "SO-50 overhead pass");
	// asked in the middle of a pass: the rise is now, the set the real one
	find(0, 2461385.767, &p);
	CHECK(p.state == 2 && p.rise_jd == 2461385.767, "in a pass: it began"); NEAR((p.set_jd - 2461385.771296) * 86400, 0, 12, "in a pass: the set (s)");
	// the background search fills every satellite, a look at a time
	int n = 0, all = 0;
	while (!all && n < 20000) { sats_step(2461385.5, LAT, LON, 1); n++; all = 1; for (int i = 0; i < nsats; i++) if (passes[i].state < 2) all = 0; }
	CHECK(all, "every satellite searched"); NEAR((passes[0].rise_jd - iss[0][0]) * 86400, 0, 12, "background search: ISS");
	// Doppler: receding at 7 km/s the downlink is heard low and the uplink has to go high
	NEAR((double)doppler(436795000u, 7.0, 0), 436795000.0 * (1 - 7.0 / 299792.458), 1, "downlink");
	NEAR((double)doppler(145850000u, 7.0, 1), 145850000.0 * (1 + 7.0 / 299792.458), 1, "uplink");
	CHECK(doppler(436795000u, -7.0, 0) > 436795000u + 10000 && doppler(145850000u, -7.0, 1) < 145850000u - 3300, "approaching");
	CHECK(sats_age_days(0, 2461386.0) == 6 && sats_age_days(0, 2461000.0) == 0, "age of the elements");
	printf("sats_test: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
