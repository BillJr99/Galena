// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
typedef struct {
	double epoch_jd, bstar, xincl, xnodeo, eo, omegao, xmo, xno;
	double xnodp, aodp, c1, c4, c5, sinio, cosio, x1mth2, x3thm1, x7thm1, xmdot, omgdot, xnodot, omgcof, xmcof, xnodcf;
	double t2cof, xlcof, aycof, delmo, sinmo, eta, d2, d3, d4, t3cof, t4cof, t5cof;
	int isimp;
} sat_t;
typedef struct { double az, el, range_km, rate_kms, lat, lon; } look_t;
int sgp4_init(sat_t *t, const char *l1, const char *l2);	// 0: a deep-space orbit (not handled)
void sgp4(const sat_t *t, double tsince_min, double pos[3], double vel[3]);	// TEME, km and km/s
double jd_of(int y, int mo, int d, int h, int mi, double s);
void look(const sat_t *t, double jd, double lat_deg, double lon_deg, double alt_km, look_t *out);
