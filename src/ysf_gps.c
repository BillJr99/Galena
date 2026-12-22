// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: the GPS position inside a Yaesu C4FM transmission. The layout is the one YSFGateway (G4KLX, GPL-2.0-or-
// later, GPS.cpp) reads, written again here: byte 1-2 22 62 (short) or 47 64 (long), byte 4 the radio's model,
// bytes 5-10 the latitude as an APRS Mic-E destination (a digit in each low nibble; byte 8's high nibble 5 north,
// 3 south; byte 9's 5 adds 100 to the longitude; byte 10's 3 east, 5 west), bytes 11-13 the longitude as Mic-E's
// degrees, minutes and hundredths (+28), then ETX (03) and a checksum (the sum of the bytes up to the ETX).
#include "ysf_gps.h"

static const struct { uint8_t id; const char *name; } models[] = {
	{ 0x20, "DR-2X" }, { 0x24, "FT-1D" }, { 0x25, "FTM-400D" }, { 0x26, "DR-1X" }, { 0x27, "FT-991A" }, { 0x28, "FT-2D" },
	{ 0x29, "FTM-100D" }, { 0x30, "FT-3D" }, { 0x31, "FTM-300D" }, { 0x33, "FT5D" },
};

int ysf_gps_decode(const uint8_t *b, int n, int32_t *lat_e5, int32_t *lon_e5, const char **radio)
{
	if (n < 16) return 0;
	// the ETX whose checksum is right, from the end (the checksum itself can be 03: the first 03 from the end is not
	// always the ETX)
	int end = -1;
	for (int i = n - 2; i > 13 && end < 0; i--) {
		if (b[i] != 0x03) continue;
		uint8_t s = 0; for (int k = 0; k <= i; k++) s = (uint8_t)(s + b[k]);
		if (s == b[i + 1]) end = i;
	}
	if (end < 0) return 0;
	if (!(b[1] == 0x22 && b[2] == 0x62) && !(b[1] == 0x47 && b[2] == 0x64)) return 0;
	int d[6];
	for (int i = 0; i < 6; i++) {
		int hi = b[5 + i] >> 4, lo = b[5 + i] & 15;
		if ((hi != 5 && hi != 3) || lo > (i == 5 ? 10 : 9)) return 0;	// (the last digit can read 10: some Yaesu firmware, as YSFGateway notes)
		d[i] = lo;
	}
	int lat_deg = d[0] * 10 + d[1], lat_min = d[2] * 10 + d[3], lat_h = d[4] * 10 + d[5];
	if (lat_deg > 89 || lat_min > 59 || lat_h > 99) return 0;
	int north = (b[8] >> 4) == 5, offs = (b[9] >> 4) == 5, west = (b[10] >> 4) == 5;
	int c = b[11], deg;
	if (offs && c >= 0x76 && c <= 0x7F) deg = c - 0x76;			// 0 to 9
	else if (offs && c >= 0x6C && c <= 0x75) deg = 100 + c - 0x6C;		// 100 to 109
	else if (offs && c >= 0x26 && c <= 0x6B) deg = 110 + c - 0x26;		// 110 to 179
	else if (!offs && c >= 0x26 && c <= 0x7F) deg = 10 + c - 0x26;		// 10 to 99
	else return 0;
	c = b[12];
	int min = c >= 0x58 && c <= 0x61 ? c - 0x58 : c >= 0x26 && c <= 0x57 ? 10 + c - 0x26 : -1;
	if (min < 0 || b[13] < 0x1C || b[13] > 0x7F) return 0;
	int hund = b[13] - 0x1C;
	if (hund > 99 || deg > 179) return 0;
	int32_t la = lat_deg * 100000 + (lat_min * 100 + lat_h) * 50 / 3, lo = deg * 100000 + (min * 100 + hund) * 50 / 3;
	*lat_e5 = north ? la : -la; *lon_e5 = west ? -lo : lo;
	*radio = 0;
	for (unsigned i = 0; i < sizeof models / sizeof models[0]; i++) if (models[i].id == b[4]) *radio = models[i].name;
	return 1;
}

void ysf_gps_encode(int32_t lat_e5, int32_t lon_e5, uint8_t radio, uint8_t out[20])
{
	for (int i = 0; i < 20; i++) out[i] = ' ';
	int north = lat_e5 >= 0, west = lon_e5 < 0;
	uint32_t la = (uint32_t)(north ? lat_e5 : -lat_e5), lo = (uint32_t)(west ? -lon_e5 : lon_e5);
	uint32_t lam = (la % 100000) * 3 / 50, lom = (lo % 100000) * 3 / 50;	// hundredths of a minute
	int lad = (int)(la / 100000), lod = (int)(lo / 100000);
	int dg[6] = { lad / 10, lad % 10, (int)(lam / 1000), (int)(lam / 100 % 10), (int)(lam / 10 % 10), (int)(lam % 10) };
	int offs = lod < 10 || lod >= 100;
	out[0] = 0; out[1] = 0x22; out[2] = 0x62; out[3] = 0; out[4] = radio;
	for (int i = 0; i < 6; i++) {
		int hi = i < 3 ? 5 : i == 3 ? (north ? 5 : 3) : i == 4 ? (offs ? 5 : 3) : (west ? 5 : 3);
		out[5 + i] = (uint8_t)(hi << 4 | dg[i]);
	}
	out[11] = (uint8_t)(lod < 10 ? 0x76 + lod : lod < 100 ? 0x26 + lod - 10 : lod < 110 ? 0x6C + lod - 100 : 0x26 + lod - 110);
	int m = (int)(lom / 100), h = (int)(lom % 100);
	out[12] = (uint8_t)(m < 10 ? 0x58 + m : 0x26 + m - 10);
	out[13] = (uint8_t)(0x1C + h);
	out[14] = out[15] = out[16] = 0x1C;		// speed and course 0 (Mic-E)
	out[17] = 0x03;
	uint8_t s = 0; for (int i = 0; i <= 17; i++) s = (uint8_t)(s + out[i]);
	out[18] = s;
}
