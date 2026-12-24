// SPDX-License-Identifier: GPL-3.0-or-later
// Weather app changes: Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: the Weather app, with four pages (P1 / P2):
//  - NOAA: the seven NOAA Weather Radio channels (WaveX zone, 5-11) with an S-meter each, the strongest first pick;
//    the one you listen to read every half second, the others one every 4 s while nothing is heard;
//  - Alerts: the SAME headers decoded (same.c), newest first: what, issued when, for how long, where, by whom;
//  - APRS: the weather stations heard on APRS, nearest first (anywhere in the world, not only where NOAA is);
//  - Area: up to four SAME county codes; with any set, only alerts for them sound (the others are kept, dimmed).
// A SAME header for you starts the weather alert screen (wx11.inc) with what it says. Included by ui.c.
#define WX_FIRST 4
#define WX_HIST 8
#define WX_CODES 4			// 1.5: saved.x[178..187], four codes of 20 bits (ui.c xbits)
enum { WXP_NOAA, WXP_ALERTS, WXP_APRS, WXP_AREA, WXP_N };
static int16_t wx_dbm[7];
static uint8_t wx_page, wx_i, wx_peek, wx_detail, wx_edit_n;
static char wx_edit[7];
static same_msg_t wx_hist[WX_HIST]; static uint8_t wx_hist_n, wx_hist_mine[WX_HIST];
static uint32_t wx_cur_age = 0xFFFFFFFFu;	// ms since the newest alert for you
static uint32_t wx_code(int k) { uint32_t v = xbits(178, 20 * k, 20); return v > 999999 ? 0 : v; }
static void wx_set_code(int k, uint32_t v) { xbits_set(178, 20 * k, 20, v > 999999 ? 0 : v); settings_dirty(); }
static int wx_ncodes(void) { int n = 0; for (int k = 0; k < WX_CODES; k++) n += wx_code(k) != 0; return n; }
static void wxalert_draw(void);	// (wx11.inc)
static void wxalert_enter(void);	// (wx11.inc) an alert shows: the screen, its app and its chime
static int sc_seg_of(int d)	// the home S-meter's segment of a level (S9 = -93 dBm, 6 dB an S point, 10 dB over S9); -1 under S1
{
	if (d >= -93) { int s = 8 + (d + 93) / 10; return s > 14 ? 14 : s; }
	int s = 8 - (-93 - d + 5) / 6;
	return s < 0 ? -1 : s;
}
static color_t wx_level_col(int lv) { return lv >= 3 ? C_RED : lv == 2 ? C_ORANGE : lv == 1 ? RGB(0xF2, 0xDE, 0x3E) : C_DIM; }
static const same_msg_t *wx_alert_msg(void) { return wx_cur_age < 15u * 60000u && wx_hist_n ? &wx_hist[0] : 0; }	// (wx11.inc)
static char *put_code(char *p, uint32_t v) { return put_u(p, v, 6, '0'); }
static char *wx_put_when(char *p, const same_msg_t *m)	// "14:05 UTC for 0:30"
{
	p = put_u(p, m->hh, 2, '0'); *p++ = ':'; p = put_u(p, m->mm, 2, '0'); p = put_s(p, " UTC, for ");
	p = put_u(p, m->dur_min / 60, 1, ' '); *p++ = ':'; return put_u(p, m->dur_min % 60, 2, '0');
}
static char *wx_put_where(char *p, const same_msg_t *m, int mine)	// "036047 +2" / "your area"
{
	if (mine && wx_ncodes()) return put_s(p, "your area");
	p = put_code(p, m->loc[0]);
	if (m->nloc_sent > 1) { p = put_s(p, " +"); p = put_u(p, m->nloc_sent - 1, 1, ' '); }
	return p;
}
static int wx_lines(const char *s, const font_t *f, int y, color_t c, color_t bg)	// centred, on two lines at the space that fits best; the next y
{
	char a[48]; int n = (int)strlen(s), best = -1, bw = 9999;
	if (n > 47) n = 47;
	memcpy(a, s, (size_t)n); a[n] = 0;
	int lh = f == &f_big ? 32 : f == &f_small ? 20 : 24;
	if (gfx_text_w(f, a) <= 196) { gfx_text_c(f, SAFE_W / 2, y, a, c, bg); return y + lh + 2; }
	for (int i = 1; i < n; i++) {		// the break that makes the wider line narrowest
		if (a[i] != ' ') continue;
		a[i] = 0; int w1 = gfx_text_w(f, a), w2 = gfx_text_w(f, a + i + 1); a[i] = ' ';
		int w = w1 > w2 ? w1 : w2;
		if (w < bw) { bw = w; best = i; }
	}
	if (best < 0 || bw > 196) return f == &f_small ? (gfx_text_c(f, SAFE_W / 2, y, a, c, bg), y + 24) : wx_lines(s, &f_small, y, c, bg);	// too wide: the smaller font
	a[best] = 0;
	gfx_text_c(f, SAFE_W / 2, y, a, c, bg); gfx_text_c(f, SAFE_W / 2, y + lh, a + best + 1, c, bg);
	return y + 2 * lh + 2;
}
// an alert in full, on a card or on the alert screen: what, from whom, when, where, the sender
static void wx_alert_body(const same_msg_t *m, int mine, int y, color_t fg, color_t bg)
{
	char t[48], *p;
	const char *nm = same_event_name(m->ev);
	if (!nm) { p = put_s(t, "SAME "); put_s(p, m->ev); nm = t; }
	y = wx_lines(nm, &f_med, y, fg, bg);
	const char *o = same_org_name(m->org);
	gfx_text_c(&f_small, SAFE_W / 2, y, o[0] ? o : m->org, fg, bg); y += 22;
	*wx_put_when(t, m) = 0; gfx_text_c(&f_small, SAFE_W / 2, y, t, fg, bg); y += 22;
	p = put_s(t, mine && wx_ncodes() ? "For your area" : m->nloc_sent == 1 ? "Area " : "Areas ");
	if (!(mine && wx_ncodes())) for (int i = 0; i < m->nloc && i < 3; i++) { if (i) *p++ = ' '; p = put_code(p, m->loc[i]); }
	if (m->nloc_sent > 3 && !(mine && wx_ncodes())) { p = put_s(p, " +"); p = put_u(p, m->nloc_sent - 3, 1, ' '); }
	*p = 0; gfx_text_c(&f_tiny, SAFE_W / 2, y, t, fg, bg); y += 16;
	p = put_s(t, "By "); put_s(p, m->sender); gfx_text_c(&f_tiny, SAFE_W / 2, y, t, fg, bg);
}
// ---- the pages ----
static void wx_page_title(void)
{
	static const char *const nm[WXP_N] = { "Weather", "Weather alerts", "APRS weather", "Alert area" };
	app_title(nm[wx_page]);
	gfx_fill(0, 286, SAFE_W, 24, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 290, "P1 P2: NOAA, alerts, APRS, area", C_DIM, C_BG);
}
static int wx_listening(int i) { return rv.hz == zone_chan(0, WX_FIRST + i)->rx; }
static void wx_noaa_row(int i)
{
	char t[16];
	int y = 54 + i * 28, sel = i == wx_i;
	color_t bg = sel ? C_SELBG : C_CARD;
	const chan_t *c = zone_chan(0, WX_FIRST + i);
	// 1.5: each part of the row painted once (it was cleared and drawn again every second: issue #74)
	char f[16];
	t[0] = 'W'; t[1] = 'X'; t[2] = (char)('1' + i); t[3] = 0;	// (the zone lists them in the NWS order: WX1 162.550 .. WX7 162.525)
	put_freq(f, c->rx, 3);
	{ gfx_item_t it[2] = { { &f_small, 16, (int16_t)(y + 4), SEL_TX(wx_listening(i) ? C_CYAN : C_TEXT, sel), t }, { &f_small, 56, (int16_t)(y + 4), SEL_TX(wx_listening(i) ? C_CYAN : C_DIM, sel), f } };
	  gfx_text_panel(10, y, 112, 27, bg, it, 2); }
	int d = wx_dbm[i], s = sc_seg_of(d);
	gfx_fill(122, y, 45, 9, bg); gfx_fill(122, y + 18, 45, 9, bg);
	for (int k = 0; k < 9; k++) { gfx_fill(122 + k * 5, y + 9, 4, 9, k <= s ? s_col[k] : gfx_blend(s_col[k], bg, 2)); gfx_fill(126 + k * 5, y + 9, 1, 9, bg); }
	char *p = t;
	if (d <= -160) put_s(p, "--");
	else { *p++ = 'S'; if (s <= 8) { *p++ = (char)('1' + (s < 0 ? -1 : s)); *p = 0; } else { *p++ = '9'; *p++ = '+'; put_u(p, (uint32_t)((s - 8) * 10), 1, ' '); } }
	gfx_text_box(&f_small, 167, y, 43, 27, 39 - gfx_text_w(&f_small, t), 4, t, SEL_TX(s >= 0 ? s_col[s < 14 ? s : 14] : C_DIM, sel), bg);
}
static void wx_noaa_draw(int full)
{
	if (full) {
		gfx_round(CARD_X, 50, CARD_W, 7 * 28 + 8, 12, C_CARD, C_BG);
		gfx_fill(0, 258, SAFE_W, 28, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 262, "OK: listen   Up Dn: change", C_DIM, C_BG);
	}
	for (int i = 0; i < 7; i++) wx_noaa_row(i);
}
static void wx_alerts_draw(int full)
{
	char t[48], *p;
	if (wx_detail) {
		gfx_round(CARD_X, 52, CARD_W, 200, 14, C_CARD, C_BG);
		const same_msg_t *m = &wx_hist[wx_i];
		wx_alert_body(m, wx_hist_mine[wx_i], 62, wx_hist_mine[wx_i] ? wx_level_col(same_event_level(m->ev)) : C_DIM, C_CARD);
		gfx_fill(0, 258, SAFE_W, 28, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 262, "Back: the list", C_DIM, C_BG);
		return;
	}
	(void)full;
	gfx_fill(0, 50, SAFE_W, 236, C_BG);
	if (!wx_hist_n) { empty_card_at(LIST_Y, IC_WEATHER, C_ORANGE, "No alerts yet", "SAME headers heard on NOAA", "show here"); }
	for (int i = 0; i < wx_hist_n && i < 5; i++) {
		const same_msg_t *m = &wx_hist[i];
		int y = 52 + i * 41, sel = i == wx_i;
		color_t bg = sel ? C_SELBG : C_CARD;
		gfx_round(CARD_X, y, CARD_W, 39, 10, bg, C_BG);
		const char *nm = same_event_name(m->ev);
		if (!nm) { p = put_s(t, "SAME "); put_s(p, m->ev); nm = t; }
		gfx_text(gfx_text_w(&f_small, nm) > 190 ? &f_tiny : &f_small, 16, y + 2, nm, SEL_TX(wx_hist_mine[i] ? wx_level_col(same_event_level(m->ev)) : C_DIM, sel), bg);	// (a long name smaller)
		p = wx_put_when(t, m); p = put_s(p, "  ");
		p = wx_hist_mine[i] ? wx_put_where(p, m, 1) : put_s(p, "not your area");
		*p = 0;
		gfx_text(&f_tiny, 16, y + 22, t, SEL_TX(C_DIM, sel), bg);
	}
	gfx_fill(0, 258, SAFE_W, 28, C_BG);
	if (wx_hist_n) gfx_text_c(&f_tiny, SAFE_W / 2, 262, "OK: the alert in full", C_DIM, C_BG);
}
static int wx_aprs_list(int16_t *out)	// the APRS weather stations, nearest first; how many
{
	int n = 0;
	int32_t la = gps.fix ? gps.lat_e5 : saved.last_lat, lo = gps.fix ? gps.lon_e5 : saved.last_lon;
	int pos = gps.fix || saved.last_lat != 0x7FFFFFFF;
	uint32_t d[NSTATIONS];
	for (int i = 0; i < nstations; i++) {
		const station_t *s = &stations[i];
		if (!(s->flags & ST_WX) || (s->flags & ST_KILLED)) continue;
		uint32_t m = pos && s->lat_e5 != 0x7FFFFFFF ? geo_metres_e5(la, lo, s->lat_e5, s->lon_e5) : 0xFFFFFFFFu;
		int j = n++;
		while (j > 0 && d[j - 1] > m) { d[j] = d[j - 1]; out[j] = out[j - 1]; j--; }
		d[j] = m; out[j] = (int16_t)i;
	}
	return n;
}
static void wx_aprs_draw(int full)
{
	char t[64], *p;
	int16_t ix[NSTATIONS]; int n = wx_aprs_list(ix);
	int32_t la = gps.fix ? gps.lat_e5 : saved.last_lat, lo = gps.fix ? gps.lon_e5 : saved.last_lon;
	(void)full;
	gfx_fill(0, 50, SAFE_W, 236, C_BG);
	if (!n) { char lt[32]; p = put_s(lt, "Listening on "); put_freq(p, radio_aprs_hz(), 3); empty_card_at(LIST_Y, IC_WEATHER, C_CYAN, "No APRS weather yet", lt, 0); }
	if (wx_i >= n) wx_i = (uint8_t)(n ? n - 1 : 0);
	int top = wx_i >= 5 ? wx_i - 4 : 0;
	for (int r = 0; r < 5 && top + r < n; r++) {
		const station_t *s = &stations[ix[top + r]];
		int y = 52 + r * 41, sel = top + r == wx_i;
		color_t bg = sel ? C_SELBG : C_CARD;
		gfx_round(CARD_X, y, CARD_W, 39, 10, bg, C_BG);
		gfx_text(&f_small, 16, y + 2, s->call, SEL_TX(C_TEXT, sel), bg);
		if (s->lat_e5 != 0x7FFFFFFF && (gps.fix || saved.last_lat != 0x7FFFFFFF)) {
			uint32_t m = geo_metres_e5(la, lo, s->lat_e5, s->lon_e5);
			p = put_dist10(t, (m + 50) / 100 > 99999 ? 99999 : (m + 50) / 100); *p++ = ' '; *put_u(p, (uint32_t)geo_bearing_e5(la, lo, s->lat_e5, s->lon_e5), 3, '0') = 0;
			gfx_text_r(&f_small, 206, y + 2, t, SEL_TX(C_DIM, sel), bg);
		}
		p = t;
		if (s->wx_temp != APRS_NOTEMP) {
			if (ui_units() == 2) {		// whole degrees, as APRS sends them (65 F went through 18.3 C and came back 64.9)
				int n = s->wx_temp * 18 + 3200, f = n >= 0 ? (n + 50) / 100 : -((-n + 50) / 100);
				if (f < 0) { *p++ = '-'; f = -f; }
				p = put_u(p, (uint32_t)f, 1, ' '); p = put_s(p, " F  ");
			} else { p = put_fix(p, s->wx_temp, 1); p = put_s(p, " C  "); }
		}
		if (s->wx_hum >= 0) { p = put_u(p, (uint32_t)s->wx_hum, 1, ' '); p = put_s(p, "%  "); }
		if (s->wx_wind != 255) {
			static const char *const c8[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
			if (!s->wx_wind) p = put_s(p, "calm  ");
			else { if (s->wx_dir >= 0) { p = put_s(p, c8[((s->wx_dir + 22) % 360) / 45]); *p++ = ' '; } p = put_speed(p, (uint32_t)s->wx_wind * 10); p = put_s(p, "  "); }
		}
		if (s->wx_press > 0) { p = put_u(p, (uint32_t)(s->wx_press + 5) / 10, 1, ' '); p = put_s(p, " hPa"); }
		*p = 0;
		gfx_text(&f_tiny, 16, y + 22, t[0] ? t : "weather station", SEL_TX(C_DIM, sel), bg);
	}
	gfx_fill(0, 258, SAFE_W, 28, C_BG);
	if (n) gfx_text_c(&f_tiny, SAFE_W / 2, 262, "OK: its APRS card", C_DIM, C_BG);
}
static void wx_area_draw(int full)
{
	char t[24];
	(void)full;
	gfx_fill(0, 50, SAFE_W, 236, C_BG);
	gfx_round(CARD_X, 52, CARD_W, WX_CODES * 30 + 8, 12, C_CARD, C_BG);
	for (int k = 0; k < WX_CODES; k++) {
		int y = 56 + k * 30, sel = k == wx_i;
		color_t bg = sel ? C_SELBG : C_CARD;
		gfx_fill(10, y, 200, 29, bg);
		char *p = put_s(t, "Code "); put_u(p, (uint32_t)k + 1, 1, ' ');
		gfx_text(&f_small, 16, y + 5, t, SEL_TX(C_DIM, sel), bg);
		if (sel && wx_edit_n) { memcpy(t, wx_edit, wx_edit_n); for (int i = wx_edit_n; i < 6; i++) t[i] = '_'; t[6] = 0; gfx_text_r(&f_med, 204, y + 2, t, SEL_TX(C_ORANGE, sel), bg); }
		else if (wx_code(k)) { *put_code(t, wx_code(k)) = 0; gfx_text_r(&f_med, 204, y + 2, t, SEL_TX(C_TEXT, sel), bg); }
		else gfx_text_r(&f_small, 204, y + 5, "none", SEL_TX(C_DIM, sel), bg);
	}
	int y = 56 + WX_CODES * 30 + 12;
	gfx_text_c(&f_small, SAFE_W / 2, y, wx_ncodes() ? "Only these sound" : "None: every alert sounds", wx_ncodes() ? C_GREEN : C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, y + 24, "Your county's 6-digit SAME code:", C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, y + 40, "weather.gov/nwr/counties", C_DIM, C_BG);
	gfx_fill(0, 258, SAFE_W, 28, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 262, "0-9: type   *: delete   #: clear", C_DIM, C_BG);
}
static void weather_draw(void)
{
	wx_page_title();
	if (wx_page == WXP_NOAA) wx_noaa_draw(1);
	else if (wx_page == WXP_ALERTS) wx_alerts_draw(1);
	else if (wx_page == WXP_APRS) wx_aprs_draw(1);
	else wx_area_draw(1);
}
static void weather_open(void)
{
	toast("Finding your station...");
	int best = 0;
	for (int i = 0; i < 7; i++) {
		wx_dbm[i] = (int16_t)radio_measure(zone_chan(0, WX_FIRST + i)->rx);
		if (wx_dbm[i] > wx_dbm[best]) best = i;
	}
	toast_ms = 0;
	wx_detail = 0; wx_edit_n = 0; wx_i = (uint8_t)best; wx_page = WXP_NOAA;
	if (wx_dbm[best] >= -118) radio_select(0, WX_FIRST + best);	// a NOAA station is heard: on it, as before
	else {					// none here (outside North America): back where it was, the APRS weather if any
		radio_select(radio_zone(), radio_index());
		int16_t ix[NSTATIONS];
		if (wx_aprs_list(ix)) { wx_page = WXP_APRS; wx_i = 0; }
	}
}
static void aprs_show_card(int i);	// (aprs_ui.inc)
static int weather_key(int k)		// 1: the app is left
{
	if (k == K_P1 || k == K_P2) { wx_page = (uint8_t)((wx_page + (k == K_P2 ? 1 : WXP_N - 1)) % WXP_N); wx_i = 0; wx_detail = 0; wx_edit_n = 0; weather_draw(); return 0; }
	if (wx_page == WXP_NOAA) {
		if (k == K_OK) { radio_select(0, WX_FIRST + wx_i); screen = S_HOME; home_draw(); return 1; }
		if (k == K_UP || k == K_DOWN) { wx_i = (uint8_t)((wx_i + (k == K_DOWN ? 1 : 6)) % 7); radio_select(0, WX_FIRST + wx_i); wx_noaa_draw(0); }
	} else if (wx_page == WXP_ALERTS) {
		if (wx_detail) return 0;
		if (k == K_OK && wx_hist_n) { wx_detail = 1; wx_alerts_draw(1); }
		else if ((k == K_UP || k == K_DOWN) && wx_hist_n) { int n = wx_hist_n < 5 ? wx_hist_n : 5; wx_i = (uint8_t)((wx_i + (k == K_DOWN ? 1 : n - 1)) % n); wx_alerts_draw(0); }
	} else if (wx_page == WXP_APRS) {
		int16_t ix[NSTATIONS]; int n = wx_aprs_list(ix);
		if (k == K_OK && n) { aprs_show_card(ix[wx_i]); return 1; }
		if ((k == K_UP || k == K_DOWN) && n) { wx_i = (uint8_t)((wx_i + (k == K_DOWN ? 1 : n - 1)) % n); wx_aprs_draw(0); }
	} else {
		if (k == K_UP || k == K_DOWN) { wx_i = (uint8_t)((wx_i + (k == K_DOWN ? 1 : WX_CODES - 1)) % WX_CODES); wx_edit_n = 0; }
		else if (k >= K_0 && k <= K_9 && wx_edit_n < 6) {
			wx_edit[wx_edit_n++] = (char)('0' + (k - K_0));
			if (wx_edit_n == 6) { uint32_t v = 0; for (int i = 0; i < 6; i++) v = v * 10 + (uint32_t)(wx_edit[i] - '0'); wx_set_code(wx_i, v); wx_edit_n = 0; toast("Code kept"); }
		}
		else if (k == K_STAR) { if (wx_edit_n) wx_edit_n--; }
		else if (k == K_HASH) { wx_set_code(wx_i, 0); wx_edit_n = 0; }
		else return 0;
		wx_area_draw(0);
	}
	return 0;
}
static int weather_back(void)		// Back: out of an alert's page, or out of a code being typed (1)
{
	if (wx_page == WXP_ALERTS && wx_detail) { wx_detail = 0; weather_draw(); return 1; }
	if (wx_page == WXP_AREA && wx_edit_n) { wx_edit_n = 0; wx_area_draw(0); return 1; }
	return 0;
}
// every tick: a SAME header that came in; the levels; the pages that change by themselves
static void wx_same_tick(uint32_t ms)
{
	same_msg_t m;
	if (wx_cur_age < 0xFFFFFFFFu - ms) wx_cur_age += ms;
	if (same_poll(&m)) {
		uint32_t mine[WX_CODES]; for (int k = 0; k < WX_CODES; k++) mine[k] = wx_code(k);
		int yours = same_matches(&m, mine, WX_CODES);
		for (int i = WX_HIST - 1; i > 0; i--) { wx_hist[i] = wx_hist[i - 1]; wx_hist_mine[i] = wx_hist_mine[i - 1]; }
		wx_hist[0] = m; wx_hist_mine[0] = (uint8_t)yours; if (wx_hist_n < WX_HIST) wx_hist_n++;
		if (!yours) radio_wx_quiet(120000);	// not for you: the 1050 Hz tone after it doesn't sound either
		else if (same_event_level(m.ev) > 0) { wx_cur_age = 0; if (radio_wx_alert()) wxalert_enter(); else radio_wx_alert_start(rf.hz); }
		if (screen == S_APP && app_id == A_WEATHER && wx_page == WXP_ALERTS && !wx_detail) wx_alerts_draw(0);
	}
	if (!(screen == S_APP && app_id == A_WEATHER)) return;
	static uint32_t t, tp; static uint16_t sig;
	if ((t += ms) < 500) return;
	t = 0;
	if (wx_page == WXP_NOAA) {
		for (int i = 0; i < 7; i++) if (wx_listening(i)) wx_dbm[i] = (int16_t)rf_level();
		if ((tp += 500) >= 4000) { tp = 0; wx_peek = (uint8_t)((wx_peek + 1) % 7); if (!wx_listening(wx_peek)) { int d = radio_peek(zone_chan(0, WX_FIRST + wx_peek)->rx); if (d > -200) wx_dbm[wx_peek] = (int16_t)d; } }
		wx_noaa_draw(0);
	} else if (wx_page == WXP_APRS && !wx_detail) {
		uint16_t s = 0; for (int i = 0; i < nstations; i++) s = (uint16_t)(s * 31 + stations[i].count + (stations[i].flags & ST_WX));
		if (s != sig) { sig = s; wx_aprs_draw(0); }
	}
}
