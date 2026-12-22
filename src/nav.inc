// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32, APRS+: the compass and GO TO, as the COMPASS page of the APRS LoRa+ tracker, with the dial of the project. The second page of the GPS app
// (Up / Down). The rose turns so that your course is at the top (#: north at the top); with a destination (GO TO on an
// APRS station's card or on a waypoint) an arrow points at it, with the distance, the bearing, how much to turn and the
// time left at the speed you are closing. The radio has no magnetometer: the heading is the GPS course, so it is the
// one of the last movement when you stand still. Included by ui.c.

static uint8_t nav_kind;		// 0 no destination, 1 an APRS station (followed as it moves), 2 a waypoint
static uint8_t nav_north, nav_arrived, nav_mag;	// nav_mag: courses and bearings from magnetic north
static char nav_name[12];
static int32_t nav_la, nav_lo;
static int nav_last = -1;		// what the rose shows (so it is only drawn again when it changes)

static void nav_goto(int kind, const char *name, int32_t la, int32_t lo)
{
	nav_kind = (uint8_t)kind; nav_la = la; nav_lo = lo; nav_arrived = 0;
	int n = 0; while (name[n] && n < 11) { nav_name[n] = name[n]; n++; } nav_name[n] = 0;
	gps_page = 1; open_app(A_GPS);
}
static uint32_t nav_metres(void) { return geo_metres_e5(gps.lat_e5, gps.lon_e5, nav_la, nav_lo); }
// The magnetic declination where you are (WMM, geo.h), in tenths of a degree, + east: worked out again when you have
// moved a quarter of a degree or the date changes
static int nav_decl10(void)
{
	static int32_t at_la = 0x7FFFFFFF, at_lo; static uint8_t at_day; static int16_t d10;
	if (!(gps.fix || gps.had_fix)) return 0;
	int32_t dla = gps.lat_e5 - at_la, dlo = gps.lon_e5 - at_lo;
	if (at_la == 0x7FFFFFFF || dla > 25000 || dla < -25000 || dlo > 25000 || dlo < -25000 || at_day != gps.day) {
		double y = gps.have_time ? wmm_year(2000 + gps.year, gps.month, gps.day) : 2027.0;
		double d = wmm_declination(gps.lat_e5 / 1e5, gps.lon_e5 / 1e5, gps.alt_ok ? gps.alt_dm / 10000.0 : 0.0, y) * 10.0;
		d10 = (int16_t)(d < 0 ? d - 0.5 : d + 0.5);
		at_la = gps.lat_e5; at_lo = gps.lon_e5; at_day = gps.day;
	}
	return d10;
}
// a point at so many degrees from the top, r from the centre and `side` to the right of that ray
static void nav_at(int cx, int cy, int deg, int r, int side, int *x, int *y)
{
	double t = deg * M_PI_D / 180.0, ux = m_sin(t), uy = -m_cos(t);
	double fx = r * ux - side * uy, fy = r * uy + side * ux;
	*x = cx + (int)(fx + (fx < 0 ? -0.5 : 0.5)); *y = cy + (int)(fy + (fy < 0 ? -0.5 : 0.5));
}
static void nav_tri(int x0, int y0, int x1, int y1, int x2, int y2, color_t c)	// a filled triangle, row by row
{
	int t;
	if (y0 > y1) { t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }
	if (y1 > y2) { t = y1; y1 = y2; y2 = t; t = x1; x1 = x2; x2 = t; }
	if (y0 > y1) { t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }
	for (int y = y0; y <= y2; y++) {
		int xa = y2 == y0 ? x0 : x0 + (x2 - x0) * (y - y0) / (y2 - y0);
		int xb = y < y1 ? (y1 == y0 ? x1 : x0 + (x1 - x0) * (y - y0) / (y1 - y0)) : (y2 == y1 ? x1 : x1 + (x2 - x1) * (y - y1) / (y2 - y1));
		if (xa > xb) { t = xa; xa = xb; xb = t; }
		gfx_fill(xa, y, xb - xa + 1, 1, c);
	}
}
// The dial of the APRS LoRa+ project (the rotor dial of the app, the Display and sat-aprs): dark, ticks every 5 degrees,
// numbers every 30, a red N; a two-tone blue needle with a grey counterweight (your course); the destination in amber,
// a dashed line and an index on the rim. The same colours whatever the theme.
#define NV_FACE	RGB(0x0B, 0x16, 0x26)
#define NV_RIM	RGB(0x33, 0x41, 0x55)
#define NV_RING	RGB(0x1E, 0x29, 0x3B)
#define NV_MAJ	RGB(0xE2, 0xE8, 0xF0)
#define NV_MID	RGB(0x94, 0xA3, 0xB8)
#define NV_MIN	RGB(0x47, 0x55, 0x69)
#define NV_N	RGB(0xF8, 0x71, 0x71)
#define NV_AMB	RGB(0xFB, 0xBF, 0x24)
#define NV_B1	RGB(0x7D, 0xD3, 0xFC)
#define NV_B2	RGB(0x02, 0x84, 0xC7)
static void nav_dial(int cx, int cy, int r, int rot, int hdg, int moving, int brg, int live)
{
	int x0, y0, x1, y1, x2, y2;
	circle(cx, cy, 2 * r + 4, NV_RIM, C_BG); circle(cx, cy, 2 * r, NV_FACE, NV_RIM);
	for (int a = 0; a < 360; a += 4) { nav_at(cx, cy, a, r * 58 / 100, 0, &x0, &y0); gfx_fill(x0, y0, 1, 1, NV_RING); }
	for (int a = 0; a < 360; a += 5) {
		int major = a % 30 == 0, mid = a % 10 == 0;
		nav_at(cx, cy, a - rot, r - 2, 0, &x0, &y0); nav_at(cx, cy, a - rot, r - (major ? 11 : mid ? 8 : 5), 0, &x1, &y1);
		line(x0, y0, x1, y1, major ? 2 : 1, major ? NV_MAJ : mid ? NV_MID : NV_MIN);
	}
	for (int a = 0; a < 360; a += 30) {
		nav_at(cx, cy, a - rot, r - 22, 0, &x0, &y0);
		if (a % 90 == 0) { static const char *const nesw[4] = { "N", "E", "S", "W" }; gfx_text_c(&f_small, x0, y0 - 9, nesw[a / 90], a ? RGB(0xF1, 0xF5, 0xF9) : NV_N, NV_FACE); }
		else { char d[4]; *put_u(d, (uint32_t)a, 1, ' ') = 0; tiny_num(x0 - (a < 100 ? 3 : 5), y0 - 2, d, NV_MID); }
	}
	if (brg >= 0) {			// the destination: a dashed line and an index on the rim
		color_t c = live ? NV_AMB : gfx_blend(NV_AMB, NV_FACE, 7);
		for (int k = 10; k < r - 14; k += 7) { nav_at(cx, cy, brg - rot, k, 0, &x0, &y0); nav_at(cx, cy, brg - rot, k + 3, 0, &x1, &y1); line(x0, y0, x1, y1, 2, c); }
		nav_at(cx, cy, brg - rot, r - 12, 0, &x0, &y0); nav_at(cx, cy, brg - rot, r + 1, -6, &x1, &y1); nav_at(cx, cy, brg - rot, r + 1, 6, &x2, &y2);
		nav_tri(x0, y0, x1, y1, x2, y2, c);
	}
	if (hdg >= 0) {			// the needle: your course (dimmed when it is the one of the last movement)
		int a = hdg - rot;
		color_t b1 = moving ? NV_B1 : gfx_blend(NV_B1, NV_FACE, 7), b2 = moving ? NV_B2 : gfx_blend(NV_B2, NV_FACE, 7);
		nav_at(cx, cy, a, 0, -4, &x0, &y0); nav_at(cx, cy, a, -(r * 32 / 100), 0, &x1, &y1); nav_at(cx, cy, a, 0, 4, &x2, &y2);
		nav_tri(x0, y0, x1, y1, x2, y2, NV_MIN);
		nav_at(cx, cy, a, r * 80 / 100, 0, &x1, &y1);
		nav_at(cx, cy, a, 0, -5, &x0, &y0); nav_tri(x0, y0, x1, y1, cx, cy, b1);
		nav_at(cx, cy, a, 0, 5, &x0, &y0); nav_tri(x0, y0, x1, y1, cx, cy, b2);
	}
	circle(cx, cy, 14, NV_B1, NV_FACE); circle(cx, cy, 10, RGB(0x0F, 0x17, 0x2A), NV_B1); circle(cx, cy, 4, NV_B1, NV_FACE);
}
// 1.5: each figure painted once with its background (it was cleared first, a blink every second: issue #74)
static void nav_corner(int k, const char *lab, const char *val, color_t c)	// 0 top left, 1 top right, 2 bottom left, 3 bottom right
{
	int right = k & 1, yl = k < 2 ? 49 : 195, yv = k < 2 ? 64 : 176, lw = k < 2 ? 68 : 54, x = right ? SAFE_W - lw : 0;
	gfx_text_box(&f_tiny, x, yl, lw, 15, right ? lw - 4 - gfx_text_w(&f_tiny, lab) : 4, 0, lab, C_DIM, C_BG);
	gfx_text_box(&f_small, right ? SAFE_W - 50 : 0, yv, 50, 19, right ? 46 - gfx_text_w(&f_small, val) : 4, 0, val, c, C_BG);
}
static void nav_row(int i, const char *lab, const char *val, color_t c)
{
	int y = 215 + i * 18;
	gfx_item_t it[2] = { { &f_small, 16, (int16_t)y, C_DIM, lab }, { &f_small, (int16_t)(204 - gfx_text_w(&f_small, val)), (int16_t)y, c, val } };
	gfx_text_panel(12, y, 198, 18, C_CARD, it, 2);
}
static void nav_var(char *t, int pos, int d10)	// "1.2 W" (WMM)
{
	if (!pos) { put_s(t, "--"); return; }
	int a = d10 < 0 ? -d10 : d10;
	char *p = put_u(t, (uint32_t)a / 10, 1, ' '); *p++ = '.'; p = put_u(p, (uint32_t)a % 10, 1, '0'); put_s(p, d10 < 0 ? " W" : " E");
}
static void nav_draw(int full)
{
	char t[80], *p;
	const int cx = SAFE_W / 2, cy = 129, r = 72;
	if (nav_kind == 1)		// an APRS station: where it is now
		for (int i = 0; i < nstations; i++) if (!strcmp(stations[i].call, nav_name) && stations[i].lat_e5 != 0x7FFFFFFF) { nav_la = stations[i].lat_e5; nav_lo = stations[i].lon_e5; }
	if (full) {
		if (nav_kind) { p = put_s(t, "TO "); put_s(p, nav_name); app_title(t); } else app_title("Compass");
		gfx_round(CARD_X, 211, CARD_W, 80, 14, C_CARD, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 294, nav_kind ? "#: N up  0: true/mag  *: end" : "Up Dn: GPS  #: N up  0: true/mag", C_DIM, C_BG);
		nav_last = -1;
	}
	int pos = gps.fix || gps.had_fix;
	int decl10 = nav_decl10(), shift = nav_mag ? (decl10 + (decl10 < 0 ? -5 : 5)) / 10 : 0;	// true to the north chosen
	int hdg = gps.hdg_conf ? ((gps.hdg10 + 5) / 10 - shift + 720) % 360 : -1;	// (EA7JRS: filtered, gps.c; slow: from the movement)
	int moving = gps.fix && gps.speed_kmh10 > 0;
	int rot = nav_north || hdg < 0 ? 0 : hdg;	// what is at the top
	int brg = -1; uint32_t m = 0;
	if (nav_kind && pos) { brg = (wp_bearing(nav_la, nav_lo) - shift + 720) % 360; m = nav_metres(); }
	int dbrg = brg >= 0 && m < 30 ? -1 : brg;	// there: no direction to show
	int key = rot | (hdg + 1) << 9 | (dbrg + 1) << 18 | moving << 28 | (nav_north && hdg >= 0) << 29;
	// The dial is redrawn whole when the course changes, each second on the move, and that long drawing kept the
	// processor from the digital voice decoder, so frames were made up quieter (GitHub bug 35, OE1PNN: the receiver
	// quieter with the compass open). While a signal is heard the dial waits; the figures go on
	if (key != nav_last && (full || !rv.rx || nav_last < 0)) {
		nav_last = key;
		nav_dial(cx, cy, r, rot, hdg, moving, dbrg, gps.fix);
		if (!pos) gfx_text_c(&f_small, cx, cy + 14, "Needs a GPS fix", C_ORANGE, NV_FACE);
		else if (hdg < 0) {		// 1.5 (GitHub #75): say what gives a heading (the radio has no magnetic compass)
			gfx_text_c(&f_tiny, cx, cy - 20, "No heading yet:", NV_AMB, NV_FACE);
			gfx_text_c(&f_tiny, cx, cy + 12, "move a bit", NV_AMB, NV_FACE);
		}
	}
	// the figures: four in the corners of the dial, the rest on the card
	static const char *const su[3] = { "SPD km/h", "SPD kn", "SPD mph" };
	int u = ui_units();
	color_t vc = gps.fix ? C_TEXT : C_DIM;
	if (hdg < 0) put_s(t, "---"); else *put_u(t, (uint32_t)hdg, 3, '0') = 0;
	nav_corner(0, nav_mag ? "COG M" : "COG T", t, moving ? NV_B1 : C_DIM);
	if (!gps.fix) put_s(t, "--");
	else if (u == 1) { uint32_t k = ((uint32_t)gps.speed_kmh10 * 540 + 500) / 1000; p = put_u(t, k / 10, 1, ' '); *p++ = '.'; *put_u(p, k % 10, 1, '0') = 0; }
	else *put_u(t, (u == 2 ? (uint32_t)gps.speed_kmh10 * 621 / 1000 + 5 : (uint32_t)gps.speed_kmh10 + 5) / 10, 1, ' ') = 0;
	nav_corner(1, su[u], t, vc);
	if (!nav_kind) {
		if (gps.fix && gps.alt_ok) *put_fix(t, u == 2 ? gps.alt_dm * 328 / 1000 : gps.alt_dm / 10, 0) = 0; else put_s(t, "--");
		nav_corner(2, u == 2 ? "ALT ft" : "ALT m", t, vc);
		{ int e = gps_error_m();	// EA7JRS: the likely error, in metres (feet), from the HDOP and the average
		if (e) *put_u(t, (uint32_t)(u == 2 ? e * 328 / 100 : e), 1, ' ') = 0; else put_s(t, "--");
		nav_corner(3, u == 2 ? "ERR ft" : "ERR m", t, gps.hdop10 > 50 ? C_RED : gps.hdop10 > 20 ? C_ORANGE : gps.avg_n >= 10 ? C_GREEN : vc); }
		if (pos) geo_locator(gps.lat_e5, gps.lon_e5, 6, t); else put_s(t, "--");
		nav_row(0, "Grid", t, vc);
		nav_var(t, pos, decl10); nav_row(1, "Variation", t, vc);
		nav_row(2, "Heading", hdg < 0 ? "move to get one" : !gps.hdg_live ? "last movement" : gps.hdg_conf == 2 ? "GPS course, +-5" : "slow, +-15", hdg < 0 ? C_ORANGE : gps.hdg_live && gps.hdg_conf == 2 ? C_GREEN : C_DIM);	// EA7JRS: how far to trust it	// 1.5: no magnetic compass, so the heading is the GPS course
		nav_row(3, "", "GO TO: APRS, Waypoints", C_DIM);
		return;
	}
	const char *du = "DST";
	if (!pos) { nav_corner(2, nav_mag ? "BRG M" : "BRG T", "---", C_DIM); nav_corner(3, "DST", "--", C_DIM); }
	else {
		if (dbrg < 0) put_s(t, "---"); else *put_u(t, (uint32_t)brg, 3, '0') = 0;
		nav_corner(2, nav_mag ? "BRG M" : "BRG T", t, gps.fix ? NV_AMB : C_DIM);
		if (u != 2 && m < 1000) { *put_u(t, m, 1, ' ') = 0; du = "DST m"; }
		else if (u == 2 && m < 300) { *put_u(t, m * 328 / 100, 1, ' ') = 0; du = "DST ft"; }
		else {
			uint32_t v = m / 100; v = u == 1 ? v * 540 / 1000 : u == 2 ? v * 621 / 1000 : v;
			if (v < 1000) { p = put_u(t, v / 10, 1, ' '); *p++ = '.'; *put_u(p, v % 10, 1, '0') = 0; } else *put_u(t, v / 10, 1, ' ') = 0;
			du = u == 1 ? "DST nm" : u == 2 ? "DST mi" : "DST km";
		}
		nav_corner(3, du, t, gps.fix ? NV_AMB : C_DIM);
	}
	if (m >= 60) nav_arrived = 0;
	int arrived = pos && gps.fix && m < 30;
	if (arrived && !nav_arrived) { nav_arrived = 1; toast("You have arrived"); }
	int d = 0, a = 0, vmg10 = 0, steer = pos && moving && hdg >= 0;
	if (steer) { d = (brg - hdg + 540) % 360 - 180; a = d < 0 ? -d : d; vmg10 = (int)(gps.speed_kmh10 * m_cos(d * M_PI_D / 180.0)); }
	if (arrived) nav_row(0, "Turn", "Arrived", C_GREEN);
	else if (!steer) nav_row(0, "Turn", "--", C_DIM);
	else {
		if (a < 5) put_s(t, "on course"); else { p = put_u(t, (uint32_t)a, 1, ' '); put_s(p, d < 0 ? " left" : " right"); }
		nav_row(0, a < 5 ? "Steer" : "Turn", t, a < 5 ? C_GREEN : a > 90 ? C_ORANGE : C_TEXT);
	}
	if (steer && vmg10 >= 10 && !arrived) {			// at the speed you are closing
		uint32_t min = (uint32_t)((uint64_t)m * 60 / ((uint64_t)vmg10 * 100));
		if (min < 100) { p = put_u(t, min ? min : 1, 1, ' '); put_s(p, " min"); }
		else { p = put_u(t, min / 60, 1, ' '); p = put_s(p, " h "); *put_u(p, min % 60, 2, '0') = 0; }
		nav_row(1, "Time left", t, C_TEXT);
		put_speed(t, (uint32_t)vmg10); nav_row(2, "Closing at", t, C_TEXT);
	} else {
		nav_row(1, "Time left", "--", C_DIM);
		nav_row(2, "Closing at", steer && !arrived ? "moving away" : "--", steer && !arrived ? C_ORANGE : C_DIM);
	}
	nav_var(t, pos, decl10); nav_row(3, "Variation", t, vc);
}
static void nav_key(int k)
{
	if (k == K_HASH) { nav_north ^= 1; nav_last = -1; nav_draw(0); toast(nav_north ? "North up" : "Course up"); }
	else if (k == K_STAR && nav_kind) { nav_kind = 0; nav_draw(1); toast("Destination cleared"); }
	else if (k == K_0) { nav_mag ^= 1; nav_last = -1; nav_draw(0); toast(nav_mag ? "Magnetic north" : "True north"); }
	else if (k == K_OK) { saved.x[134] = (uint8_t)((ui_units() + 1) % 3 + 1); settings_dirty(); nav_draw(0); }
}
