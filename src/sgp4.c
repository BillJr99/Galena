// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: SGP4 (near-Earth, WGS-72), after the published model in Spacetrack Report No. 3 (Hoots and Roehrich,
// 1980), with the look angles and range rate from an observer on the ground. Written for this firmware.
#include "sgp4.h"
#include "fmath.h"

#define XKE	0.0743669161
#define CK2	5.413080e-4
#define CK4	0.62098875e-6
#define XJ3	-0.253881e-5
#define QOMS2T	1.88027916e-9
#define S0	1.01222928
#define XKMPER	6378.135
#define TOTHRD	(2.0 / 3.0)
#define TWOPI	(2 * M_PI_D)
#define DEG	(M_PI_D / 180)

static double num(const char *s, int a, int b)	// columns a..b (1-based), a plain decimal number
{
	double v = 0, f = 0, sc = 1; int neg = 0, dot = 0, any = 0;
	for (int i = a - 1; i < b; i++) {
		char c = s[i];
		if (c == '-') neg = 1;
		else if (c == '.') dot = 1;
		else if (c >= '0' && c <= '9') { any = 1; if (dot) { sc /= 10; f += (c - '0') * sc; } else v = v * 10 + (c - '0'); }
	}
	(void)any;
	v += f;
	return neg ? -v : v;
}
static double expo(const char *s, int a)	// " 15037-3" style: 0.15037e-3
{
	double m = 0, sc = 1; int neg = s[a - 1] == '-';
	for (int i = a; i < a + 5; i++) { sc /= 10; m += (s[i] - '0') * sc; }
	int e = s[a + 6] - '0';
	if (s[a + 5] == '-') e = -e;
	while (e > 0) { m *= 10; e--; }
	while (e < 0) { m /= 10; e++; }
	return neg ? -m : m;
}

double jd_of(int y, int mo, int d, int h, int mi, double s)
{
	if (mo <= 2) { y--; mo += 12; }
	int a = y / 100, b = 2 - a + a / 4;
	return (double)(long)(365.25 * (y + 4716)) + (double)(long)(30.6001 * (mo + 1)) + d + b - 1524.5 + (h + (mi + s / 60.0) / 60.0) / 24.0;
}

int sgp4_init(sat_t *t, const char *l1, const char *l2)
{
	int yy = (int)num(l1, 19, 20);
	double day = num(l1, 21, 32);
	int year = yy < 57 ? 2000 + yy : 1900 + yy;
	t->epoch_jd = jd_of(year, 1, 1, 0, 0, 0) - 1 + day;
	t->bstar = expo(l1, 54);
	t->xincl = num(l2, 9, 16) * DEG;
	t->xnodeo = num(l2, 18, 25) * DEG;
	double e = 0, sc = 1;
	for (int i = 26; i < 33; i++) { sc /= 10; e += (l2[i] - '0') * sc; }
	t->eo = e;
	t->omegao = num(l2, 35, 42) * DEG;
	t->xmo = num(l2, 44, 51) * DEG;
	double n = num(l2, 53, 63);
	t->xno = n * TWOPI / 1440.0;
	if (n < 6.4) return 0;		// deep space (12 h orbits and up): not handled

	double cosio = m_cos(t->xincl), theta2 = cosio * cosio, x3thm1 = 3 * theta2 - 1, eosq = e * e;
	double betao2 = 1 - eosq, betao = m_sqrt(betao2);
	double a1 = m_cbrt(XKE / t->xno); a1 *= a1;
	double del1 = 1.5 * CK2 * x3thm1 / (a1 * a1 * betao * betao2);
	double ao = a1 * (1 - del1 * (0.5 * TOTHRD + del1 * (1 + 134.0 / 81.0 * del1)));
	double delo = 1.5 * CK2 * x3thm1 / (ao * ao * betao * betao2);
	t->xnodp = t->xno / (1 + delo);
	t->aodp = ao / (1 - delo);
	t->isimp = (t->aodp * (1 - e) - 1) * XKMPER < 220;
	double s4 = S0, qoms24 = QOMS2T, perige = (t->aodp * (1 - e) - 1) * XKMPER;
	if (perige < 156) {
		s4 = perige < 98 ? 20 : perige - 78;
		double q = (120 - s4) / XKMPER; qoms24 = q * q * q * q;
		s4 = s4 / XKMPER + 1;
	}
	double pinvsq = 1 / (t->aodp * t->aodp * betao2 * betao2);
	double tsi = 1 / (t->aodp - s4);
	t->eta = t->aodp * e * tsi;
	double etasq = t->eta * t->eta, eeta = e * t->eta, psisq = m_fabs(1 - etasq);
	double tsi2 = tsi * tsi, coef = qoms24 * tsi2 * tsi2;
	double ps35 = psisq * psisq * psisq * m_sqrt(psisq);
	double coef1 = coef / ps35;
	double c2 = coef1 * t->xnodp * (t->aodp * (1 + 1.5 * etasq + eeta * (4 + etasq)) +
		0.75 * CK2 * tsi / psisq * x3thm1 * (8 + 3 * etasq * (8 + etasq)));
	t->c1 = t->bstar * c2;
	t->sinio = m_sin(t->xincl);
	double a3ovk2 = -XJ3 / CK2;
	double c3 = e > 1e-4 ? coef * tsi * a3ovk2 * t->xnodp * t->sinio / e : 0;
	t->x1mth2 = 1 - theta2;
	t->c4 = 2 * t->xnodp * coef1 * t->aodp * betao2 * (t->eta * (2 + 0.5 * etasq) + e * (0.5 + 2 * etasq) -
		2 * CK2 * tsi / (t->aodp * psisq) * (-3 * x3thm1 * (1 - 2 * eeta + etasq * (1.5 - 0.5 * eeta)) +
		0.75 * t->x1mth2 * (2 * etasq - eeta * (1 + etasq)) * m_cos(2 * t->omegao)));
	t->c5 = 2 * coef1 * t->aodp * betao2 * (1 + 2.75 * (etasq + eeta) + eeta * etasq);
	double theta4 = theta2 * theta2;
	double temp1 = 3 * CK2 * pinvsq * t->xnodp, temp2 = temp1 * CK2 * pinvsq, temp3 = 1.25 * CK4 * pinvsq * pinvsq * t->xnodp;
	t->xmdot = t->xnodp + 0.5 * temp1 * betao * x3thm1 + 0.0625 * temp2 * betao * (13 - 78 * theta2 + 137 * theta4);
	double x1m5th = 1 - 5 * theta2;
	t->omgdot = -0.5 * temp1 * x1m5th + 0.0625 * temp2 * (7 - 114 * theta2 + 395 * theta4) + temp3 * (3 - 36 * theta2 + 49 * theta4);
	double xhdot1 = -temp1 * cosio;
	t->xnodot = xhdot1 + (0.5 * temp2 * (4 - 19 * theta2) + 2 * temp3 * (3 - 7 * theta2)) * cosio;
	t->omgcof = t->bstar * c3 * m_cos(t->omegao);
	t->xmcof = e > 1e-4 ? -TOTHRD * coef * t->bstar / eeta : 0;
	t->xnodcf = 3.5 * betao2 * xhdot1 * t->c1;
	t->t2cof = 1.5 * t->c1;
	t->xlcof = 0.125 * a3ovk2 * t->sinio * (3 + 5 * cosio) / (1 + cosio);
	t->aycof = 0.25 * a3ovk2 * t->sinio;
	double dm = 1 + t->eta * m_cos(t->xmo);
	t->delmo = dm * dm * dm;
	t->sinmo = m_sin(t->xmo);
	t->x7thm1 = 7 * theta2 - 1;
	t->cosio = cosio; t->x3thm1 = x3thm1;
	if (!t->isimp) {
		double c1sq = t->c1 * t->c1;
		t->d2 = 4 * t->aodp * tsi * c1sq;
		double temp = t->d2 * tsi * t->c1 / 3;
		t->d3 = (17 * t->aodp + s4) * temp;
		t->d4 = 0.5 * temp * t->aodp * tsi * (221 * t->aodp + 31 * s4) * t->c1;
		t->t3cof = t->d2 + 2 * c1sq;
		t->t4cof = 0.25 * (3 * t->d3 + t->c1 * (12 * t->d2 + 10 * c1sq));
		t->t5cof = 0.2 * (3 * t->d4 + 12 * t->c1 * t->d3 + 6 * t->d2 * t->d2 + 15 * c1sq * (2 * t->d2 + c1sq));
	}
	return 1;
}

void sgp4(const sat_t *t, double tsince, double pos[3], double vel[3])
{
	double xmdf = t->xmo + t->xmdot * tsince, omgadf = t->omegao + t->omgdot * tsince, xnoddf = t->xnodeo + t->xnodot * tsince;
	double omega = omgadf, xmp = xmdf, tsq = tsince * tsince;
	double xnode = xnoddf + t->xnodcf * tsq, tempa = 1 - t->c1 * tsince, tempe = t->bstar * t->c4 * tsince, templ = t->t2cof * tsq;
	if (!t->isimp) {
		double delomg = t->omgcof * tsince, dm = 1 + t->eta * m_cos(xmdf);
		double delm = t->xmcof * (dm * dm * dm - t->delmo), temp = delomg + delm;
		xmp = xmdf + temp; omega = omgadf - temp;
		double tcube = tsq * tsince, tfour = tsince * tcube;
		tempa = tempa - t->d2 * tsq - t->d3 * tcube - t->d4 * tfour;
		tempe = tempe + t->bstar * t->c5 * (m_sin(xmp) - t->sinmo);
		templ = templ + t->t3cof * tcube + tfour * (t->t4cof + tsince * t->t5cof);
	}
	double a = t->aodp * tempa * tempa, e = t->eo - tempe;
	if (e < 1e-6) e = 1e-6;
	double xl = xmp + omega + xnode + t->xnodp * templ;
	double beta = m_sqrt(1 - e * e), xn = XKE / (a * m_sqrt(a));
	double axn = e * m_cos(omega), temp = 1 / (a * beta * beta);
	double xll = temp * t->xlcof * axn, aynl = temp * t->aycof, xlt = xl + xll, ayn = e * m_sin(omega) + aynl;
	double capu = m_fmod(xlt - xnode, TWOPI), epw = capu, t2 = capu;
	double sinepw = 0, cosepw = 1, t3 = 0, t4 = 0, t5 = 0, t6 = 0;
	for (int i = 0; i < 10; i++) {		// Kepler's equation
		sinepw = m_sin(t2); cosepw = m_cos(t2);
		t3 = axn * sinepw; t4 = ayn * cosepw; t5 = axn * cosepw; t6 = ayn * sinepw;
		epw = (capu - t4 + t3 - t2) / (1 - t5 - t6) + t2;
		if (m_fabs(epw - t2) <= 1e-9) break;
		t2 = epw;
	}
	double ecose = t5 + t6, esine = t3 - t4, elsq = axn * axn + ayn * ayn;
	temp = 1 - elsq;
	double pl = a * temp, r = a * (1 - ecose), temp1 = 1 / r;
	double rdot = XKE * m_sqrt(a) * esine * temp1, rfdot = XKE * m_sqrt(pl) * temp1;
	double temp2 = a * temp1, betal = m_sqrt(temp), temp3 = 1 / (1 + betal);
	double cosu = temp2 * (cosepw - axn + ayn * esine * temp3), sinu = temp2 * (sinepw - ayn - axn * esine * temp3);
	double u = m_atan2(sinu, cosu), sin2u = 2 * sinu * cosu, cos2u = 2 * cosu * cosu - 1;
	temp = 1 / pl; temp1 = CK2 * temp; temp2 = temp1 * temp;
	double rk = r * (1 - 1.5 * temp2 * betal * t->x3thm1) + 0.5 * temp1 * t->x1mth2 * cos2u;
	double uk = u - 0.25 * temp2 * t->x7thm1 * sin2u;
	double xnodek = xnode + 1.5 * temp2 * t->cosio * sin2u;
	double xinck = t->xincl + 1.5 * temp2 * t->cosio * t->sinio * cos2u;
	double rdotk = rdot - xn * temp1 * t->x1mth2 * sin2u;
	double rfdotk = rfdot + xn * temp1 * (t->x1mth2 * cos2u + 1.5 * t->x3thm1);
	double sinuk = m_sin(uk), cosuk = m_cos(uk), sinik = m_sin(xinck), cosik = m_cos(xinck);
	double sinnok = m_sin(xnodek), cosnok = m_cos(xnodek);
	double xmx = -sinnok * cosik, xmy = cosnok * cosik;
	double ux = xmx * sinuk + cosnok * cosuk, uy = xmy * sinuk + sinnok * cosuk, uz = sinik * sinuk;
	double vx = xmx * cosuk - cosnok * sinuk, vy = xmy * cosuk - sinnok * sinuk, vz = sinik * cosuk;
	pos[0] = rk * ux * XKMPER; pos[1] = rk * uy * XKMPER; pos[2] = rk * uz * XKMPER;
	double k = XKMPER / 60.0;
	vel[0] = (rdotk * ux + rfdotk * vx) * k; vel[1] = (rdotk * uy + rfdotk * vy) * k; vel[2] = (rdotk * uz + rfdotk * vz) * k;
}

static double gmst(double jd)	// Greenwich sidereal angle, radians
{
	double tu = (jd - 2451545.0) / 36525.0;
	double s = 67310.54841 + (876600.0 * 3600 + 8640184.812866) * tu + 0.093104 * tu * tu - 6.2e-6 * tu * tu * tu;
	return m_fmod(s / 240.0 * DEG, TWOPI);	// seconds of time -> degrees (/240)
}

void look(const sat_t *t, double jd, double lat_deg, double lon_deg, double alt_km, look_t *out)
{
	double pos[3], vel[3];
	sgp4(t, (jd - t->epoch_jd) * 1440.0, pos, vel);
	double f = 1 / 298.26, lat = lat_deg * DEG, th = m_fmod(gmst(jd) + lon_deg * DEG, TWOPI);
	double sl = m_sin(lat), cl = m_cos(lat), c = 1 / m_sqrt(1 + f * (f - 2) * sl * sl), sq = (1 - f) * (1 - f) * c;
	double ach = (XKMPER * c + alt_km) * cl;
	double ox = ach * m_cos(th), oy = ach * m_sin(th), oz = (XKMPER * sq + alt_km) * sl;
	double w = 7.292115e-5;			// Earth's rotation, rad/s
	double ovx = -w * oy, ovy = w * ox;
	double rx = pos[0] - ox, ry = pos[1] - oy, rz = pos[2] - oz;
	double vx = vel[0] - ovx, vy = vel[1] - ovy, vz = vel[2];
	double range = m_sqrt(rx * rx + ry * ry + rz * rz);
	double st = m_sin(th), ct = m_cos(th);
	double ts = sl * ct * rx + sl * st * ry - cl * rz;
	double te = -st * rx + ct * ry;
	double tz = cl * ct * rx + cl * st * ry + sl * rz;
	double az = m_atan2(-te, ts) + M_PI_D;
	out->az = az / DEG;
	out->el = m_asin(tz / range) / DEG;
	out->range_km = range;
	out->rate_kms = (rx * vx + ry * vy + rz * vz) / range;
	// the sub-satellite point (for the map dot)
	double r = m_sqrt(pos[0] * pos[0] + pos[1] * pos[1]);
	out->lat = m_atan2(pos[2], r) / DEG;
	double lo = m_atan2(pos[1], pos[0]) - gmst(jd);
	lo = m_fmod(lo + M_PI_D, TWOPI) - M_PI_D;
	out->lon = lo / DEG;
}
