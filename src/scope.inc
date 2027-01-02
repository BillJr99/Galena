// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: the band scope, with what the SDR page of the APRS LoRa+ app has: a frequency scale, a marker to listen
// where you choose (not only on the strongest), a jump from signal to signal, the level in S units with the colours of
// the home S-meter, a peak hold, the noise floor, a waterfall scaled to that noise, and a pause. The radio measures one
// point every 10 ms with its own level reading, so a sweep of 41 points takes 0.4 s. Included by ui.c.
static const uint32_t spans[] = { 5000, 12500, 25000, 50000, 100000 };	// the step between points; 41 points
static const char *const span_names[] = { "100 kHz", "250 kHz", "500 kHz", "1 MHz", "2 MHz" };	// half the width
#define NSPANS ((int)(sizeof spans / sizeof spans[0]))
static int span_i = 1, scope_seen;
#define SC_X 9			// first bar; one every 5 pixels
#define SC_Y 54
#define SC_H 70			// the spectrum: -130 (bottom) to -40 dBm (top)
#define SC_SCALE_Y (SC_Y + SC_H + 2)
#define WF_Y (SC_SCALE_Y + 14)
#define WF_ROWS 64		// the waterfall: one row a sweep, newest on top
static uint8_t wf[WF_ROWS][SCOPE_N];
static int wf_top, wf_n;
static int16_t sc_cur[SCOPE_N], sc_hold[SCOPE_N];	// the sweep shown (kept while paused) and the peaks held
static int16_t sc_noise = -125;			// the noise floor: the median of a sweep, smoothed
static int8_t sc_mk = SCOPE_N / 2;			// the marker, a point
static uint8_t sc_pause, sc_have;
static color_t wf_color(int v)	// 0..255 -> dark blue, cyan, green, yellow, red
{
	if (v < 64) return RGB(0, 0, 40 + v * 2);
	if (v < 128) return RGB(0, (v - 64) * 4, 168);
	if (v < 192) return RGB((v - 128) * 4, 255, 168 - (v - 128) * 2);
	return RGB(255, 255 - (v - 192) * 4, 40);
}
static int sc_y(int d) { int h = (d + 130) * SC_H / 90; return SC_Y + SC_H - (h < 0 ? 0 : h > SC_H ? SC_H : h); }
static int sc_seg(int d)		// the home S-meter's segment of a level (S9 = -93 dBm, 6 dB an S point, 10 dB above S9); -1 below S1
{
	if (d >= -93) { int s = 8 + (d + 93) / 10; return s > 14 ? 14 : s; }
	int s = 8 - (-93 - d + 5) / 6;
	return s < 0 ? -1 : s;
}
static char *put_slevel(char *p, int d)	// "S7", "S9+20", "S0"
{
	int s = sc_seg(d);
	*p++ = 'S';
	if (s <= 8) { *p++ = (char)('1' + (s < 0 ? -1 : s)); *p = 0; return p; }
	*p++ = '9'; *p++ = '+'; return put_u(p, (uint32_t)((s - 8) * 10), 1, ' ');
}
static uint32_t sc_hz(int i) { return scope_center() + (uint32_t)((i - SCOPE_N / 2) * (int)scope_step()); }
static int sc_signal(int i)		// a signal: above the noise by 10 dB and the top of its own hill
{
	int d = sc_cur[i];
	if (d < sc_noise + 10) return 0;
	return (i == 0 || d >= sc_cur[i - 1]) && (i == SCOPE_N - 1 || d > sc_cur[i + 1]);
}
static void scope_restart(void)		// a new window: what was shown and held is no longer there
{
	scope_start(scope_center(), spans[span_i]);
	for (int i = 0; i < SCOPE_N; i++) sc_hold[i] = sc_cur[i] = -160;
	sc_have = 0; wf_n = 0;
}
static void scope_bars(void)
{
	for (int i = 0; i < SCOPE_N; i++) {
		int d = sc_cur[i], y = sc_y(d), x = SC_X + i * 5, s = sc_seg(d);
		gfx_fill(x, SC_Y, 4, y - SC_Y, C_CARD);
		if (y < SC_Y + SC_H) gfx_fill(x, y, 4, SC_Y + SC_H - y, s < 0 ? C_SEP : s_col[s]);
		int hy = sc_y(sc_hold[i]);
		if (sc_hold[i] > d + 2 && hy < SC_Y + SC_H) gfx_fill(x, hy, 4, 1, C_TEXT);	// the peak held
	}
	// the S points (dotted) and the noise floor (dashed), over the bars' background
	static const int8_t sp[5] = { -117, -105, -93, -73, -53 };	// S5, S7, S9, +20, +40
	static const char *const sl[5] = { "5", "7", "9", "+20", "+40" };
	for (int k = 0; k < 5; k++) {
		int y = sc_y(sp[k]);
		for (int i = 0; i < SCOPE_N; i++) if (sc_y(sc_cur[i]) > y) gfx_fill(SC_X + i * 5 + 1, y, 1, 1, C_SEP);
		tiny_num(SC_X + 1, y - 6, sl[k], k == 2 ? s_col[8] : C_DIM);
	}
	int ny = sc_y(sc_noise);
	for (int i = 0; i < SCOPE_N; i++) if (sc_y(sc_cur[i]) > ny || i % 2) gfx_fill(SC_X + i * 5, ny, 3, 1, i % 2 ? C_CARD : C_GRAY);
	// the marker: a dotted amber line through the spectrum
	int mx = SC_X + sc_mk * 5 + 1;
	for (int y = SC_Y; y < SC_Y + SC_H; y += 3) gfx_fill(mx, y, 2, 1, C_ORANGE);
}
static void scope_scale(void)		// the frequencies under the spectrum: the two ends, the centre and the marker
{
	char t[16];
	gfx_fill(10, SC_SCALE_Y, 202, 13, C_CARD);
	for (int k = 0; k < 5; k++) gfx_fill(SC_X + k * 50 + 1, SC_SCALE_Y, 1, k == 2 ? 4 : 2, C_DIM);
	gfx_fill(SC_X + sc_mk * 5, SC_SCALE_Y, 4, 2, C_ORANGE);
	put_freq(t, sc_hz(0), 3); gfx_text(&f_tiny, 12, SC_SCALE_Y + 1, t, C_DIM, C_CARD);
	put_freq(t, scope_center(), 3); gfx_text_c(&f_tiny, SAFE_W / 2, SC_SCALE_Y + 1, t, C_CYAN, C_CARD);
	put_freq(t, sc_hz(SCOPE_N - 1), 3); gfx_text_r(&f_tiny, 210, SC_SCALE_Y + 1, t, C_DIM, C_CARD);
}
static void scope_waterfall(void)
{
	int mx = SC_X + sc_mk * 5;
	for (int r = 0; r < wf_n; r++) {
		const uint8_t *row = wf[(wf_top + r) % WF_ROWS];
		for (int i = 0; i < SCOPE_N; i++) gfx_fill(SC_X + i * 5, WF_Y + r, 5, 1, wf_color(row[i]));
	}
	if (wf_n < WF_ROWS) gfx_fill(SC_X, WF_Y + wf_n, SCOPE_N * 5, WF_ROWS - wf_n, C_CARD);
	gfx_fill(mx + 2, WF_Y + WF_ROWS, 1, 3, C_ORANGE);	// where the marker is, under the waterfall
}
static void scope_info(void)
{
	char t[48], *p;
	int d = sc_cur[sc_mk], n = 0;
	for (int i = 0; i < SCOPE_N; i++) n += sc_signal(i);
	gfx_fill(0, 214, SAFE_W, 36, C_BG);
	p = put_freq(t, sc_hz(sc_mk), 4); p = put_s(p, "   ");
	if (sc_have && radio_scope_on()) { p = put_slevel(p, d); p = put_s(p, "  "); p = put_fix(p, d, 0); put_s(p, " dBm"); } else put_s(p, "...");
	gfx_text_c(&f_small, SAFE_W / 2, 214, t, sc_have && radio_scope_on() && sc_seg(d) >= 0 ? s_col[sc_seg(d)] : C_TEXT, C_BG);
	p = put_s(t, !radio_scope_on() ? "STOPPED" : sc_pause ? "PAUSED  +/- " : "+/- "); if (radio_scope_on()) p = put_s(p, span_names[span_i]);
	if (radio_scope_on() && !sc_pause) { p = put_s(p, "  noise "); p = put_slevel(p, sc_noise); }
	if (radio_scope_on()) { p = put_s(p, "  "); p = put_u(p, (uint32_t)n, 1, ' '); put_s(p, n == 1 ? " signal" : " signals"); }
	gfx_text_c(&f_tiny, SAFE_W / 2, 234, t, (!radio_scope_on() || sc_pause) ? C_ORANGE : C_DIM, C_BG);
}
static void scope_draw_part(int full)
{
	if (full) {
		app_title("Scope");
		gfx_round(CARD_X, SC_Y - 4, CARD_W, WF_Y + WF_ROWS + 6 - (SC_Y - 4), 12, C_CARD, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 254, "* # knob: marker   OK: listen there", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, "P1 P2: signals   1 3: width   5: centre", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 286, "Up Dn: move   0: pause", C_DIM, C_BG);
		scope_waterfall();
	}
	scope_bars();
	scope_scale();
	scope_info();
}
static void scope_sweep(void)		// a sweep is done: shown, held, the noise, a waterfall row
{
	if (sc_pause) return;
	int16_t s[SCOPE_N];
	for (int i = 0; i < SCOPE_N; i++) { sc_cur[i] = s[i] = scope_dbm[i]; sc_hold[i] = (int16_t)(sc_hold[i] - 1 > s[i] ? sc_hold[i] - 1 : s[i]); }
	for (int i = 1; i < SCOPE_N; i++) { int16_t v = s[i]; int j = i; while (j > 0 && s[j - 1] > v) { s[j] = s[j - 1]; j--; } s[j] = v; }
	int med = s[SCOPE_N / 2];
	sc_noise = (int16_t)(sc_have ? (3 * sc_noise + med) / 4 : med); sc_have = 1;
	wf_top = (wf_top + WF_ROWS - 1) % WF_ROWS;	// the waterfall from the noise (dark) to 50 dB over it (red)
	for (int i = 0; i < SCOPE_N; i++) { int v = (sc_cur[i] - sc_noise + 5) * 255 / 55; wf[wf_top][i] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }
	if (wf_n < WF_ROWS) wf_n++;
	scope_waterfall();
	scope_draw_part(0);
}
static void scope_open(void) { scope_seen = 0; sc_pause = 0; sc_mk = SCOPE_N / 2; scope_start(rv.hz, spans[span_i]); scope_restart(); }
static int scope_key(int k)		// 1: the app is left
{
	if (k == K_UP || k == K_DOWN) { scope_start(scope_center() + (k == K_UP ? 10 : -10) * spans[span_i], spans[span_i]); scope_restart(); sc_pause = 0; }
	else if (k == K_1 || k == K_3) {	// narrower / wider, round the marker
		uint32_t hz = sc_hz(sc_mk);
		int ni = span_i + (k == K_3 ? 1 : -1);
		if (ni < 0 || ni >= NSPANS) return 0;
		span_i = ni; scope_start(hz, spans[span_i]); scope_restart(); sc_mk = SCOPE_N / 2; sc_pause = 0;
	}
	else if (k == K_5) { uint32_t hz = sc_hz(sc_mk); scope_start(hz, spans[span_i]); scope_restart(); sc_mk = SCOPE_N / 2; sc_pause = 0; }
	else if (k == K_STAR || k == K_HASH) { int m = sc_mk + (k == K_HASH ? 1 : -1); if (m < 0 || m >= SCOPE_N) return 0; sc_mk = (int8_t)m; }
	else if (k == K_P1 || k == K_P2) {	// the next signal that way (round the end)
		for (int n = 1; n < SCOPE_N; n++) {
			int i = (sc_mk + (k == K_P2 ? n : SCOPE_N - n)) % SCOPE_N;
			if (sc_signal(i)) { sc_mk = (int8_t)i; break; }
		}
	}
	else if (k == K_0) sc_pause ^= 1;
	else if (k == K_OK) {
		uint32_t hz = sc_hz(sc_mk);
		int was = vfo_clean();
		scope_stop(); radio_vfo(hz); screen = S_HOME; home_draw(); vfo_clean_note(was);
		return 1;
	}
	else return 0;
	if (k == K_STAR || k == K_HASH || k == K_P1 || k == K_P2 || k == K_0) { scope_bars(); scope_scale(); scope_info(); gfx_fill(SC_X, WF_Y + WF_ROWS, SCOPE_N * 5, 3, C_CARD); gfx_fill(SC_X + sc_mk * 5 + 2, WF_Y + WF_ROWS, 1, 3, C_ORANGE); }
	else scope_draw_part(1);
	return 0;
}
