// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32 APRS on the PC: what the radio does with what it hears (aprs.c), with the radio around it stubbed out:
// the digipeater, acks, messages and their retries, queries, the SmartBeaconing clock.
#include <stdio.h>
#include <string.h>
#include "../src/aprs.h"
#include "../src/ui.h"
#include "../src/rf.h"
#include "../src/gps.h"
#include "../src/settings.h"

// ---- the radio, stubbed: frames "sent" are kept as TNC2 text ----
radio_view_t rv; rf_status_t rf; saved_t saved;	// (gps and gps_good: the real gps.c)
static char sent[16][200]; static int nsent, busy, beacons;
static uint32_t aprs_hz = 144800000;
uint32_t radio_aprs_hz(void) { return aprs_hz; }
int radio_digital(void) { return 0; }
int radio_aprs_rx_busy(void) { return 0; }
int radio_rx_busy(void) { return 0; }					// 1.8: the beacon's retry asks the radio
int radio_aprs_raw(const uint8_t *f, int n)
{
	if (busy) return 0;
	if (nsent < 16) ax25_to_tnc2(f, n, sent[nsent++], 200);
	return 1;
}
const char *radio_beacon(void) { beacons++; aprs_beacon_now(); return "Beacon sent"; }
void port_kiss_ax25(const uint8_t *f, int n) { (void)f; (void)n; }
void c7_tone(uint32_t hz) { (void)hz; }
void c7_tone_freq(uint32_t hz) { (void)hz; }
uint32_t board_ticks(void) { return 0; }
void wd_feed(void) {}
#include "../src/flash.h"
uint8_t fl_a[4096], fl_b[4096]; static int fl_init;
static uint8_t *fl(uint32_t a) { if (!fl_init) { memset(fl_a, 0xFF, 4096); memset(fl_b, 0xFF, 4096); fl_init = 1; } return a == FLASH_APMSG ? fl_a : a == FLASH_APMSG2 ? fl_b : 0; }
int flash_read(uint32_t a, void *b, uint32_t n) { uint8_t *p = fl(a); if (p) memcpy(b, p, n); else memset(b, 0xFF, n); return 1; }
int flash_save(uint32_t a, const void *b, uint32_t n) { uint8_t *p = fl(a); if (p) { memset(p, 0xFF, 4096); memcpy(p, b, n); } return 1; }

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static void run(int ms) { for (int t = 0; t < ms; t += 10) aprs_tick(10); }
static int find(const char *s) { for (int i = 0; i < nsent; i++) if (strstr(sent[i], s)) return 1; return 0; }

int main(void)
{
	strcpy(saved.call, "EA7JRS"); saved.ssid = 9;
	rf.hz = aprs_hz; rv.hour = 12; rv.minute = 30;
	aprs_init();
	aprs_set_path(0);


	// the digipeater: off by default; fill-in WIDE1-1 when on (traced), each frame once
	aprs_inject("EA7AAA-7>APRS,WIDE1-1,WIDE2-1:!3630.00N/00600.00W>hi", RXK_AX25);
	run(3000);
	CHECK(nsent == 0, "digipeated with the digipeater off: %s", sent[0]);
	aprs_cfg.digi = 1;
	aprs_inject("EA7AAA-7>APRS,WIDE1-1,WIDE2-1:!3630.00N/00600.00W>hello", RXK_AX25);
	run(3000);
	CHECK(nsent == 1 && !strcmp(sent[0], "EA7AAA-7>APRS,EA7JRS-9,WIDE1*,WIDE2-1:!3630.00N/00600.00W>hello"), "fill-in: %s", sent[0]);
	aprs_inject("EA7AAA-7>APRS,EA7URC-3,WIDE1*,WIDE2-1:!3630.00N/00600.00W>hello", RXK_AX25);
	run(3000);
	CHECK(nsent == 1, "a copy repeated twice: %s", sent[1]);
	aprs_inject("EA7BBB>APRS,EA7URC-3*,WIDE2-1:!3630.00N/00600.00W>x", RXK_AX25);
	run(3000);
	CHECK(nsent == 1, "WIDE2-1 is for full digipeaters: %s", sent[1]);
	aprs_inject("EA7BBB>APRS,EA7JRS-9,WIDE2-1:>via me", RXK_AX25);
	run(3000);
	CHECK(nsent == 2 && !strcmp(sent[1], "EA7BBB>APRS,EA7JRS-9*,WIDE2-1:>via me"), "own call: %s", sent[1]);
	aprs_cfg.digi = 0;

	// a message to you: kept, acknowledged (every copy), shown once
	nsent = 0;
	aprs_inject("EA7CCC-5>APDR16,WIDE1-1::EA7JRS-9 :Hola Manuel{AB}", RXK_FX25);
	run(3000);
	CHECK(aprs_nmsgs == 1 && aprs_msgs[0].state == MS_GOT && !strcmp(aprs_msgs[0].text, "Hola Manuel") && aprs_msg_new() == 1, "message kept");
	CHECK(find("EA7JRS-9>APZWVX,WIDE1-1,WIDE2-1::EA7CCC-5 :ackAB"), "ack: %s", sent[0]);
	aprs_inject("EA7CCC-5>APDR16,WIDE1-1::EA7JRS-9 :Hola Manuel{AB}", RXK_AX25);
	run(3000);
	CHECK(aprs_nmsgs == 1 && nsent == 2, "the copy: acked again (%d), not kept twice (%d)", nsent, aprs_nmsgs);
	aprs_inject("EA7CCC-5>APDR16::EA7JRS-1 :not for me{1", RXK_AX25);
	run(3000);
	CHECK(aprs_nmsgs == 1 && nsent == 2, "someone else's message");

	// your message: sent, again after 30 s, stops on the ack; another one acknowledged by a reply-ack
	nsent = 0;
	CHECK(aprs_msg_send("ea7ccc-5", "Que tal"), "queued");
	run(2000);
	CHECK(nsent == 1 && strstr(sent[0], "::EA7CCC-5 :Que tal{"), "sent: %s", sent[0]);
	char id[6]; strcpy(id, aprs_msgs[aprs_nmsgs - 1].id);
	run(31000);
	CHECK(nsent == 2, "the second try: %d", nsent);
	char ack[80]; sprintf(ack, "EA7CCC-5>APDR16::EA7JRS-9 :ack%s", id);
	aprs_inject(ack, RXK_AX25);
	run(70000);
	CHECK(aprs_msgs[aprs_nmsgs - 1].state == MS_ACKED && nsent == 2, "acknowledged, no more tries (%d)", nsent);
	aprs_msg_send("EA7CCC-5", "Otra");
	run(2000);
	strcpy(id, aprs_msgs[aprs_nmsgs - 1].id);
	sprintf(ack, "EA7CCC-5>APDR16::EA7JRS-9 :Bien{CD}%s", id);
	aprs_inject(ack, RXK_AX25);
	run(2000);
	CHECK(aprs_msgs[aprs_nmsgs - 2].state == MS_ACKED, "reply-ack: %d", aprs_msgs[aprs_nmsgs - 2].state);
	// no ack at all: five tries, then "not delivered"
	nsent = 0;
	aprs_msg_send("EA7DDD", "Hello?");
	run(30000 + 60000 + 120000 + 240000 + 480000 + 5000);
	CHECK(nsent == 5 && aprs_msgs[aprs_nmsgs - 1].state == MS_FAILED, "five tries then failed: %d %d", nsent, aprs_msgs[aprs_nmsgs - 1].state);
	// to a group: once, no number, no ack asked
	nsent = 0; aprs_msg_send("ALL", "Net at 20z"); run(60000);
	CHECK(nsent == 1 && aprs_msgs[aprs_nmsgs - 1].state == MS_GROUP && !aprs_msgs[aprs_nmsgs - 1].id[0], "to ALL: once, %d", nsent);
	CHECK(aprs_group_addr("BLN1") && aprs_group_addr("BLN4WX   ") && aprs_group_addr("QST") && aprs_group_addr("CQ") && !aprs_group_addr("CQ1ABC") && !aprs_group_addr("EA7JRS"), "group addressees");
	// a message to ALL heard: shown as a bulletin, not acknowledged
	nsent = 0; aprs_inject("EA7EEE>APRS::ALL      :Net tonight{12", RXK_AX25); run(2000);
	CHECK(aprs_msgs[aprs_nmsgs - 1].state == MS_BULLETIN && nsent == 0, "to ALL heard: a bulletin, no ack (%d)", nsent);
	// -12, a one-way tracker: not one that takes messages
	aprs_inject("EA7FFF-12>APRS:=3630.00N/00600.00W>tracker", RXK_AX25); run(1000);
	{ int ok = 0; for (int i = 0; i < nstations; i++) if (!strcmp(stations[i].call, "EA7FFF-12")) ok = !(stations[i].flags & ST_MSG); CHECK(ok, "-12: no messages"); }
	// a busy channel: it waits
	nsent = 0; busy = 1;
	aprs_msg_send("EA7DDD", "Wait");
	run(5000);
	CHECK(nsent == 0, "busy");
	busy = 0; run(3000);
	CHECK(nsent == 1, "after the channel clears: %d", nsent);

	// queries: not answered until turned on in Setup (1.3), then each kind
	nsent = 0; beacons = 0; gps.fix = 1;
	aprs_inject("EA7EEE>APRS::EA7JRS-9 :?APRSP", RXK_AX25);
	aprs_inject("EA7EEE>APRS:?APRS?", RXK_AX25);
	run(70000);
	CHECK(!find("::EA7EEE") && beacons == 0, "queries off: no answer and no beacon (%d beacons)", beacons);	// (the message above is still being tried)
	nsent = 0;
	gps.fix = 0; aprs_cfg.queries = 1;
	aprs_inject("EA7EEE>APRS::EA7JRS-9 :?APRSD", RXK_AX25);
	run(3000);
	CHECK(find("::EA7EEE   :Directs=") && find("EA7CCC-5"), "?APRSD: %s", sent[0]);
	aprs_inject("EA7EEE>APRS,EA7URC-3*::EA7JRS-9 :?APRST", RXK_AX25);
	run(3000);
	CHECK(find(":EA7EEE>APRS,EA7URC-3*"), "?APRST: %s", nsent > 1 ? sent[1] : "");
	gps.fix = 1;
	aprs_inject("EA7EEE>APRS::EA7JRS-9 :?APRSP", RXK_AX25);
	run(12000);
	CHECK(beacons == 1, "?APRSP: a beacon (%d)", beacons);
	aprs_inject("EA7EEE>APRS::EA7JRS-9 :?APRSS", RXK_AX25);
	run(3000);
	CHECK(find(":>WaveX DM-32 APRS"), "?APRSS: the status");

	// your own beacon heard through a digipeater
	aprs_inject("EA7JRS-9>APZWVX,EA7URC-3*,WIDE2-1:=3630.00N/00600.00W>x", RXK_AX25);
	CHECK(!strcmp(aprs_digi_by, "EA7URC-3"), "digi by '%s'", aprs_digi_by);
	// stations: objects, emergencies
	aprs_inject("EA7FFF>APRS:;EOC      *101830z3631.00N/00601.00Wo Ops", RXK_AX25);
	aprs_inject("EA7GGG>T2SP0W:`c0ol!O[/>", RXK_IL2P);
	int obj = 0, kinds = 0;
	for (int i = 0; i < nstations; i++) { if (!strcmp(stations[i].call, "EOC") && stations[i].flags & ST_OBJ) obj = 1; if (!strcmp(stations[i].call, "EA7GGG") && stations[i].kind == RXK_IL2P) kinds = 1; }
	CHECK(obj && kinds, "object %d, IL2P kind %d", obj, kinds);

	// an emergency: said once, again only after a report without it
	char ec[10];
	aprs_emerg_new(ec);
	aprs_inject("EA7HHH-9>APRS:!3632.00N/00602.00W>EMERGENCY accident", RXK_AX25);
	CHECK(aprs_emerg_new(ec) && !strcmp(ec, "EA7HHH-9"), "emergency alert");
	aprs_inject("EA7HHH-9>APRS:!3632.00N/00602.00W>EMERGENCY accident 2", RXK_AX25);
	CHECK(!aprs_emerg_new(ec), "the same emergency again: no new alert");
	aprs_inject("EA7HHH-9>APRS:!3632.00N/00602.00W>all fine", RXK_AX25);
	aprs_inject("EA7HHH-9>T2SP0W:`c0ol!O[/>", RXK_AX25);
	CHECK(!aprs_emerg_new(ec), "Mic-E off duty is no emergency");
	aprs_inject("EA7HHH-9>363200:`c0ol!O[/>", RXK_AX25);
	CHECK(aprs_emerg_new(ec), "Mic-E Emergency after it was over: a new alert");
	aprs_inject("EA7III>APRS:!3632.00N/00602.00W_090/010g015t068h55b10132", RXK_AX25);
	aprs_inject("EA7KKK>APRS:!3632.00N/00602.00W#PHG5132 digi", RXK_AX25);
	{ int w = 0, r = 0; for (int i = 0; i < nstations; i++) { if (!strcmp(stations[i].call, "EA7III") && stations[i].wx_dir == 90 && stations[i].wx_wind == 16) w = 1; if (!strcmp(stations[i].call, "EA7KKK") && stations[i].phg_km == 13) r = 1; }
	  CHECK(w && r, "wind %d, PHG range %d", w, r); }

	// SmartBeaconing: standing still, nothing for 30 min after the first; at 100 km/h every 90 s; a 90 degree turn at once
	beacons = 0; saved.beacon = 5; aprs_cfg.sb = 0; gps.fix = 1; gps.speed_kmh10 = 0;
	run(5000);
	CHECK(beacons == 1, "the first fix: a beacon (%d)", beacons);
	run(600000);
	CHECK(beacons == 1, "standing still: no more (%d)", beacons);
	gps.speed_kmh10 = 1000; gps.course10 = 900;
	run(1300000);
	int b0 = beacons;
	run(91000);
	CHECK(beacons - b0 == 1, "100 km/h: one every 90 s (%d)", beacons - b0);
	run(20000); b0 = beacons;
	gps.course10 = 1800;
	run(1000);
	CHECK(beacons - b0 == 1, "a turn: at once (%d)", beacons - b0);
	saved.beacon = 0;

	// 1.8 (#220): the new beacon times, 2 min to 60 min (the old table stopped at 30 min)
	{ int b; gps.speed_kmh10 = 0;
	  saved.beacon = 7; b = beacons; run(121000); CHECK(beacons - b == 1, "a 2 min beacon: %d in 121 s", beacons - b);
	  saved.beacon = 13; b = beacons; run(61000); CHECK(beacons - b == 0, "a 60 min beacon: %d in 61 s", beacons - b); }
	{ extern uint32_t aprs_test_beacon_every(int); static const uint32_t want[] = { 0, 300, 600, 1800, 120, 120, 120, 180, 900, 1200, 3600 };
	  int modes[] = { 0, 1, 2, 3, 7, 8, 9, 10, 11, 12, 13 };
	  for (int i = 0; i < 11; i++) CHECK(aprs_test_beacon_every(modes[i]) == want[i] * 1000u, "beacon mode %d: %u s", modes[i], (unsigned)(aprs_test_beacon_every(modes[i]) / 1000));
	  CHECK(aprs_test_beacon_every(14) == 0 && aprs_test_beacon_every(255) == 0, "an unknown beacon index is Off"); }
	saved.beacon = 0;

	// messages are kept: what was saved comes back, and one still waiting for its ack comes back as not delivered
	{
		extern uint8_t fl_a[4096], fl_b[4096];
		aprs_msg_send("EA7ZZZ", "keep me");
		int n0 = aprs_nmsgs;
		run(20000);
		CHECK(fl_a[0] != 0xFF || fl_b[0] != 0xFF, "messages written to flash");
		aprs_init();
		CHECK(aprs_nmsgs == n0 && !strcmp(aprs_msgs[n0 - 1].text, "keep me") && aprs_msgs[n0 - 1].state == MS_FAILED, "messages read back: %d of %d, state %d", aprs_nmsgs, n0, aprs_msgs[n0 - 1].state);
		aprs_cfg.digi = 0; aprs_set_path(0);
	}
	// your own emergency: Mic-E Emergency beacons every minute, whatever the beacon setting
	nsent = 0; beacons = 0; saved.beacon = 0; gps.fix = 1; gps.lat_e5 = 3650000; gps.lon_e5 = -600000; gps.speed_kmh10 = 0;
	aprs_emergency(1);
	run(125000);
	CHECK(beacons == 3 && aprs_emergency_on(), "emergency beacons: %d in 2 min", beacons);
	{ aprs_pkt_t q; uint8_t fr[200]; int fn = aprs_beacon_frame(fr, sizeof fr);
	  CHECK(fn && aprs_parse(fr, fn, &q) && q.type == AP_MICE && q.mice == MICE_EMERG && q.emergency && !strcmp(q.text, "EMERGENCY") && q.lat > 3649900 && q.lat < 3650100, "the emergency frame: type %d status %d '%s'", q.type, q.mice, q.text); }
	aprs_emergency(0); 
	{ int b1 = beacons; run(130000); CHECK(beacons == b1, "stopped: no more (%d)", beacons - b1); }


	// by satellite: on 145.825 MHz the path is ARISS, whatever the path chosen; back on 144.800 it is the chosen one
	aprs_hz = 145825000; nsent = 0;
	CHECK(aprs_msg_send("EA7CCC-5", "via the ISS"), "queued for the satellite");
	run(2000);
	CHECK(nsent >= 1 && strstr(sent[0], ",ARISS,WIDE2-1:") && !strstr(sent[0], "WIDE1"), "by satellite: %s", sent[0]);
	aprs_set_path(4); nsent = 0;
	CHECK(aprs_msg_send("EA7CCC-5", "no path"), "queued"); run(2000);
	CHECK(nsent >= 1 && strstr(sent[0], ",ARISS,WIDE2-1:"), "by satellite with the path set to None: %s", sent[0]);
	aprs_hz = 144800000; aprs_set_path(0); nsent = 0;
	CHECK(aprs_msg_send("EA7CCC-5", "on the ground"), "queued"); run(2000);
	CHECK(nsent >= 1 && strstr(sent[0], "WIDE1-1,WIDE2-1:") && !strstr(sent[0], "ARISS"), "on the ground: %s", sent[0]);

	// the group watch: IN when heard, OUT after the time set, and not before that time has passed since power on
	strcpy(saved.call, "EA7JRS"); saved.ssid = 9; gps.fix = 1; gps.lat_e5 = 3653000; gps.lon_e5 = -629000;
	memset(aprs_cfg.team, 0, sizeof aprs_cfg.team); aprs_cfg.team_out = 1; aprs_cfg.team_km = 0; aprs_cfg.team_poll = 0;	// OUT after 5 min
	CHECK(aprs_team_toggle("EA7TTA-9") == 1 && aprs_team_toggle("EA7TTB") == 2 && aprs_team_slot("EA7TTB-7") == 1 && aprs_team_slot("EA7TTBX") < 0, "members; one with any SSID");
	char ev[10];
	aprs_inject("EA7TTA-9>APRS:!3632.00N/00617.00W>hello", 0);
	for (int i = 0; i < 20; i++) aprs_tick(100);
	CHECK(aprs_team_event(ev) == TEAM_IN && !strcmp(ev, "EA7TTA-9") && aprs_team[0].state == TEAM_IN, "a member comes in range");
	CHECK(aprs_team[1].state != TEAM_IN && !aprs_team_event(ev), "the other, never heard: no alert");
	for (int i = 0; i < 301; i++) aprs_tick(1000);
	CHECK(aprs_team_event(ev) == TEAM_OUT && !strcmp(ev, "EA7TTA-9") && aprs_team[0].state == TEAM_OUT, "out of range after 5 min");
	CHECK(aprs_team[1].state == TEAM_OUT && !aprs_team_event(ev), "never heard: OUT, with no alert");
	aprs_inject("EA7TTB-7>APRS:!3632.00N/00617.00W>hi", 0);
	for (int i = 0; i < 20; i++) aprs_tick(100);
	CHECK(aprs_team_event(ev) == TEAM_IN && !strcmp(ev, "EA7TTB"), "the one with any SSID, in");
	// too far counts as OUT
	aprs_cfg.team_km = 1;		// 5 km
	aprs_inject("EA7TTB-7>APRS:!3700.00N/00617.00W>far", 0);
	for (int i = 0; i < 20; i++) aprs_tick(100);
	CHECK(aprs_team_event(ev) == TEAM_OUT && aprs_team[1].state == TEAM_OUT, "heard, but 50 km away with 5 km set");
	aprs_cfg.team_km = 0;
	// ping: answered only with Answer queries on (as ?APRS?: nobody else makes the radio transmit until chosen)
	aprs_cfg.queries = 0; nsent = 0;
	aprs_inject("EA7TTA-9>APRS::EA7JRS-9 :ping{7", 0);
	for (int i = 0; i < 100; i++) aprs_tick(100);
	{ int pong = 0; for (int i = 0; i < nsent; i++) if (strstr(sent[i], "pong")) pong = 1; CHECK(!pong, "ping not answered with Answer queries off"); }
	aprs_cfg.queries = 1; nsent = 0;
	aprs_inject("EA7TTA-9>APRS::EA7JRS-9 :ping{8", 0);
	for (int i = 0; i < 100 && !strstr(sent[nsent ? nsent - 1 : 0], "pong"); i++) aprs_tick(100);
	{ int pong = 0; for (int i = 0; i < nsent; i++) if (strstr(sent[i], ":EA7TTA-9 :pong, 73!")) pong = 1; CHECK(pong, "ping answered with pong (%d frames)", nsent); }
	aprs_cfg.queries = 0;
	// 1.5: "EAI <code>" by message is left out: another station never starts this radio's emergency
	aprs_emergency(0); nsent = 0;
	aprs_inject("EA7TTA-9>APRS::EA7JRS-9 :EAI MAYDAY7{9", 0);
	for (int i = 0; i < 100; i++) aprs_tick(100);
	CHECK(!aprs_emergency_on(), "EAI by message from a member: nothing");
	{ int eai = 0; for (int i = 0; i < nsent; i++) if (strstr(sent[i], ":EA7TTA-9 :EAI")) eai = 1; CHECK(!eai, "and no answer"); }
	aprs_emergency_for(1, "");
	CHECK(aprs_emergency_on() && aprs_emergency_left_s() == 60, "a timed emergency (man down)");
	for (int i = 0; i < 61; i++) aprs_tick(1000);
	CHECK(!aprs_emergency_on(), "a timed emergency ends by itself");

	// 1.8 (#222): a weather station's gust and rain kept for its card; (#221) 9 drops a station from the list
	while (nstations > 0) aprs_station_del(0);	// start clean (and dropping works)
	CHECK(nstations == 0, "the heard list emptied: %d left", nstations);
	aprs_inject("EA7WX>APRS:!4903.50N/07201.75W_220/004g005t077r012h50b09900", 0);
	for (int i = 0; i < 20; i++) aprs_tick(100);
	CHECK(nstations == 1 && !strcmp(stations[0].call, "EA7WX") && stations[0].wx_wind == 6 && stations[0].wx_gust == 8 &&
	      stations[0].wx_rain == 30 && stations[0].wx_temp == 250, "weather gust and rain: wind %u gust %u rain %u",
	      stations[0].wx_wind, stations[0].wx_gust, stations[0].wx_rain);
	aprs_inject("EA7WY>APRS:!4903.50N/07201.75W>hi", 0);
	for (int i = 0; i < 20; i++) aprs_tick(100);
	CHECK(nstations == 2 && !strcmp(stations[0].call, "EA7WY"), "a new station at the top: %s", nstations ? stations[0].call : "-");
	aprs_station_del(0);
	CHECK(nstations == 1 && !strcmp(stations[0].call, "EA7WX"), "station dropped: %d left, top %s", nstations, stations[0].call);
	printf("%d checks, %d failed\n", checks, fails);
	return fails != 0;
}
