// SPDX-License-Identifier: GPL-3.0-or-later
#include "fmath.h"

double m_fabs(double x) { return x < 0 ? -x : x; }
double m_fmod(double x, double y) { double q = x / y; long long n = (long long)q; double r = x - (double)n * y; if (r < 0) r += y; return r; }

static double sin_k(double x) { double x2 = x * x; return x * (1 - x2 / 6 * (1 - x2 / 20 * (1 - x2 / 42 * (1 - x2 / 72 * (1 - x2 / 110 * (1 - x2 / 156)))))); }
static double cos_k(double x) { double x2 = x * x; return 1 - x2 / 2 * (1 - x2 / 12 * (1 - x2 / 30 * (1 - x2 / 56 * (1 - x2 / 90 * (1 - x2 / 132))))); }
double m_sin(double x)
{
	double t = m_fmod(x, 2 * M_PI_D);		// 0 .. 2 pi
	int q = (int)(t / (M_PI_D / 2) + 0.5);	// nearest quarter turn
	double r = t - q * (M_PI_D / 2);	// -pi/4 .. pi/4
	switch (q & 3) { case 0: return sin_k(r); case 1: return cos_k(r); case 2: return -sin_k(r); default: return -cos_k(r); }
}
double m_cos(double x) { return m_sin(x + M_PI_D / 2); }

double m_sqrt(double x)
{
	if (x <= 0) return 0;
	double g = x > 1 ? x / 2 : 1;
	for (int i = 0; i < 60; i++) { double n = 0.5 * (g + x / g); if (n == g) break; g = n; }
	return g;
}
double m_cbrt(double x)
{
	if (x == 0) return 0;
	double s = x < 0 ? -1 : 1, a = x * s, g = a > 1 ? a / 3 : 1;
	for (int i = 0; i < 80; i++) { double n = (2 * g + a / (g * g)) / 3; if (m_fabs(n - g) < 1e-15 * n) { g = n; break; } g = n; }
	return s * g;
}
static double atan_k(double x)	// |x| <= tan(pi/12): series
{
	double x2 = x * x, s = 0, p = x;
	for (int k = 0; k < 14; k++) { s += p / (2 * k + 1) * ((k & 1) ? -1 : 1); p *= x2; }
	return s;
}
static double m_atan(double x)
{
	int neg = x < 0; if (neg) x = -x;
	int inv = x > 1; if (inv) x = 1 / x;
	double off = 0;
	if (x > 0.2679491924311228) { off = M_PI_D / 6; x = (x - 0.5773502691896257) / (1 + 0.5773502691896257 * x); }	// tan(30 deg)
	double r = off + atan_k(x);
	if (inv) r = M_PI_D / 2 - r;
	return neg ? -r : r;
}
double m_atan2(double y, double x)
{
	if (x > 0) return m_atan(y / x);
	if (x < 0) return y >= 0 ? m_atan(y / x) + M_PI_D : m_atan(y / x) - M_PI_D;
	return y > 0 ? M_PI_D / 2 : y < 0 ? -M_PI_D / 2 : 0;
}
double m_asin(double x) { return m_atan2(x, m_sqrt(1 - x * x)); }
