// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32, APRS+: the formulas of the APRS LoRa+ project (geo.h). Geo.kt and Wmm.kt of the app's core, in C; the
// WMM is the same degree-12 synthesis as lib/plotter_core/src/wmm.cpp, here one order at a time so that it needs no
// tables in RAM (the radio has little). The same reference values as there in tests/geo_test.c.
#include "geo.h"
#include "fmath.h"
#include "wmm_cof.h"

#define RAD (M_PI_D / 180.0)
#define R_KM 6371.0088

double geo_distance_km(double lat1, double lon1, double lat2, double lon2)
{
	double p1 = lat1 * RAD, p2 = lat2 * RAD, sp = m_sin((p2 - p1) / 2), sl = m_sin((lon2 - lon1) * RAD / 2);
	double a = sp * sp + m_cos(p1) * m_cos(p2) * sl * sl;
	double s = m_sqrt(a);
	return 2 * R_KM * m_asin(s > 1.0 ? 1.0 : s);
}
double geo_bearing(double lat1, double lon1, double lat2, double lon2)
{
	double p1 = lat1 * RAD, p2 = lat2 * RAD, dl = (lon2 - lon1) * RAD;
	double y = m_sin(dl) * m_cos(p2), x = m_cos(p1) * m_sin(p2) - m_sin(p1) * m_cos(p2) * m_cos(dl);
	double b = m_atan2(y, x) / RAD;
	return b < 0 ? b + 360.0 : b >= 360.0 ? b - 360.0 : b;
}
uint32_t geo_metres_e5(int32_t la1, int32_t lo1, int32_t la2, int32_t lo2)
{
	return (uint32_t)(geo_distance_km(la1 / 1e5, lo1 / 1e5, la2 / 1e5, lo2 / 1e5) * 1000.0 + 0.5);
}
int32_t geo_lon_diff_e5(int32_t lon_e5, int32_t ref_e5)	// the difference in 1e-5 degrees, wrapped to -180..180 (the date line)
{
	// 32-bit only: no 64-bit division (no __moddi3 on the radio). Each side is
	// wrapped first so the subtraction cannot overflow, whatever a malformed
	// report holds; the difference of two wrapped sides needs one last pass.
	int32_t a = lon_e5, b = ref_e5;
	while (a > 18000000) a -= 36000000;
	while (a <= -18000000) a += 36000000;
	while (b > 18000000) b -= 36000000;
	while (b <= -18000000) b += 36000000;
	int32_t d = a - b;
	if (d > 18000000) d -= 36000000;
	else if (d < -18000000) d += 36000000;
	return d;
}
int geo_bearing_e5(int32_t la1, int32_t lo1, int32_t la2, int32_t lo2)
{
	return (int)(geo_bearing(la1 / 1e5, lo1 / 1e5, la2 / 1e5, lo2 / 1e5) + 0.5) % 360;
}
void geo_locator(int32_t lat_e5, int32_t lon_e5, int chars, char *t)
{
	uint32_t lo = (uint32_t)(lon_e5 + 18000000), la = (uint32_t)(lat_e5 + 9000000);	// 1e-5 degrees from 180 W, 90 S
	if (lo >= 36000000) lo = 35999999;
	if (la >= 18000000) la = 17999999;
	t[0] = (char)('A' + lo / 2000000); t[1] = (char)('A' + la / 1000000);
	t[2] = (char)('0' + lo % 2000000 / 200000); t[3] = (char)('0' + la % 1000000 / 100000);
	if (chars >= 6) { t[4] = (char)('a' + lo % 200000 * 24 / 200000); t[5] = (char)('a' + la % 100000 * 24 / 100000); }
	if (chars >= 8) { t[6] = (char)('0' + lo % 200000 * 24 % 200000 * 10 / 200000); t[7] = (char)('0' + la % 100000 * 24 % 100000 * 10 / 100000); }
	t[chars >= 8 ? 8 : chars >= 6 ? 6 : 4] = 0;
}

// ---- World Magnetic Model ----
#define WN 12
#define W_A 6378.137
#define W_F (1 / 298.257223563)
#define W_REF 6371.2
const char wmm_name[] = WMM_NAME;
int wmm_expired(double year) { return year >= WMM_EPOCH + 5; }
double wmm_year(int year, int month, int day)
{
	static const uint16_t before[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
	int leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
	int doy = before[(month < 1 ? 1 : month > 12 ? 12 : month) - 1] + (day < 1 ? 0 : day - 1) + (leap && month > 2);
	return year + doy / (leap ? 366.0 : 365.0);
}
double wmm_declination(double lat, double lon, double alt_km, double year)
{
	if (lat < -90.0 || lat > 90.0) return 0.0;
	double e2 = W_F * (2 - W_F);
	double sl = m_sin(lat * RAD), cl = m_cos(lat * RAD);
	double rc = W_A / m_sqrt(1 - e2 * sl * sl);
	double p = (rc + alt_km) * cl, z = (rc * (1 - e2) + alt_km) * sl;
	double r = m_sqrt(p * p + z * z);
	double phic = m_asin(z / r);
	double x = m_sin(phic), cc = m_cos(phic);
	double dt = year - WMM_EPOCH;
	double s = cc > 1e-12 ? cc : 1e-12;
	double arn[WN + 1], ar = W_REF / r;
	arn[0] = ar * ar;
	for (int n = 1; n <= WN; n++) arn[n] = arn[n - 1] * ar;
	double lr = lon * RAD, c1 = m_cos(lr), s1 = m_sin(lr);
	double cm = 1.0, sm = 0.0;		// cos(m lon), sin(m lon)
	double pmm = 1.0;			// P(m, m)
	double xx = 0, yy = 0, zz = 0;
	for (int m = 0; m <= WN; m++) {
		if (m == 1) pmm = cc; else if (m >= 2) pmm = cc * m_sqrt((2.0 * m - 1) / (2.0 * m)) * pmm;
		double p2 = 0.0, p1 = 0.0, pn = pmm;	// P(n-2, m), P(n-1, m), P(n, m)
		for (int n = m; n <= WN; n++) {
			if (n > m) {
				double b = n - 2 >= m ? m_sqrt((double)((n - 1) * (n - 1) - m * m)) * p2 : 0.0;
				pn = ((2.0 * n - 1) * x * p1 - b) / m_sqrt((double)(n * n - m * m));
			}
			if (n >= 1) {
				double dp = (n * x * pn - (n - 1 >= m ? m_sqrt((double)(n * n - m * m)) * p1 : 0.0)) / s;
				const float *c = wmm_cof[n * (n + 1) / 2 - 1 + m];
				double g = c[0] + dt * c[2], h = c[1] + dt * c[3];
				double t1 = g * cm + h * sm;
				xx += arn[n] * t1 * dp; yy += arn[n] * m * (g * sm - h * cm) * pn; zz -= (n + 1) * arn[n] * t1 * pn;
			}
			p2 = p1; p1 = pn;
		}
		double c2 = cm * c1 - sm * s1; sm = sm * c1 + cm * s1; cm = c2;
	}
	yy /= s;
	double psi = phic - lat * RAD;
	double xg = xx * m_cos(psi) - zz * m_sin(psi);
	return m_atan2(yy, xg) / RAD;
}

// The sun's altitude, degrees (refraction not added): the low-precision solar coordinates of the Astronomical Almanac
// (0.01 degree from 1950 to 2050), for the automatic theme: light while the sun is up
double geo_sun_alt(double jd, double lat, double lon)
{
	double n = jd - 2451545.0;
	double L = m_fmod(280.460 + 0.9856474 * n, 360.0), g = m_fmod(357.528 + 0.9856003 * n, 360.0) * RAD;
	double lam = (L + 1.915 * m_sin(g) + 0.020 * m_sin(2 * g)) * RAD, eps = (23.439 - 0.0000004 * n) * RAD;
	double ra = m_atan2(m_cos(eps) * m_sin(lam), m_cos(lam)), dec = m_asin(m_sin(eps) * m_sin(lam));
	double gmst = m_fmod(280.46061837 + 360.98564736629 * n, 360.0) * RAD;
	double ha = gmst + lon * RAD - ra;
	return m_asin(m_sin(lat * RAD) * m_sin(dec) + m_cos(lat * RAD) * m_cos(dec) * m_cos(ha)) / RAD;
}
