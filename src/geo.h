// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32, APRS+: the formulas of the APRS LoRa+ project (the core of the app and lib/plotter_core of the plotter),
// so the radio gives the same numbers as the tracker, the app, the Display and the plotter:
// great-circle distance and initial bearing on the mean sphere, the Maidenhead locator and the magnetic declination of
// the World Magnetic Model.
#pragma once
#include <stdint.h>

double geo_distance_km(double lat1, double lon1, double lat2, double lon2);	// haversine, R = 6371.0088 km
double geo_bearing(double lat1, double lon1, double lat2, double lon2);		// initial bearing, 0..360, north = 0
uint32_t geo_metres_e5(int32_t la1, int32_t lo1, int32_t la2, int32_t lo2);	// the same from 1e-5 degrees, in metres
int32_t geo_lon_diff_e5(int32_t lon_e5, int32_t ref_e5);				// the difference in 1e-5 degrees, wrapped to -180..180 (the date line)
int geo_bearing_e5(int32_t la1, int32_t lo1, int32_t la2, int32_t lo2);		// rounded, 0..359
void geo_locator(int32_t lat_e5, int32_t lon_e5, int chars, char *out);		// 4, 6 or 8 characters: IM66um52

// WMM: geodetic WGS84 latitude / longitude, altitude above the ellipsoid in km, decimal year; degrees, + east
double wmm_declination(double lat, double lon, double alt_km, double year);
double wmm_year(int year, int month, int day);		// decimal year of a date
extern const char wmm_name[];				// "WMM-2025"
int wmm_expired(double year);				// the model is for 5 years
// The sun's altitude in degrees at a Julian day (UTC) and a place; over -0.833 the sun is up (sunrise and sunset)
double geo_sun_alt(double jd, double lat, double lon);
