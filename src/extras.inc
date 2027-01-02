// SPDX-License-Identifier: GPL-3.0-or-later
// ---- Tools and the extra tools: a scrolling Tools list; Signal graph, Tone scan, Morse; the repeater helpers
// (reverse, talkaround) as Tools rows. Included by ui.c after the lists.

enum { T_GRAPH, T_TONE, T_REV, T_TALK, T_MORSE, T_SMETER, T_WAYPT, T_DTMF, T_SSDV, T_NET, T_TRACK, T_FCOUNT, T_VOR, T_FIND, T_REF, T_LIGHT, T_SAVE, T_CLONE, T_CHECK, T_ABOUT, T_TETRA, T_AIS, NTOOL };
static void multitap(char *s, int max, int k);	// (wx11.inc) letters on 0-9
static void wx_mt_reset(void);			// (wx11.inc) forget the multi-tap letter
static const char *const tool_name[NTOOL] = { "Signal graph", "Tone scan", "Reverse", "Talkaround", "Morse",
	"S-meter", "Waypoints", "DTMF dialer", "SSDV images", "Network", "GPS track", "Freq counter", "VOR ident", "Find channel", "Reference", "Flashlight", "Save VFO", "Clone to radio", "Radio check",
	"About WaveX", "TETRA receive", "Ships AIS" };	// (EA7JRS: WIRES-X, Reflectors and DMR check are in the DV tile)
static void tool_row(int i, char *a, char *b)
{
	put_s(a, tool_name[i]);
	if (i == T_REV) put_s(b, radio_repeater_mode_get() == 1 ? "On" : "Off");
	else if (i == T_TALK) put_s(b, radio_repeater_mode_get() == 2 ? "On" : "Off");
	else put_s(b, ">");
}
static void tools_list(void) { list_set(NTOOL, tool_i, tool_row); }
static void tools_draw(void)
{
	char t[80], *p = put_s(t, "Battery ");
	if (rv.battery_mv) { p = put_fix(p, rv.battery_mv / 10, 2); p = put_s(p, " V, "); p = put_u(p, rv.battery, 1, ' '); put_s(p, "%"); }
	else put_s(p, "--");
	list_draw("Tools", t);
}

// ---- EA7JRS (Copyright (C) 2026 Manuel - EA7JRS): the DV home tile gathers the digital voice apps: P25 trunking,
// the reflectors, WIRES-X rooms and the DMR check. Back from each goes back to DV, on its row ----
static const struct { const char *name, *what; uint8_t app; } dv_apps[4] = {
	{ "P25 trunking", "Systems, talk groups, NAC", A_P25 }, { "Reflectors", "M17, D-STAR, YSF, DMR rooms", A_GW },
	{ "WIRES-X", "C4FM rooms", A_WIRESX }, { "DMR check", "Your ID on the air", A_DMRCHK } };
static void dvapp_row(int i, char *a, char *b) { put_s(a, dv_apps[i].name); put_s(b, ">"); }
static void dvapps_draw(void)
{
	if (lst_row != dvapp_row || lst_n != 4) list_set(4, 0, dvapp_row);
	list_draw("Digital", dv_apps[lst_i < 4 ? lst_i : 0].what);
}
static void dvapps_back(int app)	// back from one of DV's apps: DV, on that app's row
{
	int i = 0; while (i < 3 && dv_apps[i].app != app) i++;
	open_app(A_DV); list_set(4, i, dvapp_row); dvapps_draw();
}

// ---- Reference: pages of radio facts to look up in the field. Up/Down scroll, P1/P2 page ----
static const char *const ref_title[] = { "Phonetic alphabet", "Q codes", "2 m band (US)", "70 cm band (US)", "Signal reports", "Weather radio", "Common tones" };
static const char *const ref_text[] = {
	"A Alfa      N November\nB Bravo     O Oscar\nC Charlie   P Papa\nD Delta     Q Quebec\nE Echo      R Romeo\nF Foxtrot   S Sierra\nG Golf      T Tango\nH Hotel     U Uniform\nI India     V Victor\nJ Juliett   W Whiskey\nK Kilo      X X-ray\nL Lima      Y Yankee\nM Mike      Z Zulu",
	"QRM  interference\nQRN  static, noise\nQRO  more power\nQRP  low power\nQRT  stopping\nQRZ  who is calling?\nQSB  signal fading\nQSL  received, confirm\nQSO  a contact\nQSY  change frequency\nQTH  location",
	"144.00-144.10  CW, weak\n144.10-144.30  SSB\n144.39  APRS\n145.10-145.50  rpt, -600k\n145.80  ISS, satellites\n146.52  national simplex\n146.61-147.00  rpt, -600k\n147.00-147.39  rpt, +600k\nSimplex: 146.40-146.58",
	"420-432  ATV, links\n432.10  SSB, weak signal\n435-438  satellites\n440-445  repeaters\n  input +5 MHz above\n  (ARS sets it)\n446.00  national simplex\n441.00  DMR simplex",
	"R  readability 1-5\n  1 unreadable, 5 perfect\nS  strength 1-9\n  S9 = -73 dBm (HF),\n  -93 dBm (VHF/UHF)\nT  tone 1-9 (CW)\n59  a perfect phone report\n599  a perfect CW report",
	"NOAA weather radio\n1  162.550   5  162.450\n2  162.400   6  162.500\n3  162.475   7  162.525\n4  162.425\nThe Weather app shows\nwhich one is strongest",
	"CTCSS often used here:\n100.0  103.5  110.9\n114.8  123.0  127.3\n131.8  136.5  141.3\n146.2  151.4  156.7\nTools > Tone scan finds\nthe one a station uses",
};
#define NREF ((int)(sizeof ref_title / sizeof ref_title[0]))
static int ref_page, ref_top;
static void ref_draw(void)
{
	app_title(ref_title[ref_page]);
	gfx_round(CARD_X, 50, CARD_W, 220, 14, C_CARD, C_BG);
	const char *s = ref_text[ref_page];
	int line = 0, y = 58;
	while (*s) {
		char l[40]; int n = 0;
		while (*s && *s != '\n' && n < 39) l[n++] = *s++;
		l[n] = 0; if (*s == '\n') s++;
		if (line++ < ref_top) continue;
		if (y > 250) break;
		char *gap = 0; for (int i = 1; l[i] && l[i + 1] && l[i + 2]; i++) if (l[i] == ' ' && l[i + 1] == ' ' && l[i + 2] == ' ') { gap = &l[i]; break; }		// two columns: the second one lined up at the middle
		if (gap && gap != l) { char *r = gap; while (*r == ' ') r++; *gap = 0; gfx_text(&f_small, 14, y, l, C_TEXT, C_CARD); gfx_text(&f_small, 112, y, r, C_TEXT, C_CARD); }
		else gfx_text(&f_small, 14, y, l, C_TEXT, C_CARD);
		y += 20;
	}
	char t[80], *p = put_u(t, (uint32_t)ref_page + 1, 1, ' '); *p++ = '/'; p = put_u(p, NREF, 1, ' '); put_s(p, "   P1 P2: page   Up/Down");
	gfx_text_c(&f_tiny, SAFE_W / 2, 284, t, C_DIM, C_BG);
}
static void ref_key(int k)
{
	if (k == K_P2 || k == K_P1) { ref_page = (ref_page + (k == K_P2 ? 1 : NREF - 1)) % NREF; ref_top = 0; }
	else if (k == K_DOWN) { int n = 1; for (const char *s = ref_text[ref_page]; *s; s++) n += *s == '\n'; if (ref_top + 10 < n) ref_top++; }
	else if (k == K_UP) { if (ref_top) ref_top--; }
	else return;
	ref_draw();
}
// ---- CB: the 40 US channels, receive only (the radio may not transmit there), AM like most CB traffic; # AM / FM ----
static const uint16_t cb_khz[40] = { 26965, 26975, 26985, 27005, 27015, 27025, 27035, 27055, 27065, 27075, 27085, 27105, 27115,
	27125, 27135, 27155, 27165, 27175, 27185, 27205, 27215, 27225, 27255, 27235, 27245, 27265, 27275, 27285, 27295, 27305,
	27315, 27325, 27335, 27345, 27355, 27365, 27375, 27385, 27395, 27405 };	// (23 sits between 25 and 26)
// 1.1.3: Settings > CB channels: the same 40 in AM or FM, Poland's "zeros" (5 kHz lower), or the UK's 27/81 band in FM
static uint32_t cb_hz(int i)
{
	int r = settings[SET_CBREG].v;
	if (r == 4) return 27601250u + 10000u * (uint32_t)i;		// UK FM: 27.60125-27.99125 MHz
	return (uint32_t)cb_khz[i] * 1000u - (r == 2 || r == 3 ? 5000u : 0u);
}
static void cb_row(int i, char *a, char *b)
{
	char *p = put_s(a, "CH "); p = put_u(p, (uint32_t)i + 1, 1, ' ');
	if (settings[SET_CBREG].v != 4) { if (i == 8) put_s(p, "  emergency"); else if (i == 18) put_s(p, "  highway"); }
	uint32_t hz = cb_hz(i);
	p = put_u(b, hz / 1000000u, 1, ' '); *p++ = '.'; p = put_u(p, hz / 1000u % 1000u, 3, '0');
	if (hz % 1000u) put_u(p, hz % 1000u / 10u, 2, '0');
}
static int cb_i = 18;
static void cb_open(void) { list_set(40, cb_i, cb_row); }
static void cb_draw(void) { list_draw(cb_is_fm() ? "CB radio  FM" : "CB radio  AM", cb_is_fm() ? "OK: listen (receive only)  #: AM" : "OK: listen (receive only)  #: FM"); }
static void cb_mod_toggle(void)		// EA7JRS: # in the list: AM <-> FM, kept (x[45] bits 3-4) until the CB band changes
{
	xbits_set(45, 3, 2, cb_is_fm() ? 1u : 2u); settings_dirty(); cb_apply();
	radio_retune();			// on a CB channel now: heard the new way at once
	cb_draw(); toast(cb_is_fm() ? "CB in FM" : "CB in AM");
}

// ---- Clone to radio: this radio's settings and channels to another WaveX DM-32 over a radio-to-radio cable ----
static void clone_draw(void)
{
	app_title("Clone to radio");
	empty_card_at(52, IC_DUAL, C_TEAL, "Copy to another DM-32", "Settings and channels go over", "a radio-to-radio clone cable");
	gfx_text_c(&f_tiny, SAFE_W / 2, 220, "Other radio: WaveX " VERSION, C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 236, "turned on, Cable = PC link", C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 252, "It keeps its own IDs, keys, PIN", C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 276, "OK: send   Back: leave", C_DIM, C_BG);
}
static void clone_key(int k)
{
	if (k != K_OK) return;
	toast("Sending...");
	const char *why = port_clone();
	toast(why[0] ? why : "Copied, other radio restarts");
}

// ---- a line, pixel by pixel (the needle, the compass arrow) ----
static void line(int x0, int y0, int x1, int y1, int w, color_t c)
{
	int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y1 - y0 : y0 - y1, sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx - dy;
	for (;;) {
		gfx_fill(x0 - w / 2, y0 - w / 2, w, w, c);
		if (x0 == x1 && y0 == y1) break;
		int e2 = 2 * e;
		if (e2 > -dy) { e -= dy; x0 += sx; }
		if (e2 < dx) { e += dx; y0 += sy; }
	}
}
// ---- S-meter: an analog needle, S1 to S9+40, with a peak marker ----
#define SM_CX (SAFE_W / 2)
#define SM_CY 210
#define SM_R 92
static int sm_ang, sm_peak = -999, sm_ref = -999; static uint32_t sm_peak_ms;	// sm_ref: antenna check, antenna A's level
static int sm_angle(int dbm) { int a = (dbm + 141) * 1000 / 100; return a < 0 ? 0 : a > 1000 ? 1000 : a; }	// -141..-41 dBm over the arc (0-1000)
static void sm_xy(int a, int r, int *x, int *y) { double t = M_PI_D * (0.9 - 0.8 * a / 1000.0); *x = SM_CX + (int)(r * m_cos(t)); *y = SM_CY - (int)(r * m_sin(t)); }
static void smeter_scale(void)
{
	static const char *const lab[] = { "1", "3", "5", "7", "9", "+20", "+40" };
	static const int db[] = { -141, -129, -117, -105, -93, -73, -53 };
	gfx_round(CARD_X, 50, CARD_W, 196, 14, C_CARD, C_BG);
	for (int a = 0; a <= 1000; a += 10) { int x, y; sm_xy(a, SM_R, &x, &y); gfx_fill(x, y, 2, 2, a > 480 ? C_RED : C_DIM); }
	for (int i = 0; i < 7; i++) {
		int a = sm_angle(db[i]), x0, y0, x1, y1;
		sm_xy(a, SM_R, &x0, &y0); sm_xy(a, SM_R - 8, &x1, &y1); line(x0, y0, x1, y1, 2, i > 4 ? C_RED : C_TEXT);
		sm_xy(a, SM_R + 12, &x0, &y0); gfx_text_c(&f_tiny, x0, y0 - 7, lab[i], i > 4 ? C_RED : C_TEXT, C_CARD);
	}
	gfx_text_c(&f_tiny, SM_CX, 62, "S", C_DIM, C_CARD);
}
static void smeter_draw(int full)
{
	char t[80], *p;
	int d = rf.dbm;
	if (full) { app_title("S-meter"); smeter_scale(); sm_ang = -1; sm_peak = -999; gfx_text_c(&f_tiny, SAFE_W / 2, 278, "OK: peak    #: antenna check", C_DIM, C_BG); }
	int a = sm_angle(d);
	if (d > sm_peak) { sm_peak = d; sm_peak_ms = 0; }
	if (a != sm_ang) {
		int x, y;
		int xs, ys;				// 1.5: the needle from outside the hub, so the hub isn't painted over and back (issue #74)
		if (sm_ang >= 0) { sm_xy(sm_ang, SM_R - 12, &x, &y); sm_xy(sm_ang, 9, &xs, &ys); line(xs, ys, x, y, 3, C_CARD); }
		for (int k = 0; k <= 1000; k += 10) { int x2, y2; sm_xy(k, SM_R, &x2, &y2); gfx_fill(x2, y2, 2, 2, k > 480 ? C_RED : C_DIM); }
		sm_xy(a, SM_R - 12, &x, &y); sm_xy(a, 9, &xs, &ys); line(xs, ys, x, y, 3, C_ORANGE);
		if (sm_ang < 0) gfx_round(SM_CX - 6, SM_CY - 6, 12, 12, 6, C_TEXT, C_CARD);
		sm_ang = a;
	}
	// 1.5: the figures each painted once (cleared first ten times a second: issue #74)
	p = put_s(t, d < 0 ? "-" : ""); p = put_u(p, (uint32_t)(d < 0 ? -d : d), 1, ' '); p = put_s(p, " dBm   peak ");
	p = put_s(p, sm_peak < 0 ? "-" : ""); put_u(p, (uint32_t)(sm_peak < 0 ? -sm_peak : sm_peak), 1, ' ');
	gfx_text_box(&f_small, CARD_X + 8, 222, CARD_W - 16, 20, SAFE_W / 2 - gfx_text_w(&f_small, t) / 2 - (CARD_X + 8), 0, t, C_TEXT, C_CARD);
	t[0] = 0;
	if (sm_ref > -999) {			// antenna check: this antenna against antenna A (the same signal, swap antennas)
		int df = d - sm_ref;
		p = put_s(t, "vs antenna A: "); *p++ = df < 0 ? '-' : '+'; p = put_u(p, (uint32_t)(df < 0 ? -df : df), 1, ' '); put_s(p, " dB");
	}
	gfx_text_box(&f_small, 0, 252, SAFE_W, 20, (SAFE_W - gfx_text_w(&f_small, t)) / 2, 0, t, sm_ref > -999 && d - sm_ref >= 0 ? C_GREEN : C_ORANGE, C_BG);
}

static void nav_goto(int kind, const char *name, int32_t la, int32_t lo);	// (nav.inc)
// ---- Waypoints: three places saved from the GPS (saved.x[230..253]); how far and which way, and your course ----
#define NWP 3
static int wp_i;
static int32_t wp_get(int i, int lon) { const uint8_t *b = &saved.x[230 + 8 * i + (lon ? 4 : 0)]; return (int32_t)((uint32_t)b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24); }
static int wp_have(int i) { int32_t a = wp_get(i, 0); return a != 0 && a != -1 && a >= -9000000 && a <= 9000000; }
static void wp_set(int i, int32_t la, int32_t lo) { uint8_t *b = &saved.x[230 + 8 * i]; for (int k = 0; k < 4; k++) { b[k] = (uint8_t)(la >> (8 * k)); b[4 + k] = (uint8_t)(lo >> (8 * k)); } settings_dirty(); }
static int wp_bearing(int32_t la, int32_t lo)		// degrees from north, 0-359 (great circle, geo.h)
{
	return geo_bearing_e5(gps.lat_e5, gps.lon_e5, la, lo);
}
static const char *dir16(int b) { static const char *const n[16] = { "N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE", "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW" }; return n[((b * 10 + 112) / 225) % 16]; }
static void nav_tri(int x0, int y0, int x1, int y1, int x2, int y2, color_t c);	// (nav.inc)
static void circle(int cx, int cy, int d, color_t c, color_t bg);	// (calls.inc)
static char *put_dist_m(char *p, uint32_t m)	// 1.5: metres (feet) when close, else as put_dist10
{
	int u = ui_units();
	if (u != 2 && m < 1000) { p = put_u(p, m, 1, ' '); return put_s(p, " m"); }
	if (u == 2 && m < 300) { p = put_u(p, m * 328 / 100, 1, ' '); return put_s(p, " ft"); }
	return put_dist10(p, (m + 50) / 100);
}
// 1.5 (GitHub #75: "only a point and a line"): an arrow with a head, the four points of the compass, the distance and
// the bearing in large, where you are, and when you are there; the rose is drawn again only when what it shows changes
static uint32_t wp_key = 0xFFFFFFFFu;
static uint8_t wp_there;
static void wp_arrow(int cx, int cy, int r, int b, int w, color_t c)
{
	double t2 = b * M_PI_D / 180, sn = m_sin(t2), cs = m_cos(t2);
	int xe = cx + (int)((r - 4) * sn), ye = cy - (int)((r - 4) * cs);		// the tip
	int xb = cx + (int)((r - 20) * sn), yb = cy - (int)((r - 20) * cs);		// the base of the head
	line(cx, cy, xb, yb, w, c);
	nav_tri(xe, ye, xb + (int)(9 * cs), yb + (int)(9 * sn), xb - (int)(9 * cs), yb - (int)(9 * sn), c);
}
static void waypt_draw(int full)
{
	char t[80], *p;
	const int cx = SAFE_W / 2, cy = 162, r = 50;
	int have = wp_have(wp_i), fix = gps.fix;
	int32_t la = have ? wp_get(wp_i, 0) : 0, lo = have ? wp_get(wp_i, 1) : 0;
	uint32_t m = have && fix ? geo_metres_e5(gps.lat_e5, gps.lon_e5, la, lo) : 0;
	int there = have && fix && m < 30, b = have && fix && !there ? wp_bearing(la, lo) : -1;
	int course = fix && gps.speed_kmh10 >= 30 && gps.hdg_conf ? (gps.hdg10 + 5) / 10 % 360 : -1;	// moving: your course as a thin line
	uint32_t key = (uint32_t)wp_i | (uint32_t)have << 2 | (uint32_t)fix << 3 | (uint32_t)there << 4 | (uint32_t)(b + 1) << 5 | (uint32_t)(course + 1) << 14;
	if (full) {
		app_title("Waypoints");
		gfx_round(CARD_X, 50, CARD_W, 212, 14, C_CARD, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, "1-3: pick   OK: save here   *: delete", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 286, "#: GO TO, with turn and time left", C_DIM, C_BG);
		wp_key = 0xFFFFFFFFu;
	}
	if ((key & 7u) != (wp_key & 7u)) {			// the three, as pills, and the point's own position
		for (int i = 0; i < NWP; i++) {
			color_t c = i == wp_i ? C_BLUE : wp_have(i) ? C_GROUP : C_SEP;
			gfx_round(18 + i * 64, 58, 56, 26, 13, c, C_CARD);
			char n[9] = "Point "; n[6] = (char)('1' + i); n[7] = 0;
			gfx_text_c(&f_tiny, 46 + i * 64, 63, n, i == wp_i ? C_WHITE : C_TEXT, c);
		}
		if (have) { p = put_coord(t, la, 0); p = put_s(p, "  "); put_coord(p, lo, 1); } else put_s(t, "Empty: OK saves where you are");
		gfx_text_box(&f_tiny, CARD_X + 4, 85, CARD_W - 8, 14, (CARD_W - 8 - gfx_text_w(&f_tiny, t)) / 2, 1, t, C_DIM, C_CARD);
	}
	if (key != wp_key) {					// the rose: north up, the arrow points at the waypoint
		circle(cx, cy, 2 * r + 8, C_CARD, C_CARD);
		for (int a = 0; a < 360; a += 6) { double t2 = a * M_PI_D / 180; gfx_fill(cx + (int)(r * m_sin(t2)), cy - (int)(r * m_cos(t2)), 2, 2, a % 90 ? C_SEP : C_DIM); }
		gfx_text_c(&f_tiny, cx, cy - r + 5, "N", C_RED, C_CARD);
		gfx_text_c(&f_tiny, cx, cy + r - 16, "S", C_DIM, C_CARD);
		gfx_text_c(&f_tiny, cx + r - 9, cy - 6, "E", C_DIM, C_CARD);
		gfx_text_c(&f_tiny, cx - r + 9, cy - 6, "W", C_DIM, C_CARD);
		if (course >= 0) { double t2 = course * M_PI_D / 180; line(cx, cy, cx + (int)((r - 10) * m_sin(t2)), cy - (int)((r - 10) * m_cos(t2)), 1, C_DIM); }
		if (!fix) gfx_text_c(&f_small, cx, cy - 10, "Needs a GPS fix", C_DIM, C_CARD);
		else if (!have) gfx_text_c(&f_small, cx, cy - 10, "Empty", C_DIM, C_CARD);
		else if (there) { circle(cx, cy, 34, C_GREEN, C_CARD); gfx_text_c(&f_small, cx, cy - 9, "OK", ink_on(C_GREEN), C_GREEN); }
		else { wp_arrow(cx, cy, r, b, 4, C_GREEN); circle(cx, cy, 10, C_TEXT, C_CARD); }
		wp_key = key;
	}
	// the figures, in panels (no flicker when they change)
	if (!fix || !have) put_s(t, fix ? "OK saves where you are" : "Waiting for the GPS");
	else { p = put_dist_m(t, m); if (b >= 0) { p = put_s(p, "   "); p = put_u(p, (uint32_t)b, 1, ' '); p = put_s(p, " deg "); put_s(p, dir16(b)); } }
	gfx_text_box(fix && have ? &f_med : &f_small, CARD_X + 4, 216, CARD_W - 8, 24, (CARD_W - 8 - gfx_text_w(fix && have ? &f_med : &f_small, t)) / 2, fix && have ? 0 : 4, t, fix && have ? C_TEXT : C_DIM, C_CARD);
	color_t c2 = C_DIM;
	if (there) { put_s(t, ui_units() == 2 ? "You are there (within 100 ft)" : "You are there (within 30 m)"); c2 = C_GREEN; }
	else if (fix) { p = put_s(t, "You "); p = put_coord(p, gps.lat_e5, 0); p = put_s(p, " "); put_coord(p, gps.lon_e5, 1); }
	else put_s(t, "Outside, with a view of the sky");
	gfx_text_box(&f_tiny, CARD_X + 4, 242, CARD_W - 8, 16, (CARD_W - 8 - gfx_text_w(&f_tiny, t)) / 2, 2, t, c2, C_CARD);
	if (there && !wp_there) toast("You have arrived");
	wp_there = (uint8_t)(have && fix && m < 60 ? (there || wp_there) : 0);	// (again only after 60 m away)
}
static void waypt_key(int k)
{
	if (k >= K_1 && k <= K_3) wp_i = k - K_1;
	else if (k == K_P1 || k == K_P2 || k == K_UP || k == K_DOWN) wp_i = (wp_i + (k == K_P2 || k == K_DOWN ? 1 : NWP - 1)) % NWP;
	else if (k == K_OK) { if (!gps.fix) { toast("No GPS fix yet"); return; } int32_t la, lo; gps_best(&la, &lo); wp_set(wp_i, la, lo); toast(gps.avg_n >= 10 ? "Saved here (averaged)" : "Saved here"); }	// (EA7JRS: standing still, the average)
	else if (k == K_STAR) { wp_set(wp_i, 0, 0); toast("Deleted"); }
	else if (k == K_HASH) { if (!wp_have(wp_i)) { toast("Empty: OK saves here"); return; } char n[8] = "Point "; n[6] = (char)('1' + wp_i); n[7] = 0; nav_goto(2, n, wp_get(wp_i, 0), wp_get(wp_i, 1)); return; }
	else return;
	waypt_draw(0);
}

// ---- DTMF dialer: type a sequence, # sends it on the air (FM), 100 ms a digit ----
static char df_txt[24]; static int df_n;
static void dtmf_draw(int full)
{
	if (full) { app_title("DTMF dialer"); gfx_text_c(&f_tiny, SAFE_W / 2, 262, "0-9 * #: digits   P1 P2: A B", C_DIM, C_BG); gfx_text_c(&f_tiny, SAFE_W / 2, 278, "OK: send on air   Back: delete", C_DIM, C_BG); }
	gfx_round(CARD_X, 60, CARD_W, 70, 14, C_CARD, C_BG);
	if (df_n) text_fit(&f_big, 14, 82, df_txt, C_TEXT, C_CARD, SAFE_W - 10);
	else gfx_text_c(&f_med, SAFE_W / 2, 84, "Type digits", C_SEP, C_CARD);
	gfx_round(CARD_X, 140, CARD_W, 110, 14, C_CARD, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 150, "Repeater control, autopatch,", C_DIM, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 166, "EchoLink and AllStar nodes", C_DIM, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 194, "While talking on FM, the", C_DIM, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 210, "keypad sends DTMF too", C_DIM, C_CARD);
}
static int dtmf_back(void) { if (!df_n) return 0; df_txt[--df_n] = 0; dtmf_draw(0); return 1; }
static void dtmf_key(int k)
{
	char c = 0;
	if (k >= K_0 && k <= K_9) c = (char)('0' + k - K_0);
	else if (k == K_STAR) c = '*'; else if (k == K_HASH) c = '#'; else if (k == K_P1) c = 'A'; else if (k == K_P2) c = 'B';
	if (c) { if (df_n < 22) { df_txt[df_n++] = c; df_txt[df_n] = 0; } dtmf_draw(0); return; }
	if (k != K_OK || !df_n) return;
	if (rv.mode) { toast("DTMF needs an FM channel"); return; }
	if (!radio_ptt(1)) { toast(radio_tx_why()); return; }
	delay_ms(dtmflead_ms[settings[SET_DTMFLEAD].v % 6]);	// EA7JRS (#66): Settings > FM > DTMF lead-in, for repeaters and EchoLink
	for (int i = 0; i < df_n; i++) { radio_dtmf(df_txt[i]); delay_ms(100); radio_tick_dtmf_off(); delay_ms(60); }
	delay_ms(150); radio_ptt(0);
	toast("Sent");
	dtmf_draw(1);
}

// ---- WIRES-X: search the node, connect to a room by its 5-digit ID, disconnect (YSF channel; the node answers) ----
// EA7JRS (Copyright (C) 2026 Manuel - EA7JRS): and the node's rooms (P1: all, P2: the FCS ones, by a search for
// "FCS"), 20 at a time, to pick one and connect; the rooms reuse this app's buffer.
#include "dvmem.h"
#define WXL (ysf_wx_list_ok())	// the shared digital-voice RAM: no static copy
static uint32_t wx_room_in; static int wx_n; static uint32_t wx_seen, wxl_seen;
static int wx_view, wx_kind, wx_start, wx_wait_ms;	// view 1: the rooms, 2: typing a name to find; kind 4 all, 5 FCS or a search; the first asked
static char wx_find[17]; static int wx_finding;		// (W4PFI, PR #243) the name searched for; 1: the list is that search
static void wxl_row(int i, char *a, char *b)
{
	const ysf_wx_room_t *r = &WXL->r[i];	// the room name on the left, its ID (what a connect echoes back) on the right
	put_s(a, r->name[0] ? r->name : r->id);
	put_s(b, r->id);
	fit_dots(&f_small, a, 204 - 16 - gfx_text_w(&f_small, b) - 14);	// the name must not run into the ID
}
static void wiresx_draw(int full);
int wx_list_draws;
static void wiresx_list_draw(void)
{
	wx_list_draws++;
	char t[48], *p;
	if (!WXL) { wx_view = 0; wiresx_draw(1); return; }
	if (WXL->n) { p = put_s(t, wx_finding ? "Found " : wx_kind == 5 ? "FCS " : "Rooms "); put_u(p, WXL->n, 1, ' '); }
	else put_s(t, wx_finding ? "No match" : wx_kind == 5 ? "FCS rooms" : "Rooms");
	app_title(t);
	wxl_seen = WXL->seq;
	if (!WXL->n) {
		const char *l1 = WXL->done == 1 ? "No rooms" : WXL->done == 2 ? "Reply cut short" : wx_wait_ms >= 20000 ? "No answer" : "Asking the node...";
		empty_card(IC_RADIO, C_BLUE, l1, WXL->done == 2 || wx_wait_ms >= 20000 ? "P1 / P2: ask again" : "A YSFGateway node answers");
		return;
	}
	list_set(WXL->n, lst_i < WXL->n ? lst_i : 0, wxl_row);
	char h[48]; p = put_s(h, WXL->done == 2 ? "Cut short  OK: connect  P1: again" : "OK: connect");
	if (WXL->done != 2 && WXL->n < (int)(sizeof WXL->r / sizeof WXL->r[0])) put_s(p, "   P2: more");	// room for another page
	list_draw(t, h);
	wxl_seen = WXL->seq;
}
static void wiresx_find_draw(void)	// (W4PFI, PR #243) a room's name typed, to search the node for it
{
	char t[40], *p;
	app_title("Find a room");
	gfx_round(CARD_X, 120, CARD_W, 72, 14, C_CARD, C_BG);
	gfx_text(&f_tiny, 14, 126, "ROOM NAME", C_DIM, C_CARD);
	p = put_s(t, wx_find); put_s(p, "_");
	text_fit(&f_med, 14, 148, t, wx_find[0] ? C_TEXT : C_SEP, C_CARD, SAFE_W - 10);
	gfx_text_c(&f_tiny, SAFE_W / 2, 214, "0-9: letters (tap)   Back: delete", C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 230, "OK: search this node", C_DIM, C_BG);
}
static void wiresx_draw(int full)
{
	char t[80], *p;
	if (wx_view == 2) { wiresx_find_draw(); return; }
	if (wx_view) { wiresx_list_draw(); return; }
	if (full) { app_title("WIRES-X"); gfx_text_c(&f_tiny, SAFE_W / 2, 262, "OK: search   0-9 + #: connect   *: off", C_DIM, C_BG); gfx_text_c(&f_tiny, SAFE_W / 2, 278, "P1: all   P2: FCS   Up: find by name", C_DIM, C_BG); }
	gfx_round(CARD_X, 52, CARD_W, 110, 14, C_CARD, C_BG);
	gfx_text(&f_tiny, 14, 58, "NODE", C_DIM, C_CARD);
	if (!ysf.wx_seq) gfx_text(&f_small, 14, 76, rv.mode == 6 ? "Not asked yet: OK searches" : "Switch to YSF first", C_DIM, C_CARD);
	else {
		p = put_u(t, ysf.wx_node_id, 5, '0'); p = put_s(p, "  "); put_s(p, ysf.wx_node);
		text_fit(&f_med, 14, 74, t, C_TEXT, C_CARD, SAFE_W - 10);
		static const char *const st[4] = { "Offline", "Busy", "Not linked", "Linked" };
		gfx_text(&f_small, 14, 102, st[ysf.wx_status & 3], ysf.wx_status == 3 ? C_GREEN : ysf.wx_status == 2 ? C_DIM : C_ORANGE, C_CARD);
		if (ysf.wx_status == 3) { p = put_s(t, "Room "); p = put_u(p, ysf.wx_room, 5, '0'); p = put_s(p, "  "); put_s(p, ysf.wx_name); text_fit(&f_small, 14, 126, t, C_CYAN, C_CARD, SAFE_W - 10); }
	}
	gfx_round(CARD_X, 172, CARD_W, 74, 14, C_CARD, C_BG);
	gfx_text(&f_tiny, 14, 178, "CONNECT TO ROOM", C_DIM, C_CARD);
	if (wx_n) { p = put_u(t, wx_room_in, (int)wx_n, '0'); for (int i = wx_n; i < 5; i++) *p++ = '-'; *p = 0; }
	else put_s(t, "-----");
	gfx_text_c(&f_big, SAFE_W / 2, 200, t, wx_n ? C_TEXT : C_SEP, C_CARD);
	wx_seen = ysf.wx_seq;
}
void wiresx_open(void)
{
	ysf_wx_list = 0;
	if (dvmem_owner == DV_TETRA) {	// TETRA keeps its own reception: refuse, show the node page
		wx_view = 0; toast("TETRA has the shared memory"); return;
	}
	dvmem_owner = DV_YSFLIST;	// the voice decoders start clean when they meet another owner
	memset((void *)dvmem, 0, sizeof(ysf_wx_list_t));
	ysf_wx_list = (ysf_wx_list_t *)dvmem; wx_view = 0; wxl_seen = 0; wx_start = 1;
}
static void wiresx_done(void) { if (dvmem_owner == DV_YSFLIST) { ysf_wx_list = 0; dvmem_owner = DV_NONE; } }
static void wiresx_ask(int kind, int start)
{
	if (start < 1) start = 1;
	if (!ysf_wx_list_ok()) { wiresx_open(); if (!ysf_wx_list_ok()) return; start = 1; }	// take it back (never from TETRA) and start fresh from room 1
	if (!radio_ysf_wx(kind, (uint32_t)start, kind == 5 ? wx_finding ? wx_find : "FCS" : 0)) { toast(radio_tx_why()); return; }
	if (start <= 1) { WXL->n = 0; WXL->total = 0; }	// a fresh browse clears the list; a "more" page appends to it (deduped)
	WXL->done = 0; WXL->seq++;
	wx_kind = kind; wx_start = start; wx_wait_ms = 0; wx_view = 1; lst_i = 0; lst_top = 0;
	wiresx_draw(1);
}
static void wiresx_connect(const char *id)	// connect to a browsed room, echoing its exact ID (numeric or a node code like "***P0")
{
	if (!radio_ysf_wx_id(id)) { toast(radio_tx_why()); return; }
	char t[32]; put_s(put_s(t, "Connecting to "), id); toast(t);
	wx_view = 0; lst_i = 0; wiresx_draw(1);		// back to the node page to watch the status go Not linked -> Linked
}
static void wiresx_key(int k)
{
	if (wx_view == 2) {						// (PR #243) typing a name: 0-9 letters, OK searches, Back deletes
		if (k >= K_0 && k <= K_9) { multitap(wx_find, 16, k); wiresx_draw(0); return; }
		if (k == K_OK) {
			int n = 0; while (wx_find[n] == ' ') n++;
			if (!wx_find[n]) { toast("Type a name to find"); return; }
			wx_finding = 1; wiresx_ask(5, 1);
		}
		return;
	}
	if (!wx_view && (k == K_UP || k == K_DOWN)) { wx_find[0] = 0; wx_mt_reset(); wx_view = 2; wiresx_draw(1); return; }
	if (wx_view && !ysf_wx_list_ok()) { wx_view = 0; wiresx_draw(1); return; }	// the list went away since the last tick
	if (k == K_P1 || k == K_P2) {				// the rooms: P1 all, P2 FCS; in the list P1 back 20, P2 the next 20
		if (!wx_view) { wx_finding = 0; wiresx_ask(k == K_P1 ? 4 : 5, 1); return; }
		if (k == K_P1) { wiresx_ask(wx_kind, 1); return; }					// P1 in the list: start the browse over from the top
		if (WXL->n >= (int)(sizeof WXL->r / sizeof WXL->r[0])) { toast("The list is full"); return; }
		wiresx_ask(wx_kind, wx_start + 20); return;					// P2 in the list: ask the next page and append it (deduped)
	}
	if (wx_view) {
		if (list_key(k)) { wiresx_list_draw(); return; }
		if ((k == K_OK || k == K_HASH) && WXL->n) wiresx_connect(WXL->r[lst_i < WXL->n ? lst_i : 0].id);
		else if (k == K_STAR && radio_ysf_wx(3, 0, 0)) toast("Disconnecting...");
		return;
	}
	if (k >= K_0 && k <= K_9) { if (wx_n < 5) { wx_room_in = wx_room_in * 10 + (uint32_t)(k - K_0); wx_n++; } wiresx_draw(0); return; }
	int cmd = k == K_OK ? 1 : k == K_HASH ? 2 : k == K_STAR ? 3 : 0;
	if (!cmd) return;
	if (cmd == 2 && wx_n != 5) { toast("Type the 5-digit room ID"); return; }
	if (!radio_ysf_wx(cmd, wx_room_in, 0)) { toast(radio_tx_why()); return; }
	toast(cmd == 1 ? "Searching the node..." : cmd == 2 ? "Connecting..." : "Disconnecting...");
	if (cmd == 2) { wx_n = 0; wx_room_in = 0; wiresx_draw(0); }
}
static int wiresx_back(void)
{
	if (wx_view == 2) {
		int n = (int)strlen(wx_find);
		if (n) { wx_find[n - 1] = 0; wx_mt_reset(); wiresx_draw(0); return 1; }
		wx_view = 0; wiresx_draw(1); return 1;
	}
	if (wx_view) { wx_view = 0; wiresx_draw(1); return 1; }
	if (!wx_n) return 0;
	wx_n--; wx_room_in /= 10; wiresx_draw(0); return 1;
}
static void wiresx_tick(uint32_t ms)
{
	if (screen != S_APP || app_id != A_WIRESX) return;
	if (dvmem_owner != DV_YSFLIST || !ysf_wx_list) {	// another mode took the shared RAM
		if (wx_view == 1) { wx_view = 0; wiresx_draw(1); }			// once, not every tick
		else if (ysf.wx_seq != wx_seen) wiresx_draw(0);
		return;
	}
	if (wx_view == 1 && !WXL->n && !WXL->done && wx_wait_ms < 20000 && (wx_wait_ms += ms) >= 20000) wiresx_draw(1);	// no answer
	if (WXL->seq != wxl_seen && wx_view == 1) wiresx_list_draw();
	else if (ysf.wx_seq != wx_seen && !wx_view) wiresx_draw(0);
}

// ---- Network: the radio as a tiny IP host on the cable (net.h) ----
static uint32_t net_seen = 0xFFFFFFFF; static int net_was = -1;
static void net_draw(int full)
{
	char t[80], *p;
	if (full) {
		app_title("Network");
		gfx_round(CARD_X, 160, CARD_W, 98, 14, C_CARD, C_BG);
		gfx_text(&f_tiny, 14, 166, "ON THE COMPUTER", C_DIM, C_CARD);
		gfx_text(&f_tiny, 14, 184, "pppd <port> 115200 noauth local", C_TEXT, C_CARD);
		gfx_text(&f_tiny, 14, 200, "Browser: http://10.73.0.1", C_TEXT, C_CARD);
		gfx_text(&f_tiny, 14, 216, "Hamlib: rigctl 10.73.0.1:4532", C_TEXT, C_CARD);
		gfx_text(&f_tiny, 14, 232, "Full guide: the WaveX install page", C_DIM, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 268, "OK: Cable port to Network", C_DIM, C_BG);
	}
	int on = port_mode() == PORT_NET, up = on && net_up();
	gfx_round(CARD_X, 52, CARD_W, 98, 14, C_CARD, C_BG);
	gfx_text(&f_tiny, 14, 58, "LINK", C_DIM, C_CARD);
	gfx_text(&f_med, 14, 74, !on ? "Cable: not Network" : up ? "Connected" : "Waiting for PC", !on ? C_DIM : up ? C_GREEN : C_ORANGE, C_CARD);
	p = put_s(t, "Radio 10.73.0.1   "); put_s(p, up ? "PC .2" : "");
	gfx_text(&f_small, 14, 102, t, C_TEXT, C_CARD);
	p = put_s(t, "Requests "); put_u(p, net_hits(), 1, ' ');
	gfx_text(&f_small, 14, 124, t, C_DIM, C_CARD);
	net_seen = net_hits(); net_was = up;
}
static void net_key(int k)
{
	if (k == K_OK && port_mode() != PORT_NET) { port_set_mode(PORT_NET); toast("Cable port: Network"); net_draw(0); }
}

// ---- Flashlight: the screen all white at full light; any key ends it ----
static void light_draw(void) { gfx_clear(RGB(255, 255, 255)); backlight_full(); }

// ---- Signal graph: dBm on this frequency over the last 20 s, even with the squelch shut (antenna pointing) ----
#define GR_X 6
#define GR_Y 96
#define GR_W 208
#define GR_H 150
static int gr_x, gr_scale_auto, gr_lo = -130, gr_hi = -40, gr_win = 3;	// window: 2, 5, 10, 20, 30 s
static const uint8_t gr_secs[5] = { 2, 5, 10, 20, 30 };
static int16_t gr_v[GR_W];
static int gr_y(int dbm) { int y = GR_Y + GR_H - 1 - (dbm - gr_lo) * (GR_H - 1) / (gr_hi - gr_lo); return y < GR_Y ? GR_Y : y > GR_Y + GR_H - 1 ? GR_Y + GR_H - 1 : y; }
static void graph_labels(void)
{
	char t[80];
	for (int d = -120; d <= -40; d += 20) if (d > gr_lo && d < gr_hi) {
		int y = gr_y(d);
		t[0] = '-'; put_u(t + 1, (uint32_t)-d, 1, ' '); gfx_text(&f_tiny, GR_X + 2, y - 14, t, C_DIM, C_CARD);
	}
}
static void graph_grid_col(int x)		// one column of the card with its grid lines (the sweep clears as it goes)
{
	int y0 = GR_Y;				// 1.5: the card between the grid dots, each pixel once (issue #74)
	for (int d = -40; d >= -120; d -= 20) if (d > gr_lo && d < gr_hi) {
		int y = gr_y(d);
		if (y > y0) gfx_fill(GR_X + x, y0, 1, y - y0, C_CARD);
		if (y >= y0) { gfx_fill(GR_X + x, y, 1, 1, C_GROUP); y0 = y + 1; }
	}
	if (y0 < GR_Y + GR_H) gfx_fill(GR_X + x, y0, 1, GR_Y + GR_H - y0, C_CARD);
}
static void graph_frame(void)
{
	gfx_round(GR_X - 2, GR_Y - 2, GR_W + 4, GR_H + 4, 6, C_CARD, C_BG);
	for (int d = -120; d <= -40; d += 20) if (d > gr_lo && d < gr_hi) gfx_fill(GR_X, gr_y(d), GR_W, 1, C_GROUP);
	graph_labels();
}
static void graph_draw(int full)
{
	char t[80], *p;
	int d = rf.dbm;
	if (full) {
		app_title("Signal graph");
		p = put_freq(t, rv.hz, 4); put_s(p, " MHz");
		gfx_text_c(&f_small, SAFE_W / 2, 52, t, C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, gr_scale_auto ? "OK: fixed scale   (auto now)" : "OK: auto scale   (fixed now)", C_DIM, C_BG);
		{ char w[80], *q = put_s(w, "Up/Down: "); q = put_u(q, gr_secs[gr_win], 1, ' '); put_s(q, " s across"); gfx_text_c(&f_tiny, SAFE_W / 2, 286, w, C_DIM, C_BG); }
		graph_frame();
		for (int i = 0; i < GR_W; i++) gr_v[i] = -200;
		gr_x = 0;
	}
	// the value now, big, on the right of the frequency line (1.5: painted once, not cleared first: issue #74)
	p = put_s(t, d < 0 ? "-" : ""); p = put_u(p, (uint32_t)(d < 0 ? -d : d), 1, ' '); put_s(p, " dBm");
	gfx_text_box(&f_med, 0, 70, SAFE_W, 24, (SAFE_W - gfx_text_w(&f_med, t)) / 2, 0, t, d > -80 ? C_GREEN : d > -105 ? C_ORANGE : C_TEXT, C_BG);
	if (full) return;
	// a sweep: this column drawn, the next few cleared (no full redraw, no flicker).
	gr_v[gr_x] = (int16_t)d;
	graph_grid_col((gr_x + 3) % GR_W);	// (1.5: the two before it were cleared already, the last times)
	int prev = gr_v[(gr_x + GR_W - 1) % GR_W], y = gr_y(d), y0 = prev > -200 ? gr_y(prev) : y;
	int top = y < y0 ? y : y0, h = (y < y0 ? y0 - y : y - y0) + 2;
	{	// 1.5: this column in one pass, the card and its grid dots round the trace (issue #74)
		color_t bar = d > -80 ? C_GREEN : d > -105 ? C_ORANGE : C_CYAN, run = 0; int rs = GR_Y, gy[5], ng = 0;
		for (int g = -120; g <= -40; g += 20) if (g > gr_lo && g < gr_hi) gy[ng++] = gr_y(g);
		for (int yy = GR_Y; yy <= GR_Y + GR_H; yy++) {
			color_t c = 0;
			if (yy < GR_Y + GR_H) { c = yy >= top && yy < top + h ? bar : C_CARD; if (c == C_CARD) for (int k = 0; k < ng; k++) if (gy[k] == yy) c = C_GROUP; }
			if (yy == GR_Y) run = c;
			else if (yy == GR_Y + GR_H || c != run) { gfx_fill(GR_X + gr_x, rs, 1, yy - rs, run); rs = yy; run = c; }
		}
		if (top + h > GR_Y + GR_H) gfx_fill(GR_X + gr_x, GR_Y + GR_H, 1, top + h - (GR_Y + GR_H), bar);	// (as before: the trace's last 2 rows)
	}
	gr_x = (gr_x + 1) % GR_W;
	if (gr_scale_auto && gr_x == 0) {	// auto: the next sweep fitted to what this one saw
		int lo = 0, hi = -200;
		for (int i = 0; i < GR_W; i++) if (gr_v[i] > -200) { if (gr_v[i] < lo) lo = gr_v[i]; if (gr_v[i] > hi) hi = gr_v[i]; }
		if (hi > lo) { gr_lo = lo - 5; gr_hi = hi + 5 > gr_lo + 20 ? hi + 5 : gr_lo + 20; graph_frame(); }
	}
	graph_labels();			// last, so the trace column cannot cut the scale numbers
}

// ---- Tone: which CTCSS tone or DCS code the other station sends; OK keeps it ----
// (Copyright (C) 2026 Manuel - EA7JRS.) It tried the 50 tones one after another with the chip's tone squelch, which
// seldom got there in a short transmission, and knew no DCS. Now the flat discriminator audio goes to tonefind.c (the
// detector of the APRS LoRa+ app), which names the tone or the code in a second or two. Nothing is heard meanwhile.
// OK keeps what was found as the receive and the transmit tone or code (Settings > FM > CTCSS / DCS for one way only).
// saved.x[45] bit 0: DCS audio upside down (1.5: x[9] is a P25 scan system).
static uint32_t ts_ms;
static int ts_dbm = -160;
static void tone_draw(int full)
{
	char t[80], *p;
	if (full) {
		app_title("Tone");
		gfx_round(CARD_X, 52, CARD_W, 150, 14, C_CARD, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 222, "OK: keep (receive and transmit)", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 238, "Back: leave it   *: again", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 254, "#: DCS the other way up", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 286, "Nothing is heard while it listens", C_DIM, C_BG);
	}
	gfx_fill(12, 56, 198, 142, C_CARD);
	p = put_freq(t, rv.hz, 4); put_s(p, " MHz");
	gfx_text_c(&f_small, SAFE_W / 2, 60, t, C_DIM, C_CARD);
	if (tonefind.kind == 1) {
		gfx_text_c(&f_small, SAFE_W / 2, 92, "CTCSS found", C_GREEN, C_CARD);
		p = put_s(t, v_ctcss[tonefind.index]); put_s(p, " Hz");
		gfx_text_c(&f_big, SAFE_W / 2, 116, t, C_TEXT, C_CARD);
	} else if (tonefind.kind == 2) {
		gfx_text_c(&f_small, SAFE_W / 2, 92, "DCS found", C_GREEN, C_CARD);
		p = put_s(t, "D"); *p++ = (char)('0' + (tonefind.value >> 6)); *p++ = (char)('0' + ((tonefind.value >> 3) & 7)); *p++ = (char)('0' + (tonefind.value & 7)); *p++ = tonefind.inverted ? 'I' : 'N'; *p = 0;
		gfx_text_c(&f_big, SAFE_W / 2, 116, t, C_TEXT, C_CARD);
	} else if (ts_dbm < -112) {
		gfx_text_c(&f_small, SAFE_W / 2, 110, "Waiting for a signal", C_DIM, C_CARD);
	} else {
		gfx_text_c(&f_small, SAFE_W / 2, 92, "Listening", C_ORANGE, C_CARD);
		gfx_text_c(&f_small, SAFE_W / 2, 120, tonefind.windows >= 3 ? "No tone or code so far" : "Have them talk", C_DIM, C_CARD);
	}
	{	// the signal, as a bar from -125 to -65 dBm
		int w = (ts_dbm + 125) * 3; if (w < 0) w = 0; if (w > 180) w = 180;
		gfx_fill(20, 168, 180, 5, C_GROUP); gfx_fill(20, 168, w, 5, tonefind.kind ? C_GREEN : C_CYAN);
		p = put_fix(t, ts_dbm, 0); put_s(p, " dBm");
		gfx_text_c(&f_tiny, SAFE_W / 2, 178, t, C_DIM, C_CARD);
	}
	{	// what each of the two hears, small (a photo of this line tells why, if the result is wrong)
		static const char hx[] = "0123456789ABCDEF"; char t[48], *p = t; uint16_t a = rf_reg(0x68), b = rf_reg(0x69);
		p = put_s(p, "chip "); for (int s = 12; s >= 0; s -= 4) *p++ = hx[a >> s & 15]; *p++ = ' '; for (int s = 12; s >= 0; s -= 4) *p++ = hx[b >> s & 15];
		p = put_s(p, "  audio "); p = put_s(p, tonefind.heard ? v_ctcss[tonefind.heard] : "-"); *p++ = ' '; p = put_fix(p, tonefind.hshare, 0); *p++ = '%'; *p = 0;
		gfx_fill(0, 268, SAFE_W, 14, C_BG); gfx_text_c(&f_tiny, SAFE_W / 2, 270, t, C_GROUP, C_BG);
	}
}
static int tone_active; static int tone_from_mr, tone_zone, tone_index;	// 1.8 (#241): the channel it was opened on
#ifdef GALENA_SIM
void ui_demo_tone(int *k, int *i, int *inv, unsigned *v) { *k = tonefind.kind; *i = tonefind.index; *inv = tonefind.inverted; *v = tonefind.value; }	// tests: what the finder has
#endif
static uint16_t ts_code; static uint8_t ts_known, ts_yes; static uint32_t ts_ask_ms;
static void tone_open(void)
{
	tone_active = 1;
	tone_from_mr = !radio_is_vfo(); tone_zone = radio_zone(); tone_index = radio_index();
	if (tone_from_mr) radio_vfo(rv.hz);	// the VFO on this frequency: its tone is ours to change
	ts_ms = 0; ts_dbm = -160;
	ts_code = 0; ts_known = 0; ts_yes = 0; ts_ask_ms = 0;
	// 1.8: the discriminator audio comes the other way up on the classic RF section (A), so the user's own
	// "DCS upside down" bit (saved.x[45] bit 0) only turns DCS after the section's way is taken into account.
	tonefind_dcs_swap = (uint8_t)((saved.x[45] & 1) ^ (rf.section == 'A'));
	radio_tone_find(1);
	rf_sub_scan(1);
}
static void tone_tick(uint32_t ms)
{
	static uint8_t shown, shown_inv; static uint16_t shown_w, shown_v;
	if (!tonefind.kind && ts_code) { rf_dcs_probe(0); ts_code = 0; ts_yes = 0; ts_ask_ms = 0; if (ts_known != 2) ts_known = 0; }
	if (tonefind.kind == 2 && !ts_known) {	// which way up is it? three answers running from the chip, or 2 s without one
		if (ts_code != tonefind.value) { ts_code = tonefind.value; ts_yes = 0; ts_ask_ms = 0; rf_dcs_probe(ts_code); }
		int a = rf_dcs_probe_read(); if (tonefind.inverted) a = -a;
		if (a > 0) ts_yes = (int8_t)(ts_yes > 0 ? ts_yes + 1 : 1); else if (a < 0) ts_yes = (int8_t)(ts_yes < 0 ? ts_yes - 1 : -1);
		if (ts_yes <= -3) { tonefind_dcs_swap ^= 1; tonefind_dcs_turn(); tonefind_restart(); }
		if (ts_yes >= 3 || ts_yes <= -3 || (ts_ask_ms += ms) > 2000) { ts_known = 1; ts_code = tonefind.value; rf_dcs_probe(0); tone_draw(0); }
	} else if (ts_known == 1 && tonefind.kind == 2 && tonefind.value != ts_code) ts_known = 0;	// another code: asked again
	if ((ts_ms += ms) < 250) return;
	ts_ms = 0;
	// test7: what the radio chip itself reads (rf_sub_scan), the same answer three times: it is the result. The audio's
	// reading stays as the second opinion (and the only one if the chip says nothing here)
	static uint16_t ck_last; static uint8_t ck_n;
	if (!ts_code) {
		uint16_t v = 0, key = 0; int k = 0, idx = 0, inv = 0;
		rf_sub_scan(1);
		if (radio_tone_signal()) k = rf_sub_scan_read(&v);
		if (k == 1) {
			int bd = 11; idx = 0;
			for (int i = 1; i <= 50; i++) { int e = (int)tonefind_ctcss[i] - (int)v; if (e < 0) e = -e; if (e < bd) { bd = e; idx = i; } }
			if (!idx) k = 0;
		} else if (k == 2) {
			idx = -1;
			for (int pass = 0; pass < 2 && idx < 0; pass++, v ^= 0xFFF)
				if ((v >> 9) == 4) for (int i = 0; i < 104; i++) if (tonefind_dcs[i] == (v & 0x1FF)) { idx = i; inv = pass; break; }
			if (idx < 0) k = 0;
		}
		key = (uint16_t)(k << 12 | inv << 8 | (idx & 0xFF));
		if (k && key == ck_last) { if (ck_n < 9) ck_n++; } else { ck_last = key; ck_n = (uint8_t)(k ? 1 : 0); }
		if (k && ck_n >= 3) {
			tonefind.chip = 1; tonefind.kind = (uint8_t)k; tonefind.index = (uint8_t)idx; tonefind.inverted = (uint8_t)inv;
			tonefind.value = k == 1 ? tonefind_ctcss[idx] : tonefind_dcs[idx];
			if (k == 2) { ts_known = 1; ts_code = 0; }	// the chip read the word itself: its way up is known
		}
	}
	int d = rf_level();
	if (d != ts_dbm || tonefind.kind != shown || tonefind.windows != shown_w || tonefind.value != shown_v || tonefind.inverted != shown_inv) { ts_dbm = d; shown = tonefind.kind; shown_w = tonefind.windows; shown_v = tonefind.value; shown_inv = tonefind.inverted; tone_draw(0); }
}
static void tone_set(int tx, int rx, uint8_t v) { settings[tx].v = settings[rx].v = v; *slot(tx) = *slot(rx) = v; }
static void tone_leave(int keep)
{
	if (!tone_active) return;					// H2: already left (a cable write, PTT, the Back key): do not select the old channel again
	tone_active = 0;
	int kind = tonefind.kind, index = tonefind.index, inv = tonefind.inverted;
	radio_tone_find(0);
	if (!keep || !kind) { if (tone_from_mr) radio_select(tone_zone, tone_index); return; }	// 1.8: back to the channel (#241)
	if (kind == 1) { tone_set(SET_DCS, SET_RDCS, 0); tone_set(SET_TONE, SET_RTONE, (uint8_t)index); radio_set_tone(ctcss[index]); radio_set_rtone(ctcss[index]); }
	else { tone_set(SET_TONE, SET_RTONE, 0); tone_set(SET_DCS, SET_RDCS, (uint8_t)(index + 1 + (inv ? 104 : 0))); settings_apply(SET_DCS); settings_apply(SET_RDCS); }
	settings_dirty();
}
void ui_tone_screen_off(void) { if (tone_active) tone_leave(0); }	// 1.8: the screen went dark: put the channel and squelch back
void ui_tone_pc_write(void) { if (tone_active) tone_leave(0); }	// 1.8: a cable write: the finder lets go
// H1: a wake from dark with the Tone app still shown starts the finder again (the chip's tone scan,
// the audio listen), so its ticks do not fall on the restored channel while the panel was off.
void ui_wake_screen(void) { if (screen == S_APP && app_id == A_TONE && !tone_active) tone_open(); }
int ui_tone_swap(void) { return tonefind_dcs_swap; }	// tests: the DCS way up in use
static void tone_key(int k)
{
	if (k == K_STAR) { tonefind_reset(); ts_code = 0; ts_known = 0; }
	else if (k == K_HASH) { saved.x[45] ^= 1; tonefind_dcs_swap ^= 1; settings_dirty(); tonefind_reset(); ts_known = 2; ts_code = 0; toast(saved.x[45] & 1 ? "DCS read upside down" : "DCS read as it comes"); }
	else return;
	tone_draw(0);
}

static void cwb_draw(int full); static void cwb_key_in(int k); static uint8_t mo_page;	// (cwb.inc: the CW beacon, the app's second page)
// ---- Morse: type a message; OK plays it here (practice), # sends it on the air (FM, a 700 Hz tone);
// * a practice group: five random letters played, shown after ----
static char mo_txt[33]; static int mo_n, mo_tap = -1, mo_tapi, mo_wpm = 15; static uint32_t mo_tap_ms;
static char mo_quiz[8]; static int mo_show;
static const char *const mo_code[36] = { ".-", "-...", "-.-.", "-..", ".", "..-.", "--.", "....", "..", ".---", "-.-",
	".-..", "--", "-.", "---", ".--.", "--.-", ".-.", "...", "-", "..-", "...-", ".--", "-..-", "-.--", "--..",
	"-----", ".----", "..---", "...--", "....-", ".....", "-....", "--...", "---..", "----." };
static void morse_draw(int full)
{
	char t[80], *p;
	if (mo_page) { cwb_draw(full); return; }
	if (full) {
		app_title("Morse");
		gfx_text_c(&f_tiny, SAFE_W / 2, 286, "Down: CW beacon and fox", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 254, "OK: play here   #: send on air", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, "*: practice   P1 P2: speed   Back: del", C_DIM, C_BG);
	}
	gfx_round(CARD_X, 52, CARD_W, 190, 14, C_CARD, C_BG);
	p = put_u(t, (uint32_t)mo_wpm, 1, ' '); put_s(p, " words a minute");
	gfx_text_c(&f_small, SAFE_W / 2, 60, t, C_DIM, C_CARD);
	text_fit(&f_med, 16, 92, mo_n ? mo_txt : "Type a message", mo_n ? C_TEXT : C_DIM, C_CARD, 206);
	if (mo_n) {				// the code of the last letter, as dots and dashes
		char c = mo_txt[mo_n - 1]; int k = c >= 'A' && c <= 'Z' ? c - 'A' : c >= '0' && c <= '9' ? 26 + c - '0' : -1;
		if (k >= 0) gfx_text_c(&f_big, SAFE_W / 2, 130, mo_code[k], C_YELLOW, C_CARD);
	}
	if (mo_quiz[0]) gfx_text_c(&f_med, SAFE_W / 2, 196, mo_show ? mo_quiz : "? ? ? ? ?", mo_show ? C_GREEN : C_DIM, C_CARD);
}
static int morse_send(const char *s, int air)	// plays (air: keys the radio, a tone instead of the mic); 0 refused
{
	uint32_t dot = 1200 / (uint32_t)mo_wpm;
	if (air && radio_digital()) { toast("Morse needs an FM channel"); return 0; }	// WaveX 1.8 (c245d15) test10: it keyed up the DMR talk group
	if (air) { if (!radio_ptt(1)) { toast(radio_tx_why()); return 0; } delay_ms(300); }
	for (; *s; s++) {
		wd_feed();		// 1.5: a long text at 5 wpm takes longer than the watchdog's 4 s (Settings > Watchdog)
		if (*s == ' ') { delay_ms(dot * 7); continue; }
		int k = *s >= 'A' && *s <= 'Z' ? *s - 'A' : *s >= '0' && *s <= '9' ? 26 + *s - '0' : -1;
		if (k < 0) continue;
		for (const char *c = mo_code[k]; *c; c++) {
			wd_feed();
			uint32_t len = *c == '-' ? dot * 3 : dot;
			if (air) { c7_tone(700); delay_ms(len); c7_tone(0); delay_ms(dot); }
			else { beep_tone(700, len); beep_tone(0, dot); }
		}
		if (air) delay_ms(dot * 2); else beep_tone(0, dot * 2);
	}
	if (air) { delay_ms(200); radio_ptt(0); } else beep_done();
	return 1;
}
static void morse_key(int k)
{
	if (mo_page) { cwb_key_in(k); return; }
	if (k == K_DOWN || k == K_UP) { mo_tap = -1; mo_page = 1; cwb_draw(1); return; }
	if (k >= K_0 && k <= K_9) {
		static const char *const mt[10] = { " 0", "1", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9" };
		int d = k - K_0, n = (int)strlen(mt[d]);
		if (d == mo_tap && mo_tap_ms < 1000 && mo_n) { mo_tapi = (mo_tapi + 1) % n; mo_txt[mo_n - 1] = mt[d][mo_tapi]; }
		else if (mo_n < 32) { mo_tapi = 0; mo_txt[mo_n++] = mt[d][0]; mo_txt[mo_n] = 0; }
		mo_tap = d; mo_tap_ms = 0; morse_draw(0); return;
	}
	mo_tap = -1;
	if (k == K_P1 || k == K_P2) { mo_wpm = k == K_P2 ? (mo_wpm < 30 ? mo_wpm + 1 : 30) : (mo_wpm > 5 ? mo_wpm - 1 : 5); morse_draw(0); return; }
	if (k == K_OK && mo_n) { morse_send(mo_txt, 0); return; }
	if (k == K_HASH && mo_n) { morse_send(mo_txt, 1); morse_draw(1); return; }
	if (k == K_STAR) {			// practice: listen first, then * again shows them
		if (mo_quiz[0] && !mo_show) { mo_show = 1; morse_draw(0); return; }
		for (int i = 0; i < 5; i++) mo_quiz[i] = (char)('A' + (board_ticks() >> (3 + i * 3)) % 26);
		mo_quiz[5] = 0; mo_show = 0; morse_draw(0);
		char g[12]; int n = 0; for (int i = 0; i < 5; i++) { g[n++] = mo_quiz[i]; } g[n] = 0;
		morse_send(g, 0);
		return;
	}
}
static int morse_back(void) { if (!mo_n) return 0; mo_txt[--mo_n] = 0; morse_draw(0); return 1; }

// G38. Only the changing fields need repainting while the pump runs.
static void tetra_draw(int full)
{
	tetra_view_t *v = tetra_view();
	char t[48], *p;
	int x = SAFE_W / 2;
	if (!v) return;
	if (full) {
		app_title(v->direct ? "TETRA direct" : "TETRA trunked");
		p = put_freq(t, rv.hz, 5); put_s(p, " MHz");
		gfx_text_c(&f_small, x, 51, t, C_TEXT, C_BG);
		gfx_round(CARD_X, 77, CARD_W, 132, 12, C_CARD, C_BG);
		gfx_text_c(&f_small, x, 219, "Receive only", C_CYAN, C_BG);
		gfx_text_c(&f_small, x, 241, "No audio", C_DIM, C_BG);
		gfx_text_c(&f_tiny, x, 270, "OK changes mode", C_DIM, C_BG);
		gfx_text_c(&f_tiny, x, 288, "# flips polarity", C_DIM, C_BG);
	}
	gfx_fill(14, 83, SAFE_W - 28, 120, C_CARD);
	const char *state = !v->available ? "Input unavailable" : !v->rate ? "Measuring rate" :
		v->rate < 24000 || v->rate > 36000 ? "Check sample rate" : !v->locked ? "Searching" :
		v->encrypted ? "Encrypted" : "Synchronized";
	gfx_text_c(&f_small, x, 84, state, v->locked ? C_GREEN : C_ORANGE, C_CARD);
	p = put_u(t, v->rate, 1, ' '); p = put_s(p, " Hz  Lost "); put_u(p, v->drops, 1, ' ');
	gfx_text_c(&f_tiny, x, 111, t, C_DIM, C_CARD);
	p = put_s(t, "Network "); p = put_u(p, v->mcc, 1, ' '); *p++ = '/'; put_u(p, v->mnc, 1, ' ');
	gfx_text_c(&f_tiny, x, 131, v->locked ? t : "Network unknown", C_TEXT, C_CARD);
	p = put_u(t, v->source, 1, ' '); p = put_s(p, " to "); put_u(p, v->destination, 1, ' ');
	gfx_text_c(&f_tiny, x, 151, v->locked && v->destination ? t : "No call details", C_TEXT, C_CARD);
	p = put_s(t, v->polarity < 0 ? "- " : "+ "); p = put_s(p, "CRC "); p = put_u(p, v->good, 1, ' ');
	*p++ = '/'; put_u(p, v->bad, 1, ' ');
	gfx_text_c(&f_tiny, x, 176, t, C_DIM, C_CARD);
	p = put_s(t, "Overruns "); put_u(p, v->overruns, 1, ' '); p = put_s(p, " Drops "); put_u(p, v->dropped, 1, ' ');
	gfx_text_c(&f_tiny, x, 201, t, C_DIM, C_CARD);
}
