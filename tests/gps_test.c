// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32, APRS+: the GPS reader on the PC (make test).
#include <stdio.h>
#include <string.h>
#include "../src/gps.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void feed(const char *body)	// "GPRMC,...": the $ and the checksum are added here
{
	char l[128]; unsigned char x = 0;
	for (const char *p = body; *p; p++) x ^= (unsigned char)*p;
	snprintf(l, sizeof l, "$%s*%02X\r\n", body, x);
	for (char *q = l; *q; q++) gps_byte(*q);
}
static const gps_sat_t *sat(int sys, int prn)
{
	for (int i = 0; i < gps.nsat; i++) if (GPS_SYS(&gps.sat[i]) == sys && gps.sat[i].prn == prn) return &gps.sat[i];
	return 0;
}
static int used(void) { int n = 0; for (int i = 0; i < gps.nsat; i++) if (gps.sat[i].sys & GPS_SAT_USED) n++; return n; }

// EA7JRS: an RMC at a position (1e-5 degrees), speed in km/h x 10, course in degrees
static void rmc_at(int32_t la, int32_t lo, int kmh10, int course)
{
	char b[128], ns = la < 0 ? 'S' : 'N', ew = lo < 0 ? 'W' : 'E';
	int32_t a = la < 0 ? -la : la, o = lo < 0 ? -lo : lo;
	double lm = (a % 100000) * 60.0 / 100000.0, om = (o % 100000) * 60.0 / 100000.0;
	snprintf(b, sizeof b, "GPRMC,120000.000,A,%02d%07.4f,%c,%03d%07.4f,%c,%.2f,%d.0,141226,,,A", (int)(a / 100000), lm, ns, (int)(o / 100000), om, ew, kmh10 / 18.52, course);
	feed(b);
}
static unsigned rs = 12345; static int noise(int n) { rs = rs * 1103515245u + 12345u; return (int)((rs >> 16) % (unsigned)(2 * n + 1)) - n; }
int main(void)
{
	// a cycle as an ATGM336H sends it (GGA, GSA x 2, GSV, RMC), GPS + BeiDou
	feed("GNGGA,083015.000,3631.8000,N,00617.0000,W,1,07,0.9,12.5,M,45.0,M,,");
	feed("GPGSA,A,3,02,05,13,18,,,,,,,,,1.6,0.9,1.3");
	feed("BDGSA,A,3,07,10,23,,,,,,,,,,1.6,0.9,1.3");
	feed("GPGSV,2,1,06,02,65,045,42,05,40,120,38,07,22,200,31,09,12,300,");
	feed("GPGSV,2,2,06,13,70,250,44,18,55,160,40");
	feed("BDGSV,1,1,04,07,50,100,35,10,30,200,28,23,20,300,22,02,05,010,");
	feed("GNRMC,083015.000,A,3631.8000,N,00617.0000,W,0.30,123.4,111226,,,A");
	CHECK(gps.fix && gps.mode == 3 && gps.quality == 1, "3D fix: fix %d mode %d quality %d", gps.fix, gps.mode, gps.quality);
	CHECK(gps.lat_e5 == 3653000 && gps.lon_e5 == -628333, "position %d %d", (int)gps.lat_e5, (int)gps.lon_e5);
	CHECK(gps.hdop10 == 9 && gps.pdop10 == 16, "HDOP %d PDOP %d", gps.hdop10, gps.pdop10);
	CHECK(gps.alt_ok && gps.alt_dm == 125, "altitude %d (%d)", (int)gps.alt_dm, gps.alt_ok);
	CHECK(gps.nsat == 10 && gps.in_view == 10, "satellites in view %d", gps.nsat);
	CHECK(used() == 7, "satellites in the fix %d", used());
	CHECK(sat(0, 2) && (sat(0, 2)->sys & GPS_SAT_USED) && sat(2, 2) && !(sat(2, 2)->sys & GPS_SAT_USED), "GPS 02 used, BeiDou 02 not");
	CHECK(sat(2, 7) && sat(2, 7)->snr == 35 && sat(2, 7)->az == 100 && sat(2, 7)->elev == 50, "BeiDou 07");
	CHECK(gps.speed_kmh10 == 0, "0.3 knots is standing still: %d", gps.speed_kmh10);
	CHECK(gps_good(), "good enough to send");

	// moving, then stopped: the course of the last movement stays
	feed("GNRMC,083016.000,A,3631.8000,N,00617.0000,W,10.0,045.0,111226,,,A");
	CHECK(gps.speed_kmh10 == 185 && gps.course10 == 450, "moving: %d %d", gps.speed_kmh10, gps.course10);
	feed("GNRMC,083017.000,A,3631.8000,N,00617.0000,W,0.2,301.0,111226,,,A");
	CHECK(gps.speed_kmh10 == 0 && gps.course10 == 450, "stopped: %d %d", gps.speed_kmh10, gps.course10);

	// a module with no GPS satellites in its GSV (BeiDou only): the list still turns over
	for (int i = 0; i < 8; i++) {
		feed("BDGSV,1,1,02,07,50,100,35,10,30,200,28");
		feed("GNRMC,083018.000,A,3631.8000,N,00617.0000,W,0.0,,111226,,,A");
	}
	CHECK(gps.nsat == 2 && sat(2, 7) && sat(2, 10) && !sat(0, 2), "old satellites gone: %d left", gps.nsat);

	// NMEA 4.10: a signal ID after the satellites, the same satellite on two signals, a system ID in GSA
	feed("GNGSA,A,3,03,08,,,,,,,,,,,1.2,0.7,1.0,3");
	feed("GAGSV,1,1,03,03,60,090,40,08,30,180,33,15,10,270,,7");
	feed("GAGSV,1,1,03,03,60,090,36,08,30,180,38,15,10,270,,2");
	feed("GNRMC,083019.000,A,3631.8000,N,00617.0000,W,0.0,,111226,,,A,V");
	CHECK(gps.nsat == 5 && sat(3, 3) && sat(3, 8) && sat(3, 15), "Galileo: %d", gps.nsat);
	CHECK(sat(3, 3)->snr == 40 && sat(3, 8)->snr == 38, "the stronger signal: %d %d", sat(3, 3)->snr, sat(3, 8)->snr);
	CHECK(used() == 2 && (sat(3, 3)->sys & GPS_SAT_USED) && !(sat(3, 15)->sys & GPS_SAT_USED), "Galileo in the fix by system ID: %d", used());
	CHECK(!sat(3, 7) && !sat(3, 2), "the signal ID is not a satellite");

	// a 2D fix has no altitude; a poor one is not sent
	feed("GNGSA,A,2,03,08,,,,,,,,,,,9.9,7.5,1.0,3");
	feed("GNGGA,083020.000,3631.8000,N,00617.0000,W,1,03,7.5,99.0,M,45.0,M,,");
	feed("GNRMC,083020.000,A,3631.8000,N,00617.0000,W,0.0,,111226,,,A,V");
	CHECK(gps.fix && gps.mode == 2 && !gps.alt_ok, "2D: mode %d altitude %d", gps.mode, gps.alt_ok);
	CHECK(!gps_good() && gps.hdop10 == 75, "HDOP 7.5 is too poor: %d", gps.hdop10);

	// the fix is lost: the position stays as the last one
	feed("GNRMC,083021.000,V,,,,,,,111226,,,N,V");
	CHECK(!gps.fix && gps.had_fix && gps.lat_e5 == 3653000, "lost: fix %d last %d", gps.fix, (int)gps.lat_e5);
	gps_tick(3000);
	CHECK(gps.age_s == 3, "age %u", (unsigned)gps.age_s);

	// the module goes silent with a fix: it expires
	feed("GNGSA,A,3,03,08,,,,,,,,,,,1.2,0.7,1.0,3");
	feed("GNRMC,083022.000,A,3631.9000,N,00617.0000,W,0.0,,111226,,,A,V");
	CHECK(gps.fix && gps.age_s == 0, "fix again");
	gps_tick(4000);
	CHECK(gps.fix, "4 s of silence: still a fix");
	gps_tick(2000);
	CHECK(!gps.fix && gps.nsat, "6 s: no fix");
	gps_tick(120000);
	CHECK(!gps.nsat && !gps.used && gps.age_s >= 120 && gps.had_fix, "silent: no satellites, age %u", (unsigned)gps.age_s);

	// a bad checksum is ignored
	uint32_t n = gps.sentences;
	for (const char *q = "$GNRMC,083023.000,A,3631.9000,N,00617.0000,W,0.0,,111226,,,A*00\r\n"; *q; q++) gps_byte(*q);
	CHECK(gps.sentences == n && !gps.fix, "bad checksum");

	// the clock: set by the GPS, it goes on by itself when the GPS says no more
	feed("GNRMC,235958.000,A,3631.9000,N,00617.0000,W,0.0,,311226,,,A,V");
	CHECK(gps.have_time && gps.tod_ok && gps.time_src == GPS_TIME_GPS && gps.hour == 23 && gps.second == 58, "time from the GPS");
	gps_tick(1000); gps_tick(1000); gps_tick(1500);
	CHECK(gps.hour == 0 && gps.minute == 0 && gps.second == 1 && gps.day == 1 && gps.month == 1 && gps.year == 27, "over the new year by itself: %02d:%02d:%02d %d/%d/%d", gps.hour, gps.minute, gps.second, gps.day, gps.month, gps.year);
	CHECK(gps.time_age_s == 3, "the time's age: %u", (unsigned)gps.time_age_s);
	feed("GNRMC,120000.000,A,3631.9000,N,00617.0000,W,0.0,,290228,,,A,V");
	gps_tick(12u * 3600 * 1000);
	CHECK(gps.day == 1 && gps.month == 3 && gps.hour == 0, "29 February 2028 to 1 March: %d/%d %d h", gps.day, gps.month, gps.hour);
	CHECK(!gps_set_time(GPS_TIME_APRS, 0, 0, 0, 10, 0, 0) && gps.hour == 0, "APRS does not move a clock the GPS has set");
	CHECK(gps_set_time(GPS_TIME_HAND, 2027, 6, 15, 18, 30, 0) && gps.time_src == GPS_TIME_HAND && gps.hour == 18 && gps.month == 6, "typed");
	CHECK(!gps_set_time(GPS_TIME_HAND, 2027, 2, 30, 18, 30, 0) && !gps_set_time(GPS_TIME_HAND, 0, 0, 0, 24, 0, 0), "no 30 February, no 24 h");
	feed("GNRMC,070000.000,V,,,,,,,160627,,,N,V");
	CHECK(gps.time_src == GPS_TIME_GPS && gps.hour == 7 && gps.day == 16, "the GPS again, even with no fix");
	// a module with no time yet: counting from 1980, or nothing; the clock is left alone
	feed("GNRMC,000012.000,V,,,,,,,060180,,,N,V");
	feed("GNRMC,,V,,,,,,,,,,N,V");
	CHECK(gps.hour == 7 && gps.year == 27, "a 1980 date or no time is not a time");
	// with no GPS at all: the time of day from APRS, then no date
	memset(&gps, 0, sizeof gps);
	CHECK(gps_set_time(GPS_TIME_APRS, 0, 0, 0, 9, 23, 0) && gps.tod_ok && !gps.have_time && gps.time_src == GPS_TIME_APRS, "the time of day from APRS");
	gps_tick(60000);
	CHECK(gps.hour == 9 && gps.minute == 24, "and it runs: %02d:%02d", gps.hour, gps.minute);

	// EA7JRS: walking north-east at 4.3 km/h (1.2 m/s), fixes 2 m off at random and the module's course all over:
	// the heading from the movement, within 10 degrees
	memset(&gps, 0, sizeof gps);
	{ int32_t la = 3653000, lo = -629000;
	  for (int i = 0; i < 40; i++) { la += 76; lo += 95; rmc_at(la + noise(2), lo + noise(2), 43, (45 + noise(60) + 360) % 360); gps_tick(10000); }	// (a fix every 10 s shown)
	  int e = (int)gps.hdg10 - 450; if (e > 1800) e -= 3600; if (e < -1800) e += 3600;
	  CHECK(gps.hdg_conf == 1 && e > -100 && e < 100, "walking NE: heading %d.%d, conf %d", gps.hdg10 / 10, gps.hdg10 % 10, gps.hdg_conf);
	  // driving east at 60 km/h: the GPS course, conf 2
	  for (int i = 0; i < 20; i++) { lo += 21; rmc_at(la, lo, 600, 90); gps_tick(1000); }
	  CHECK(gps.hdg_conf == 2 && gps.hdg10 > 880 && gps.hdg10 < 920, "driving E: heading %d", gps.hdg10 / 10);
	  // standing still: kept, not live; the fixes averaged
	  int32_t sla = la, slo = lo; int j0;
	  for (int i = 0; i < 60; i++) { rmc_at(sla + noise(8), slo + noise(8), 0, 0); gps_tick(1000); }
	  CHECK(!gps.hdg_live && gps.hdg10 > 880 && gps.hdg10 < 920, "stopped: the heading kept");
	  int32_t bla, blo; gps_best(&bla, &blo);
	  CHECK(gps.avg_n == 60 && bla - sla < 3 && sla - bla < 3 && blo - slo < 3 && slo - blo < 3, "stopped: %d fixes averaged, %d %d off", gps.avg_n, (int)(bla - sla), (int)(blo - slo));
	  // a fix 3 km away the next second: left out, the position kept; and its speed and course are left out too
	  rmc_at(sla, slo, 600, 90); gps_tick(1000);
	  CHECK(gps.speed_kmh10 == 600 && gps.course10 == 900, "moving again: %d %d", gps.speed_kmh10, gps.course10);
	  j0 = gps.jumps; rmc_at(sla + 2700, slo, 300, 270); gps_tick(1000);
	  CHECK(gps.jumps == j0 + 1 && gps.lat_e5 < sla + 100 && gps.speed_kmh10 == 600 && gps.course10 == 900,
		"the jump's speed and course are not taken: jumps %d speed %d course %d", (int)gps.jumps, gps.speed_kmh10, gps.course10);
	  // a fix 3 km away the next second: left out, the position kept; three in a row: taken (moved for real)
	  j0 = gps.jumps; rmc_at(sla + 2700, slo, 0, 0); gps_tick(1000);
	  CHECK(gps.jumps == j0 + 1 && gps.lat_e5 < sla + 100, "a 3 km jump left out: jumps %d lat %d sla %d", gps.jumps, (int)gps.lat_e5, (int)sla);
	  rmc_at(sla + 2700, slo, 0, 0); gps_tick(1000); rmc_at(sla + 2700, slo, 0, 0); gps_tick(1000); rmc_at(sla + 2700, slo, 0, 0); gps_tick(1000);
	  CHECK(gps.lat_e5 == sla + 2700, "the fourth one there: taken");
	  rmc_at(sla + 2700, slo, 0, 0);
	  CHECK(gps.avg_n <= 2, "a new place: the average starts again");
	  gps_tick(70000); j0 = gps.jumps; rmc_at(sla + 90000, slo, 0, 0);
	  CHECK(gps.jumps == j0 && gps.lat_e5 == sla + 90000, "after a minute without a fix: a far one taken at once");
	}
	gps.hdop10 = 12; gps.fix = 1; gps.avg_n = 0;
	CHECK(gps_error_m() == 6, "HDOP 1.2: about 6 m");
	gps.avg_n = 100;
	CHECK(gps_error_m() == 2, "averaged 100 fixes: about 2 m");
	printf("%d checks, %d failed\n", checks, fails);
	return fails != 0;
}
