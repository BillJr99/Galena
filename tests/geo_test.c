// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32, APRS+: the formulas shared with the APRS LoRa+ project, with the reference values of its core
// (SelfTest.kt of the app, lib/plotter_core of the plotter: pygeomag for the WMM).
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "../src/geo.h"
double m_sin(double x) { return sin(x); } double m_cos(double x) { return cos(x); } double m_sqrt(double x) { return sqrt(x); }
double m_atan2(double y, double x) { return atan2(y, x); } double m_asin(double x) { return asin(x); }
double m_fmod(double x, double y) { double r = fmod(x, y); return r < 0 ? r + y : r; }

static int checks, fails;
#define NEAR(v, want, tol, what) do { checks++; double _v = (v); if (fabs(_v - (want)) > (tol)) { fails++; printf("FAIL %s: %.5f, want %.5f\n", what, _v, (double)(want)); } } while (0)
#define CHECK(c, what) do { checks++; if (!(c)) { fails++; printf("FAIL %s\n", what); } } while (0)

int main(void)
{
	NEAR(wmm_declination(36.53, -6.29, 0.0, 2026.86), -0.0318, 0.002, "WMM declination Rota");
	NEAR(wmm_declination(89.0, -121.0, 28.0, 2025.0), -99.7746, 0.01, "WMM declination north pole area");
	NEAR(wmm_declination(-80.0, 240.0, 48.0, 2027.5), 68.2187, 0.01, "WMM declination Antarctica");
	NEAR(wmm_declination(0.0, 0.0, 0.0, 2026.0), -3.8929, 0.002, "WMM declination 0/0");
	CHECK(!wmm_expired(2029.99) && wmm_expired(2030.0) && !strcmp(wmm_name, "WMM-2025"), "WMM validity");
	NEAR(wmm_year(2026, 1, 1), 2026.0, 1e-9, "1 January"); NEAR(wmm_year(2026, 7, 2), 2026.4986, 0.001, "mid year"); NEAR(wmm_year(2028, 12, 31), 2028.9973, 0.001, "leap year");
	// great circle: Madrid - Rota and a long one (JFK - LHR, 5540 km on this sphere), a degree of latitude, the equator
	NEAR(geo_distance_km(0, 0, 1, 0), 111.195, 0.001, "a degree of latitude");
	NEAR(geo_distance_km(0, 0, 0, 90), 6371.0088 * 3.14159265358979 / 2, 0.001, "a quarter of the equator");
	NEAR(geo_distance_km(40.6413, -73.7781, 51.4700, -0.4543), 5540.0, 3.0, "JFK - LHR");
	NEAR(geo_bearing(40.6413, -73.7781, 51.4700, -0.4543), 51.4, 0.2, "JFK - LHR initial bearing");
	NEAR(geo_bearing(0, 0, 1, 0), 0.0, 1e-9, "north"); NEAR(geo_bearing(0, 0, 0, 1), 90.0, 1e-9, "east");
	NEAR(geo_bearing(0, 0, -1, 0), 180.0, 1e-9, "south"); NEAR(geo_bearing(0, 0, 0, -1), 270.0, 1e-9, "west");
	CHECK(geo_metres_e5(3653000, -629000, 3653000, -629000) == 0, "no distance");
	NEAR(geo_metres_e5(3653000, -629000, 3654000, -629000), 1111.95, 1.0, "0.01 degrees north");
	// the date line: the difference between two longitudes wraps to -180..180, so the APRS map does not put a station
	// just across it on the far side of the world (the auto range and the station's place both use this)
	CHECK(geo_lon_diff_e5(17990000, -17990000) == -20000, "across the date line, 0.2 degrees west");
	CHECK(geo_lon_diff_e5(-17990000, 17990000) == 20000, "across the date line, 0.2 degrees east");
	CHECK(geo_lon_diff_e5(-629000, -629000) == 0, "the same longitude");
	CHECK(geo_lon_diff_e5(-600000, -700000) == 100000, "a degree apart, no wrap");
	CHECK(geo_lon_diff_e5(-18000000, 18000000) == 0, "the date line itself");
	CHECK(geo_lon_diff_e5(99900000, 0) == -8100000, "a malformed longitude several turns out");
	CHECK(geo_bearing_e5(3653000, -629000, 3653000, -628000) == 90 && geo_bearing_e5(3653000, -629000, 3652000, -629000) == 180, "bearings from 1e-5 degrees");
	char t[9];
	geo_locator(3662000, -635000, 6, t); CHECK(!strcmp(t, "IM66to"), "locator Rota");
	geo_locator(4071280, -7400600, 8, t); CHECK(!strcmp(t, "FN20xr91"), "locator New York, 8"); geo_locator(4071280, -7400600, 4, t); CHECK(!strcmp(t, "FN20"), "locator, 4");
	// the sun's altitude, against PyEphem (pressure 0, no refraction)
	NEAR(geo_sun_alt(2461386.0180556, 36.62, -6.36), 30.333, 0.3, "sun Rota noon");
	NEAR(geo_sun_alt(2461386.2201389, 36.62, -6.36), -2.108, 0.3, "sun Rota sunset");
	NEAR(geo_sun_alt(2461386.0416667, 40.7128, -74.006), 6.982, 0.3, "sun New York morning");
	NEAR(geo_sun_alt(2461385.9583333, 69.65, 18.96), -2.757, 0.3, "sun Tromso polar night");
	NEAR(geo_sun_alt(2461212.5833333, -33.87, 151.21), 32.686, 0.3, "sun Sydney winter noon");
	NEAR(geo_sun_alt(2461213.0, 51.4779, 0), 61.957, 0.3, "sun Greenwich solstice");
	printf("%d checks, %d failed\n", checks, fails);
	return fails != 0;
}
