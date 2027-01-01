// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32 APRS on the PC: reading and writing APRS packets (examples from APRS101 and from the air).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/aprs_fmt.h"
#include "../src/ax25.h"

static int *C, *F;
#define CHECK(c, ...) do { (*C)++; if (!(c)) { (*F)++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define NEAR(a, b, t) ((a) - (b) <= (t) && (b) - (a) <= (t))

static aprs_pkt_t P;
static int parse(const char *tnc2)
{
	uint8_t f[400];
	int n = ax25_from_tnc2(tnc2, f, sizeof f);
	if (!n) { printf("bad tnc2 %s\n", tnc2); return 0; }
	return aprs_parse(f, n, &P);
}

static void devices(void)
{
	CHECK(aprs_device("APFMLT") && !strcmp(aprs_device("APFMLT"), "FMO-LITE"), "APFMLT '%s'", aprs_device("APFMLT"));
	CHECK(aprs_device("APJMF1") && !strcmp(aprs_device("APJMF1"), "AR-APRS"), "APJMF1 '%s'", aprs_device("APJMF1"));
	CHECK(aprs_device("APJMF2") && !strcmp(aprs_device("APJMF2"), "AR-LORA"), "APJMF2 '%s'", aprs_device("APJMF2"));
	CHECK(aprs_device("APNETC") && !strcmp(aprs_device("APNETC"), "APRS.NET APRS-IS CLI"), "APNETC '%s'", aprs_device("APNETC"));
}

static void reading(void)
{
	parse("EA7JRS-9>APZWVX,WIDE1-1:!4903.50N/07201.75W-Test 001234");
	CHECK(P.type == AP_POS && P.lat == 4905833 && P.lon == -7202916 && P.sym_t == '/' && P.sym_c == '-', "plain %d %d %d", P.type, P.lat, P.lon);
	CHECK(!strcmp(P.text, "Test 001234") && !P.msg_cap && P.dev && !strcmp(P.dev, "WaveX DM-32") && !P.via[0], "plain text '%s' dev '%s' via '%s'", P.text, P.dev ? P.dev : "-", P.via);
	parse("EA7JRS-9>APRS,EA7URC-3*,WIDE1*,WIDE2-1:/092345z4903.50N/07201.75W>Test1234");
	CHECK(P.type == AP_POS && P.ts && P.lat == 4905833 && P.sym_c == '>' && !strcmp(P.text, "Test1234"), "time stamp: %d %d '%s'", P.type, P.lat, P.text);
	CHECK(!strcmp(P.via, "EA7URC-3"), "via %s", P.via);
	parse("EA7JRS-9>APRS:@092345z4903.50N/07201.75W>088/036/A=001234 hi");
	CHECK(P.msg_cap && P.course == 88 && P.speed == 67 && P.alt == 376 && !strcmp(P.text, "hi"), "cse/spd/alt %d %d %d '%s'", P.course, P.speed, P.alt, P.text);
	parse("EA7JRS-9>APRS:!49  .  N/072  .  W-");
	CHECK(P.type == AP_POS && P.amb == 4 && P.lat == 4900000, "ambiguity %d %d", P.amb, P.lat);
	parse("EA7JRS-9>APRS:=/5L!!<*e7>7P[");
	CHECK(P.type == AP_POS && NEAR(P.lat, 4950000, 2) && NEAR(P.lon, -7275000, 2) && P.course == 88 && P.speed == 67 && P.sym_c == '>', "compressed %d %d %d %d", P.lat, P.lon, P.course, P.speed);
	parse("EA7JRS-9>APRS:!/5L!!<*e7OS]S");
	CHECK(NEAR(P.alt, 3049, 2), "compressed altitude %d", P.alt);
	parse("WB2OSZ>TRSW1R,WIDE1-1,WIDE2-2:`c0ol!O[/>=\r");
	CHECK(P.type == AP_MICE && P.lat == 4261866 && P.lon == -7134716 && P.course == 151 && P.speed == 0 && P.mice == MICE_M0, "Mic-E %d %d %d %d %d", P.lat, P.lon, P.course, P.speed, P.mice);
	CHECK(P.dev && !strcmp(P.dev, "Kenwood TH-D72") && P.sym_c == '[' && P.msg_cap, "Mic-E device '%s'", P.dev ? P.dev : "-");
	parse("EA7JRS-9>APRS:!4903.50N/07201.75W>!W12!");
	CHECK(P.lat == 4905834 && P.lon == -7202919 && !P.text[0], "DAO %d %d '%s'", P.lat, P.lon, P.text);
	parse("EA7JRS>APRS::EA7JRS-9 :Hello there{AB}CD");
	CHECK(P.type == AP_MSG && !strcmp(P.to, "EA7JRS-9") && !strcmp(P.text, "Hello there") && !strcmp(P.id, "AB") && !strcmp(P.ackid, "CD"), "message '%s' '%s' '%s' '%s'", P.to, P.text, P.id, P.ackid);
	parse("EA7JRS>APRS::EA7JRS-9 :Plain one{7");
	CHECK(P.type == AP_MSG && !strcmp(P.id, "7") && !P.ackid[0] && !strcmp(P.text, "Plain one"), "message 1.0 '%s'", P.id);
	parse("EA7JRS>APRS::EA7JRS-9 :ack12");
	CHECK(P.type == AP_ACK && !strcmp(P.id, "12"), "ack %d '%s'", P.type, P.id);
	parse("EA7JRS>APRS::EA7JRS-9 :rejAB}");
	CHECK(P.type == AP_REJ && !strcmp(P.id, "AB"), "rej '%s'", P.id);
	parse("EA7JRS>APRS::BLN1     :Net tonight 21h");
	CHECK(P.type == AP_BULLETIN && !strcmp(P.to, "BLN1"), "bulletin");
	parse("EA7JRS>APRS::EA7JRS-9 :?APRSP");
	CHECK(P.type == AP_QUERY && !strcmp(P.text, "?APRSP"), "directed query '%s'", P.text);
	parse("EA7JRS>APRS:;LEADER   *092345z4903.50N/07201.75W>088/036");
	CHECK(P.type == AP_OBJECT && !strcmp(P.name, "LEADER") && P.course == 88 && !P.killed, "object '%s'", P.name);
	parse("EA7JRS>APRS:)AID #2!4903.50N/07201.75WA");
	CHECK(P.type == AP_ITEM && !strcmp(P.name, "AID #2") && P.sym_c == 'A', "item '%s'", P.name);
	parse("EA7JRS>APRS:!4903.50N/07201.75W_220/004g005t077r000p000P000h50b09900wRSW");
	CHECK(P.type == AP_WX && P.wx_dir == 220 && P.wx_wind == 6 && P.wx_gust == 8 && P.wx_temp == 250 && P.wx_hum == 50 && P.wx_press == 9900, "weather %d %d %d %d %d %d", P.wx_dir, P.wx_wind, P.wx_gust, P.wx_temp, P.wx_hum, P.wx_press);
	parse("EA7JRS>APRS:_10090556c220s004g005t-04r000p000P000h50b09900");
	CHECK(P.type == AP_WX && P.wx_temp == -200, "weather no position %d", P.wx_temp);
	parse("EA7JRS>APRS:>092345zNet Control Center");
	CHECK(P.type == AP_STATUS && !strcmp(P.text, "Net Control Center") && P.ts, "status '%s'", P.text);
	parse("EA7JRS>APRS,TCPIP*:}EA7AAA>APRS,TCPIP,EA7JRS*:!4903.50N/07201.75W-Hi");
	CHECK(P.third && !strcmp(P.src, "EA7AAA") && P.type == AP_POS && !strcmp(P.text, "Hi"), "third party '%s'", P.src);
	parse("EA7JRS>APRS:$GPRMC,063909,A,3349.4302,N,11700.3721,W,43.022,89.3,291099,13.6,E*52");
	CHECK(P.type == AP_POS && P.lat == 3382383 && P.lon == -11700620, "NMEA %d %d", P.lat, P.lon);
	parse("EA7JRS>APRS:Beacon text !4903.50N/07201.75W-");
	CHECK(P.type == AP_POS && P.lat == 4905833, "position inside a text");
	parse("EA7JRS>APRS:?APRS?");
	CHECK(P.type == AP_QUERY, "general query");
	parse("EA7JRS>APRS:!4903.50N/07201.75W#PHG5132/W3 digi");
	CHECK(P.phg_km == 13 && !strcmp(P.text, "/W3 digi"), "PHG %d '%s'", P.phg_km, P.text);
	parse("EA7JRS>APRS:!4903.50N/07201.75W-RNG0050 home");
	CHECK(P.phg_km == 80 && !strcmp(P.text, "home"), "RNG %d '%s'", P.phg_km, P.text);
	parse("EA7JRS-9>APRS:!4903.50N/07201.75W>hello|!!!!#$%&|");
	CHECK(P.telem == 3 && P.tl_seq == 0 && P.tl_a[0] == 0 && P.tl_a[1] == 185 && P.tl_a[2] == 369 && !strcmp(P.text, "hello"), "base-91 telemetry: %d %d %d %d '%s'", P.telem, P.tl_a[0], P.tl_a[1], P.tl_a[2], P.text);
	parse("EA7JRS-9>APRS:!4903.50N/07201.75W>|ss1122334455!\"|");
	CHECK(P.telem == 5 && P.tl_seq == 7544 && P.tl_a[0] == 1472 && P.tl_hasbits && P.tl_bits == 0x80, "base-91 with bits: %d %d %d %02x", P.telem, P.tl_seq, P.tl_a[0], P.tl_bits);
	parse("EA7JRS>APRS:T#005,199,000,255,073.5,123,01101001");
	CHECK(P.type == AP_TELEM && P.telem == 5 && P.tl_seq == 5 && P.tl_a[0] == 199 && P.tl_a[3] == 73 && P.tl_a[4] == 123 && P.tl_hasbits && P.tl_bits == 0x69, "T# %d %d %d %d %02x", P.telem, P.tl_seq, P.tl_a[0], P.tl_a[3], P.tl_bits);
	parse("EA7JRS-9>APRS:!4903.50N/07201.75W>a|b|c");
	CHECK(!P.telem && !strcmp(P.text, "a|b|c"), "bars that are not telemetry stay: '%s'", P.text);
	parse("EA7JRS>APRS:>EMERGENCY need help");
	CHECK(P.emergency, "emergency status");
}

static void writing(void)
{
	static const int32_t lats[] = { 3663412, -3366666, 4905833, 1234, -8999999 }, lons[] = { -616045, 15121000, -7202916, 17999999, 5 };
	char info[120], dest[8];
	for (int k = 0; k < 5; k++) {
		aprs_pos_t q = { lats[k], lons[k], k * 70 + 1, k ? 30 * k : -1, k == 2 ? APRS_NOALT : 120 * k, '/', '>', 1, 1, (uint8_t)k, "WaveX" };
		for (int fmt = 0; fmt < FMT_N; fmt++) {
			int n = aprs_info_pos(&q, fmt, info, sizeof info, dest);
			memset(&P, 0, sizeof P);
			P.lat = P.lon = APRS_NOPOS; P.alt = APRS_NOALT; P.course = P.speed = -1;
			strcpy(P.dst, fmt == FMT_MICE ? dest : "APZWVX");
			aprs_parse_info(info, n, &P);
			int tol = fmt == FMT_PLAIN ? 2 : fmt == FMT_COMPRESSED ? 2 : 17;
			CHECK(NEAR(P.lat, q.lat, tol) && NEAR(P.lon, q.lon, tol), "fmt %d pos %d: %d %d vs %d %d (%s)", fmt, k, P.lat, P.lon, q.lat, q.lon, info);
			CHECK(P.sym_c == '>' && P.sym_t == '/' && !strcmp(P.text, "WaveX"), "fmt %d sym/comment '%s'", fmt, P.text);
			if (q.speed > 0) CHECK(NEAR(P.course, q.course, fmt == FMT_COMPRESSED ? 4 : 1) && NEAR(P.speed, q.speed, q.speed / 10 + 2), "fmt %d course %d/%d speed %d/%d", fmt, P.course, q.course, P.speed, q.speed);
			else if (q.alt != APRS_NOALT && fmt != FMT_COMPRESSED) CHECK(NEAR(P.alt, q.alt, 1), "fmt %d alt %d/%d", fmt, P.alt, q.alt);
			if (fmt == FMT_MICE) CHECK(P.mice == q.mice, "Mic-E status %d/%d", P.mice, q.mice);
		}
	}
	aprs_pos_t q = { 3663412, -616045, -1, -1, 850, '/', '[', 1, 0, 0, "" };
	int n = aprs_info_pos(&q, FMT_COMPRESSED, info, sizeof info, 0);
	aprs_parse_info(info, n, &P);
	CHECK(NEAR(P.alt, 850, 3), "compressed altitude %d", P.alt);
	n = aprs_info_msg("ea7jrs-7", "Hola {test}", "A1", info, sizeof info);
	CHECK(!strcmp(info, ":EA7JRS-7 :Hola  test}{A1"), "message out '%s'", info);
	aprs_info_ack("EA7JRS-7", "A1", 0, info, sizeof info);
	CHECK(!strcmp(info, ":EA7JRS-7 :ackA1"), "ack out '%s'", info);
	n = aprs_info_pos(&(aprs_pos_t){ 3663412, -616045, 90, 50, APRS_NOALT, '/', '>', 1, 1, 0, "x" }, FMT_PLAIN, info, sizeof info, 0);
	CHECK(!strcmp(info, "=3638.04N/00609.62W>090/027!W77!x"), "plain out '%s'", info);
}

static void qsy(void)	// APRS QSY (FREQSPEC), with the APRS LoRa+ tracker's cases
{
	aprs_qsy_t q;
	CHECK(aprs_qsy(0, "146.940MHz T100 -060 R25k Club net", &q) && q.hz == 146940000 && q.tone == 1000 && !q.rtone && q.said_offset && q.offset == -600000 && q.range_km == 25 && !q.narrow, "full: %u %d %d %d", (unsigned)q.hz, q.tone, q.offset, q.range_km);
	CHECK(aprs_qsy(0, "145.600MHz", &q) && q.offset == -600000 && !q.said_offset && !q.tone, "R1 repeater, usual offset %d", q.offset);
	CHECK(aprs_qsy(0, "438.625MHz c088 -760", &q) && q.tone == 885 && q.rtone == 885 && q.narrow && q.offset == -7600000, "TSQL narrow: %d %d", q.tone, q.offset);
	CHECK(aprs_qsy(0, "145.500MHz Toff", &q) && q.said_offset && q.offset == 0 && !q.tone, "simplex, no tone");
	CHECK(aprs_qsy(0, "443.025MHz D023 +500", &q) && q.tone == (0x8000 | 023) && q.rtone == q.tone && q.offset == 5000000, "DCS 023: %04X", q.tone);
	CHECK(aprs_qsy(0, "147.120MHz T100", &q) && q.offset == 600000 && aprs_qsy(0, "439.100MHz", &q) && q.offset == -7600000, "usual offsets: 147.12 +, 439.1 -7.6");
	CHECK(aprs_qsy(0, "146.52 MHz", &q) && q.hz == 146520000 && !q.offset, "two decimals and a space");
	CHECK(aprs_qsy(0, "439.125 MHz", &q) && q.hz == 439125000 && q.offset == -7600000, "three decimals and a space");
	CHECK(aprs_qsy("146.94-R", "", &q) && q.hz == 146940000 && q.offset == -600000, "object name");
	CHECK(aprs_qsy("443.225NY", "443.225MHz C141 +500 R40m", &q) && q.hz == 443225000 && q.tone == 1413 && q.rtone == 1413 && q.offset == 5000000 && q.range_km == 64, "object that says it again: %d %d %d", q.tone, q.offset, q.range_km);
	CHECK(aprs_qsy(0, "145.662MHz 1750 R10m", &q) && q.burst && q.range_km == 16, "1750 burst, 10 miles");
	CHECK(!aprs_qsy(0, "Hello 145.600MHz", &q) && !aprs_qsy(0, "145.600", &q), "only at the start, with MHz");
	CHECK(aprs_qsy(0, "145.600MHz T099", &q) && !q.tone, "not a CTCSS tone: stops there");
}

static void bounds(void)
{
	char info[64];
	// review item 3: a max that cannot hold the 11-byte address block plus a
	// payload byte writes nothing past it.
	memset(info, 0xAA, sizeof info);
	CHECK(aprs_info_msg("EA7JRS-7", "hi", "A1", info, 11) == 0, "msg max 11 -> 0");
	CHECK((unsigned char)info[0] == 0xAA, "msg max 11 wrote nothing");
	memset(info, 0xAA, sizeof info);
	CHECK(aprs_info_msg("EA7JRS-7", "hi", "A1", info, 12) == 0, "msg max 12 -> 0");
	CHECK((unsigned char)info[0] == 0xAA, "msg max 12 wrote nothing");
	memset(info, 0xAA, sizeof info);
	CHECK(aprs_info_msg("EA7JRS-7", "hi", "A1", info, 19) == 0, "msg max 19 -> 0");
	CHECK((unsigned char)info[0] == 0xAA, "msg max 19 wrote nothing");
	memset(info, 0xAA, sizeof info);
	CHECK(aprs_info_msg("EA7JRS-7", "hi", "A1", info, 20) > 0, "msg max 20 ok");
	CHECK(!strncmp(info, ":EA7JRS-7 :", 11), "msg max 20 address block '%s'", info);
	memset(info, 0xAA, sizeof info);
	CHECK(aprs_info_ack("EA7JRS-7", "A1", 0, info, 12) == 0, "ack max 12 -> 0");
	CHECK((unsigned char)info[0] == 0xAA, "ack max 12 wrote nothing");
	memset(info, 0xAA, sizeof info);
	CHECK(aprs_info_ack("EA7JRS-7", "A1", 0, info, 20) > 0, "ack max 20 ok");
	memset(info, 0xAA, sizeof info);
	CHECK(aprs_info_status("hi", info, 7) == 0, "status max 7 -> 0");
	CHECK((unsigned char)info[0] == 0xAA, "status max 7 wrote nothing");
	CHECK(aprs_info_status("hi", info, 8) > 0, "status max 8 ok");
	memset(info, 0xAA, sizeof info);
	CHECK(aprs_info_pos(&(aprs_pos_t){ 3663412, -616045, 90, 50, APRS_NOALT, '/', '>', 1, 1, 0, "x" }, FMT_PLAIN, info, 63, 0) == 0, "pos max 63 -> 0");
	CHECK((unsigned char)info[0] == 0xAA, "pos max 63 wrote nothing");
}

static void nest(void)
{
	// sweep item 9 / review L1: a third-party packet nests once per '}', and past
	// APRS_THIRD_MAX the parse says AP_OTHER instead of reading a deeper level.
	char t[600];
	strcpy(t, "EA7JRS-9>APZWVX:");
	for (int i = 0; i < 3; i++) strcat(t, "}A>A:");
	strcat(t, "!3638.04N/00609.62W>090/027");
	parse(t);
	CHECK(P.type == AP_POS, "3 levels nest: %d", P.type);
	strcpy(t, "EA7JRS-9>APZWVX:");
	for (int i = 0; i < 4; i++) strcat(t, "}A>A:");
	strcat(t, "!3638.04N/00609.62W>090/027");
	parse(t);
	CHECK(P.type == AP_OTHER, "4 levels refused: %d", P.type);
	strcpy(t, "EA7JRS-9>APZWVX:");
	for (int i = 0; i < 50; i++) strcat(t, "}A>A:");
	strcat(t, "!3638.04N/00609.62W>090/027");
	parse(t);
	CHECK(P.type == AP_OTHER, "50 levels refused: %d", P.type);
}

void aprs_fmt_tests(int *checks, int *fails)
{
	C = checks; F = fails;
	reading();
	devices();
	writing();
	qsy();
	bounds();
	nest();
}
