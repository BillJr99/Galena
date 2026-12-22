// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// The Yaesu C4FM GPS block (src/ysf_gps.c): positions all over the world read back as written, the same as the APRS
// Mic-E reader (src/aprs_fmt.c, after Dire Wolf) gives for those bytes, and a bad checksum, header or digit refused
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "ysf_gps.h"
#include "aprs_fmt.h"
static int fails, n;
static void check(const char *what, int ok) { n++; if (!ok) { printf("FAIL %s\n", what); fails++; } }
static int near(int32_t a, int32_t b) { return abs(a - b) <= 17; }	// the format keeps hundredths of a minute: 1/6000 degree, ~18 m
static int mice_ref(const uint8_t *b, int32_t *la, int32_t *lo)	// the same bytes through the APRS Mic-E reader
{
	aprs_pkt_t p; memset(&p, 0, sizeof p);
	p.lat = p.lon = APRS_NOPOS; p.alt = APRS_NOALT; p.course = p.speed = -1;
	for (int i = 0; i < 6; i++) { int lo4 = b[5 + i] & 15; p.dst[i] = (char)((b[5 + i] >> 4) == 5 ? 'P' + lo4 : '0' + lo4); }
	char info[16] = { '`', (char)b[11], (char)b[12], (char)b[13], 0x1C, 0x1C, 0x1C, '[', '/' };
	aprs_parse_info(info, 9, &p);
	if (p.type != AP_MICE) return 0;
	*la = p.lat; *lo = p.lon; return 1;
}
int main(void)
{
	uint8_t b[20]; int32_t la, lo, ra, ro; const char *radio;
	// Cadiz, 36 31.80 N 6 17.04 W, from an FT5D
	ysf_gps_encode(3653000, -628400, 0x33, b);
	check("Cadiz decodes", ysf_gps_decode(b, 20, &la, &lo, &radio));
	check("Cadiz latitude", near(la, 3653000)); check("Cadiz longitude", near(lo, -628400));
	check("the radio's name", radio && !strcmp(radio, "FT5D"));
	check("Cadiz as Mic-E", mice_ref(b, &ra, &ro) && ra == la && ro == lo);
	// the bytes: 3 6 3 1 8 0, north, no offset under 10 degrees -> offset, west
	check("latitude digits", b[5] == 0x53 && b[6] == 0x56 && b[7] == 0x53 && b[8] == 0x51 && b[9] == 0x58 && b[10] == 0x50);
	check("longitude bytes", b[11] == 0x7C && b[12] == 0x2D && b[13] == 0x1C + 4);
	// everywhere: every longitude band (0-9, 10-99, 100-109, 110-179) on both sides, both hemispheres
	srand(7);
	int bad = 0, diff = 0;
	for (int k = 0; k < 20000; k++) {
		int32_t lat = (rand() % 17999999) - 8999999, lon = (rand() % 35999999) - 17999999;
		ysf_gps_encode(lat, lon, 0x28, b);
		if (!ysf_gps_decode(b, 20, &la, &lo, &radio) || !near(la, lat) || !near(lo, lon)) bad++;
		else if (!mice_ref(b, &ra, &ro) || ra != la || ro != lo) diff++;
	}
	check("20000 positions read back", bad == 0);
	check("20000 positions the same as the Mic-E reader", diff == 0);
	if (bad || diff) printf("  %d wrong, %d unlike Mic-E\n", bad, diff);
	// the edges of the longitude bands
	static const int32_t edges[] = { 0, 900000, 999999, 1000000, 9999999, 10000000, 10999999, 11000000, 17999999 };
	for (unsigned i = 0; i < sizeof edges / sizeof edges[0]; i++) for (int s = -1; s <= 1; s += 2) {
		int32_t lon = s * edges[i]; ysf_gps_encode(4000000, lon, 0x25, b);
		char t[60]; snprintf(t, sizeof t, "longitude %d", (int)lon);
		check(t, ysf_gps_decode(b, 20, &la, &lo, &radio) && near(lo, lon) && mice_ref(b, &ra, &ro) && ro == lo);
	}
	// in a longer block (V/D mode 1: 20 bytes a frame), with filler after the checksum
	uint8_t big[100]; memset(big, ' ', sizeof big); ysf_gps_encode(-3386000, 15120000, 0x31, big);	// Sydney
	check("in a 100-byte block", ysf_gps_decode(big, 100, &la, &lo, &radio) && near(la, -3386000) && near(lo, 15120000) && !strcmp(radio, "FTM-300D"));
	// a checksum that is itself 03, like the ETX before it (32.43793 N 108.87910 E)
	ysf_gps_encode(3243793, 10887910, 0x28, b);
	check("a checksum of 03", b[18] == 0x03 && ysf_gps_decode(b, 20, &la, &lo, &radio) && near(la, 3243793) && near(lo, 10887910));
	// refused
	ysf_gps_encode(3653000, -628400, 0x33, b); b[18]++;
	check("a bad checksum", !ysf_gps_decode(b, 20, &la, &lo, &radio));
	ysf_gps_encode(3653000, -628400, 0x33, b); b[2] = 0x63; b[18]++;
	check("not a GPS block", !ysf_gps_decode(b, 20, &la, &lo, &radio));
	ysf_gps_encode(3653000, -628400, 0x33, b); b[6] = 0x4A; b[18] = (uint8_t)(b[18] - 0x56 + 0x4A);
	check("a digit that is not one", !ysf_gps_decode(b, 20, &la, &lo, &radio));
	ysf_gps_encode(3653000, -628400, 0x99, b);
	check("an unknown radio: the position, no name", ysf_gps_decode(b, 20, &la, &lo, &radio) && radio == 0);
	memset(b, ' ', 20);
	check("spaces", !ysf_gps_decode(b, 20, &la, &lo, &radio));
	if (fails) { printf("ysf_gps_test: %d of %d failed\n", fails, n); return 1; }
	printf("ysf_gps_test: all %d passed\n", n);
	return 0;
}
