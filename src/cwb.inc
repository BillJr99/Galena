// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: a CW beacon, as the one of the APRS LoRa+ tracker (EA7JRS), and a fox for hunts. The second page of the
// Morse app (Down). On this radio CW is a 700 Hz tone on FM (MCW), on the channel or VFO frequency you are on.
//  - Beacon: a text every so many minutes, with the tracker's fields: {CALL} your callsign, {LOC} the 6-character
//    locator from the GPS, {VBAT} the battery in volts. "VVV DE EA7JRS IM76HR" is what the tracker's CW listening and
//    the rotor read. After the text, if chosen, one-second dashes at stepped power (high, mid, low), as the tracker's
//    "beaconDashes" and the IBP beacons do: whoever hears it knows the margin by how many dashes get through.
//  - Fox: MOE, MOI, MOS, MOH or MO5 for its minute of every five (by the clock), ended with your callsign; MO is the
//    homing beacon, sent every so many minutes.
// It waits for a quiet channel, only sends from the home screen or the Morse app, and any key stops it.
// A fourth mode is ARTS (further down). 1.5: kept in saved.x[41..42] (x[4..8] are the P25 scan systems): x[41] the
// mode (2 bits), interval (3) and text (3); x[42] the dashes (2), the fox (3) and the ARTS interval (2) (ui.c xbits).
// Included by ui.c.

#define CWB_MODE  ((int)xbits(41, 0, 2))	// 0 off, 1 beacon, 2 fox, 3 ARTS
#define CWB_EVERY ((int)xbits(41, 2, 3))	// index into cwb_min
#define CWB_TEXT  ((int)xbits(41, 5, 3))	// 0..4 the texts below, 5 the one typed in the Morse app
#define CWB_DASH  ((int)xbits(42, 0, 2))	// 0 none, 2 high + low, 3 high + mid + low
#define CWB_FOX   ((int)(xbits(42, 2, 3) % 6))	// 0 MO (homing), 1..5 MOE MOI MOS MOH MO5
static const uint8_t cwb_min[8] = { 1, 2, 3, 5, 10, 15, 30, 60 };
static const char *const cwb_preset[5] = { "VVV DE {CALL} {LOC}", "DE {CALL}/B {LOC} V{VBAT}", "CQ CQ DE {CALL} {CALL} K", "TEST DE {CALL}", "QRZ DE {CALL} K" };
static const char *const cwb_fox[6] = { "MO", "MOE", "MOI", "MOS", "MOH", "MO5" };
static uint8_t cwb_row, cwb_last_min = 255;
static uint32_t cwb_since = 0xFFFFFFFFu, cwb_quiet, cwb_el;
static const char *cwb_note = "";

static const char *cwb_code(char c)
{
	if (c >= 'a' && c <= 'z') c = (char)(c - 32);
	if (c >= 'A' && c <= 'Z') return mo_code[c - 'A'];
	if (c >= '0' && c <= '9') return mo_code[26 + c - '0'];
	switch (c) { case '/': return "-..-."; case '.': return ".-.-.-"; case ',': return "--..--"; case '?': return "..--..";
		case '=': return "-...-"; case '-': return "-....-"; case '+': return ".-.-."; }
	return 0;
}
static void cwb_expand(char *out, int max, const char *in)	// {CALL} {LOC} {VBAT}, as the tracker
{
	int n = 0;
	for (; *in && n < max - 1; in++) {
		if (*in != '{') { out[n++] = *in; continue; }
		char f[12]; f[0] = 0;
		if (!memcmp(in, "{CALL}", 6)) { int k = 0; while (saved.call[k] && k < 8) { f[k] = saved.call[k]; k++; } f[k] = 0; in += 5; }
		else if (!memcmp(in, "{LOC}", 5)) { if (gps.fix) {		// Maidenhead, 6 characters
			uint32_t lo = (uint32_t)(gps.lon_e5 + 18000000), la = (uint32_t)(gps.lat_e5 + 9000000);
			f[0] = (char)('A' + lo / 2000000); f[1] = (char)('A' + la / 1000000); f[2] = (char)('0' + lo % 2000000 / 200000); f[3] = (char)('0' + la % 1000000 / 100000);
			f[4] = (char)('A' + lo % 200000 * 24 / 200000); f[5] = (char)('A' + la % 100000 * 24 / 100000); f[6] = 0;
		} in += 4; }
		else if (!memcmp(in, "{VBAT}", 6)) { if (rv.battery_mv) { char *p = put_u(f, rv.battery_mv / 1000u, 1, ' '); *p++ = '.'; *put_u(p, rv.battery_mv % 1000u / 100u, 1, '0') = 0; } in += 5; }
		else { out[n++] = *in; continue; }
		for (int k = 0; f[k] && n < max - 1; k++) out[n++] = f[k];
	}
	while (n && out[n - 1] == ' ') n--;		// (a field with nothing to say leaves no gap at the end)
	out[n] = 0;
}
static const char *cwb_text(void) { return CWB_TEXT < 5 ? cwb_preset[CWB_TEXT] : mo_n ? mo_txt : cwb_preset[0]; }
static int cwb_wait(uint32_t ms)		// 0: a key was pressed (stop)
{
	// (1.5: the watchdog fed meanwhile: a beacon text or the fox's minute is far longer than its 4 s, Settings > Watchdog)
	while (ms) { uint32_t d = ms > 10 ? 10 : ms; delay_ms(d); wd_feed(); ms -= d; cwb_el += d; if (keys_scan() != K_NONE) return 0; }
	return 1;
}
static int cwb_key(const char *s)		// the text as tone on the air (the radio already transmitting)
{
	uint32_t dot = 1200 / (uint32_t)mo_wpm;
	for (; *s; s++) {
		if (*s == ' ') { if (!cwb_wait(dot * 4)) return 0; continue; }	// (with the 3 after the letter: 7)
		const char *c = cwb_code(*s);
		if (!c) continue;
		for (; *c; c++) {
			c7_tone(700);
			int ok = cwb_wait(*c == '-' ? dot * 3 : dot);
			c7_tone(0);
			if (!ok || !cwb_wait(dot)) return 0;
		}
		if (!cwb_wait(dot * 2)) return 0;
	}
	return 1;
}
static void cwb_send(void)			// one beacon (or the fox's minute), now
{
	char t[72];
	int fox = CWB_MODE == 2, ok;
	if (!saved.call[0]) { cwb_note = "Set your callsign first"; return; }
	if (radio_digital()) { cwb_note = "Needs an FM channel"; return; }	// WaveX 1.8 (c245d15) test10: it keyed up the DMR talk group
	while (keys_scan() != K_NONE) delay_ms(10);	// (the key that asked for it)
	if (!radio_ham_tx()) { static const char *const n[4] = { "Ham bands only", "Not a ham band in Region 1", "Not a ham band in Region 2", "Not a ham band in Region 3" }; cwb_note = n[radio_region() & 3]; return; }	// (a CW beacon is for the ham bands of the region only)
	if (!radio_ptt(1)) { cwb_note = radio_tx_why(); return; }
	cwb_el = 0;
	ok = cwb_wait(300);
	if (fox && CWB_FOX) {				// its minute: the letters over and over, then who it is
		while (ok && cwb_el < 50000) ok = cwb_key(cwb_fox[CWB_FOX]) && cwb_wait(1200u / (uint32_t)mo_wpm * 7);
		if (ok) { cwb_expand(t, sizeof t, "DE {CALL}"); ok = cwb_key(t); }
	} else {
		cwb_expand(t, sizeof t, fox ? "MO MO MO DE {CALL}" : cwb_text());
		ok = cwb_key(t);
		for (int i = 0; ok && !fox && i < CWB_DASH; i++) {	// dashes at stepped power: high, (mid,) low
			radio_ptt(0);
			radio_set_power(CWB_DASH == 2 ? (i ? 0 : 2) : 2 - i);
			ok = cwb_wait(150) && radio_ptt(1) && cwb_wait(250);
			if (ok) { c7_tone(700); ok = cwb_wait(1000); c7_tone(0); }
		}
		radio_set_power(settings[SET_POWER].v);
	}
	if (ok) cwb_wait(200);
	c7_tone(0);
	radio_ptt(0);
	cwb_note = ok ? "Sent" : "Stopped by a key";
	while (keys_scan() != K_NONE) delay_ms(10);
}
static void cwb_draw(int full);
// ---- ARTS, as Yaesu's (Auto Range Transponder System): both radios on the same DCS code; each sends about a second
// of carrier with the code every 25 s (15 or 30 can be set); hearing the other's is IN RANGE, four polls with nothing
// is OUT OF RANGE; the callsign in Morse every 10 minutes. The code is the channel's or the VFO's DCS (both ways).
// Which way up this radio sends DCS against a Yaesu has to be tried with one: if they do not hear each other, the other
// name of the code will do (023 on one is 047 on the other).
#define ARTS_EVERY ((int)xbits(42, 5, 2))	// index into arts_s
static const uint8_t arts_s[3] = { 25, 15, 30 };
static uint8_t arts_in, arts_any; static uint32_t arts_poll_ms, arts_heard_ms, arts_id_ms;
static void aprs_note_banner(const char *head, const char *text, color_t bg, int chimes);	// (aprs_ui.inc)
static int arts_dcs(void) { return (radio_tx_tone() & 0x8000) && radio_tone() == radio_tx_tone(); }
static void arts_poll(void)
{
	if (radio_digital()) { cwb_note = "Needs an FM channel"; return; }	// WaveX 1.8 (c245d15) test10 (as the beacon)
	while (keys_scan() != K_NONE) delay_ms(10);
	if (!radio_ham_tx()) { cwb_note = "Ham bands only"; return; }	// (as the beacon: #44's check)
	if (!radio_ptt(1)) { cwb_note = radio_tx_why(); return; }
	if (arts_id_ms >= 600000 && saved.call[0]) {	// who it is, every 10 minutes
		char t[24]; arts_id_ms = 0;
		cwb_expand(t, sizeof t, "DE {CALL}");
		if (cwb_wait(300)) cwb_key(t);
		c7_tone(0);
	} else cwb_wait(1000);
	radio_ptt(0);
	cwb_note = "";
}
static void arts_tick(uint32_t ms, int here)
{
	uint32_t every = (uint32_t)arts_s[ARTS_EVERY % 3] * 1000u;
	if (arts_id_ms < 600000) arts_id_ms += ms;
	if (arts_heard_ms < 0xFFFFFF) arts_heard_ms += ms;
	if (!arts_dcs()) { cwb_note = "Set a DCS code first (both ways)"; return; }
	if (rv.rx) {				// the squelch opens only with the code: the other station
		arts_heard_ms = 0;
		if (!arts_in) { arts_in = 1; arts_any = 1; aprs_note_banner("ARTS", "IN RANGE", RGB(0x1E, 0x8E, 0x3E), 1); }
	} else if (arts_in && arts_heard_ms > 4 * every + 5000) { arts_in = 0; aprs_note_banner("ARTS", "OUT OF RANGE", C_ORANGE, 3); }
	if ((arts_poll_ms += ms) < every || !here || rv.rx || rv.tx) return;
	arts_poll_ms = 0;
	arts_poll();
}
static void cwb_tick(uint32_t ms)
{
	if (rv.rx || rv.tx) cwb_quiet = 0; else if (cwb_quiet < 60000) cwb_quiet += ms;
	{ static uint8_t told; if (!told && screen == S_HOME) { told = 1; if (CWB_MODE) toast(CWB_MODE == 3 ? "ARTS is on (Morse app)" : CWB_MODE == 2 ? "Fox is on (Morse app)" : "CW beacon is on (Morse app)"); } }	// 1.5: it sends by itself
	if (CWB_MODE == 3) { arts_tick(ms, screen == S_HOME || (screen == S_APP && app_id == A_MORSE)); return; }
	if (!CWB_MODE) { cwb_since = 0xFFFFFFFFu; return; }
	uint32_t every = (uint32_t)cwb_min[CWB_EVERY & 7] * 60000u;
	if (cwb_since == 0xFFFFFFFFu) cwb_since = every > 10000 ? every - 10000 : 0;	// the first one 10 s after it is turned on
	else if (cwb_since < every) cwb_since += ms;
	int here = screen == S_HOME || (screen == S_APP && app_id == A_MORSE);
	int due;
	if (CWB_MODE == 2 && CWB_FOX) {		// its minute of every five, once
		due = rv.minute % 5 == CWB_FOX - 1 && rv.minute != cwb_last_min;
		if (due && here && cwb_quiet >= 500) cwb_last_min = rv.minute;
	} else due = cwb_since >= every;
	if (!due || !here || cwb_quiet < (CWB_MODE == 2 && CWB_FOX ? 500u : 2000u)) return;	// (a busy channel: it waits)
	if (!radio_duty_ok()) { cwb_note = radio_tx_why(); return; }	// 1.5 (PR #86): 50 % of 6 minutes used: it waits
	cwb_since = 0;
	cwb_send();
	if (screen == S_APP && app_id == A_MORSE && mo_page) cwb_draw(0);
}
static void cwb_draw(int full)
{
	char t[72], *p;
	static const char *const lab[5] = { "Mode", "Every", "Text", "Speed", "Dashes" };
	if (full) {
		app_title("CW beacon");
		gfx_round(CARD_X, 52, CARD_W, 104, 14, C_CARD, C_BG);
		gfx_round(CARD_X, 162, CARD_W, 84, 14, C_CARD, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 254, "Up Dn: row   OK P1 P2: change", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, "#: send now   any key stops it", C_DIM, C_BG);
	}
	int fox = CWB_MODE == 2, arts = CWB_MODE == 3;
	for (int i = 0; i < 5; i++) {
		int y = 56 + i * 19;
		int sel = i == cwb_row; color_t bg = sel ? (SEL_ON ? C_SELBG : C_GROUP) : C_CARD;
		gfx_fill(12, y, 198, 19, bg);
		gfx_text(&f_small, 16, y, i == 1 && fox ? "Fox" : lab[i], SEL_TX(C_DIM, sel), bg);
		p = t;
		if (i == 0) put_s(p, CWB_MODE == 1 ? "Beacon" : fox ? "Fox (ARDF)" : arts ? "ARTS (Yaesu)" : "Off");
		else if (arts) { if (i == 1) { p = put_u(p, arts_s[ARTS_EVERY % 3], 1, ' '); put_s(p, " s"); } else put_s(p, "--"); }
		else if (i == 1 && fox) { p = put_s(p, cwb_fox[CWB_FOX]); if (CWB_FOX) { p = put_s(p, "  min "); p = put_u(p, (uint32_t)CWB_FOX, 1, ' '); put_s(p, " of 5"); } else { p = put_s(p, "  "); p = put_u(p, cwb_min[CWB_EVERY & 7], 1, ' '); put_s(p, " min"); } }
		else if (i == 1) { p = put_u(p, cwb_min[CWB_EVERY & 7], 1, ' '); put_s(p, " min"); }
		else if (i == 2) { if (fox) put_s(p, "--"); else if (CWB_TEXT < 5) { p = put_s(p, "Text "); *put_u(p, (uint32_t)CWB_TEXT + 1, 1, ' ') = 0; } else put_s(p, "Typed in Morse"); }
		else if (i == 3) { p = put_u(p, (uint32_t)mo_wpm, 1, ' '); put_s(p, " wpm"); }
		else put_s(p, fox ? "--" : CWB_DASH == 2 ? "High Low" : CWB_DASH == 3 ? "High Mid Low" : "Off");
		gfx_text_r(&f_small, 204, y, t, SEL_TX(i == 0 && CWB_MODE ? C_GREEN : C_TEXT, sel), bg);
	}
	// what goes out, and when
	gfx_fill(12, 166, 198, 76, C_CARD);
	if (arts) {
		uint16_t d = radio_tx_tone();
		gfx_text(&f_med, 16, 170, arts_in ? "IN RANGE" : "OUT OF RANGE", arts_in ? C_GREEN : C_ORANGE, C_CARD);
		if (arts_dcs()) {
			p = put_s(t, "DCS "); *p++ = (char)('0' + ((d >> 6) & 7)); *p++ = (char)('0' + ((d >> 3) & 7)); *p++ = (char)('0' + (d & 7)); *p++ = d & 0x4000 ? 'I' : 'N';
			if (arts_any) { p = put_s(p, "  heard "); p = put_u(p, arts_heard_ms / 1000u, 1, ' '); p = put_s(p, " s ago"); }
			*p = 0;
			gfx_text(&f_small, 16, 204, t, C_TEXT, C_CARD);
		}
		else gfx_text(&f_small, 16, 204, "Set a DCS code first", C_ORANGE, C_CARD);
		if (cwb_note[0] && arts_dcs()) gfx_text(&f_tiny, 16, 226, cwb_note, C_ORANGE, C_CARD);
		return;
	}
	if (fox && CWB_FOX) { p = put_s(t, cwb_fox[CWB_FOX]); p = put_s(p, " "); p = put_s(p, cwb_fox[CWB_FOX]); p = put_s(p, " ... "); cwb_expand(p, 24, "DE {CALL}"); }
	else cwb_expand(t, sizeof t, fox ? "MO MO MO DE {CALL}" : cwb_text());
	{	// on two lines, broken at a space
		int n = (int)strlen(t), cut = n;
		if (n > 21) { cut = 21; while (cut > 8 && t[cut] != ' ') cut--; }
		char c = t[cut]; t[cut] = 0;
		gfx_text(&f_small, 16, 168, t, C_YELLOW, C_CARD);
		t[cut] = c;
		if (cut < n) text_fit(&f_small, 16, 186, t + cut + (c == ' '), C_YELLOW, C_CARD, 206);
	}
	p = t;
	if (!saved.call[0]) put_s(p, "Set your callsign first");
	else if (!CWB_MODE) put_s(p, cwb_note[0] ? cwb_note : "Off");
	else if (fox && CWB_FOX) { p = put_s(p, "Minutes "); p = put_u(p, (uint32_t)CWB_FOX - 1, 1, ' '); p = put_s(p, ", "); p = put_u(p, (uint32_t)CWB_FOX + 4, 1, ' '); p = put_s(p, ", "); p = put_u(p, (uint32_t)CWB_FOX + 9, 1, ' '); put_s(p, " ..."); }
	else {
		uint32_t every = (uint32_t)cwb_min[CWB_EVERY & 7] * 60000u, left = cwb_since == 0xFFFFFFFFu ? 10 : cwb_since >= every ? 0 : (every - cwb_since) / 1000u;
		if (!left) put_s(p, "Waiting: channel busy");
		else { p = put_s(p, "Next in "); p = put_u(p, left / 60, 1, ' '); *p++ = ':'; *put_u(p, left % 60, 2, '0') = 0; }
	}
	gfx_text(&f_small, 16, 208, t, CWB_MODE ? C_TEXT : C_DIM, C_CARD);
	if (cwb_note[0] && CWB_MODE) gfx_text(&f_tiny, 16, 228, cwb_note, C_DIM, C_CARD);
}
static void cwb_key_in(int k)
{
	if (k == K_UP) { if (cwb_row) cwb_row--; else { mo_page = 0; morse_draw(1); return; } }
	else if (k == K_DOWN) { if (cwb_row < 4) cwb_row++; }
	else if (k == K_HASH && CWB_MODE == 3) { if (arts_dcs()) { arts_poll_ms = 0; arts_poll(); } cwb_draw(1); return; }
	else if (k == K_HASH) { cwb_note = ""; cwb_send(); cwb_since = 0; cwb_draw(1); return; }
	else if (k == K_OK || k == K_P1 || k == K_P2) {
		int d = k == K_P1 ? -1 : 1, fox = CWB_MODE == 2;
		if (cwb_row == 0) { xbits_set(41, 0, 2, (CWB_MODE + 4 + d) % 4); cwb_since = 0xFFFFFFFFu; cwb_last_min = 255; cwb_note = ""; arts_in = 0; arts_any = 0; arts_poll_ms = 0xFFFFFF; arts_id_ms = 600000; }
		else if (CWB_MODE == 3) { if (cwb_row == 1) xbits_set(42, 5, 2, (ARTS_EVERY % 3 + 3 + d) % 3); }
		else if (cwb_row == 1 && fox && k == K_OK) xbits_set(42, 2, 3, (CWB_FOX + 1) % 6);	// OK: the fox; P1 P2: MO's minutes
		else if (cwb_row == 1) { xbits_set(41, 2, 3, ((CWB_EVERY & 7) + 8 + d) % 8); cwb_since = 0xFFFFFFFFu; }
		else if (cwb_row == 2 && !fox) xbits_set(41, 5, 3, (CWB_TEXT + 6 + d) % 6);
		else if (cwb_row == 3) mo_wpm = mo_wpm + d < 5 ? 5 : mo_wpm + d > 30 ? 30 : mo_wpm + d;
		else if (cwb_row == 4 && !fox) xbits_set(42, 0, 2, CWB_DASH == 0 ? 2 : CWB_DASH == 2 ? 3 : 0);
		settings_dirty();
	}
	cwb_draw(0);
}
