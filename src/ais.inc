// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32, Tools > Ships AIS (aisrx.h, ais.inc). The ships around, from their AIS transmissions on 161.975 and
// 162.025 MHz. The app keeps the frequency it found, listens on the two channels in turn (aisrx.c ais_tick), and
// shows the list nearest first. Receive only: nothing here keys a transmitter.
#include "aisrx.h"
#include "ais.h"
#include "gfx.h"
#include "fonts.h"
#include "geo.h"
#include "gps.h"
#include "radio.h"
#include "rf.h"
#include "settings.h"
#include "board.h"
#include "mini.h"

// saved.x[70]: the frequency the app keeps (0 the first channel, 1 the second, 2 both in turn)
static uint8_t ais_fixed(void) { return saved.x[70]; }

static int ais_fi;			// 0 A, 1 B, 2 both in turn
static int ais_moved, ais_pv, ais_pz, ais_pi; static uint32_t ais_ph;
static uint8_t ais_list;		// 0 the list, 1 the picked ship's detail
static uint32_t ais_mmsi;		// the picked ship: the list re-sorts under the page
static int ais_started;			// this visit opened and tuned the receiver; a redraw only draws

static uint32_t ais_freq(void)
{
	if (ais_fi == 1) return AIS_CH_B_HZ;
	if (ais_fi == 0) return AIS_CH_A_HZ;
	return rv.hz == AIS_CH_B_HZ ? AIS_CH_B_HZ : AIS_CH_A_HZ;	// both: the channel now on
}

static void ais_detail_draw(const ais_ship_t *s)
{
	char t[80], *p;
	if (s->m.name[0]) {
		char tt[AIS_NAME_MAX + 3], *tq = put_s(tt, s->m.name);
		*tq = 0;
		fit_dots(&f_med, tt, SAFE_W - 8);
		app_title(tt);
	} else app_title("Ship");
	gfx_round(CARD_X, 52, CARD_W, 220, 14, C_CARD, C_BG);
	p = put_s(t, "MMSI "); p = put_u(p, s->m.mmsi, 1, ' '); *p = 0;
	gfx_text(&f_small, CARD_X + 12, 62, t, C_TEXT, C_CARD);
	p = put_s(t, "Type "); p = put_u(p, s->m.type, 1, ' ');
	if (s->m.have & AIS_HAVE_TYPE) { p = put_s(p, "  Ship "); p = put_u(p, s->m.ship_type, 1, ' '); }
	*p = 0;
	gfx_text(&f_small, CARD_X + 12, 80, t, C_TEXT, C_CARD);
	if (s->m.have & AIS_HAVE_POS) {
		p = put_s(t, "Lat "); put_coord(p, s->m.lat_e6 / 10, 0);
		gfx_text(&f_small, CARD_X + 12, 98, t, C_TEXT, C_CARD);
		p = put_s(t, "Lon "); put_coord(p, s->m.lon_e6 / 10, 1);
		gfx_text(&f_small, CARD_X + 12, 116, t, C_TEXT, C_CARD);
	}
	if (s->m.have & AIS_HAVE_MOTION) {
		p = put_s(t, "Speed ");
		if (s->m.speed_x10 == AIS_SPEED_NONE) put_s(p, "--");
		else { p = put_u(p, s->m.speed_x10 / 10, 1, ' '); *p++ = '.'; p = put_u(p, s->m.speed_x10 % 10, 1, '0'); }
		p = put_s(p, " kn"); *p = 0;
		gfx_text(&f_small, CARD_X + 12, 134, t, C_TEXT, C_CARD);
		p = put_s(t, "Course ");
		if (s->m.course_x10 == AIS_COURSE_NONE) put_s(p, "--");
		else { p = put_u(p, s->m.course_x10 / 10, 1, ' '); *p++ = '.'; p = put_u(p, s->m.course_x10 % 10, 1, '0'); }
		*p = 0;
		gfx_text(&f_small, CARD_X + 12, 152, t, C_TEXT, C_CARD);
	}
	if (s->m.call[0]) { p = put_s(t, "Call "); put_s(p, s->m.call); fit_dots(&f_small, t, CARD_W - 12); gfx_text(&f_small, CARD_X + 12, 170, t, C_TEXT, C_CARD); }
	if (s->m.dest[0]) { p = put_s(t, "To "); put_s(p, s->m.dest); fit_dots(&f_small, t, CARD_W - 12); gfx_text(&f_small, CARD_X + 12, 188, t, C_TEXT, C_CARD); }
	if (gps.fix && (s->m.have & AIS_HAVE_POS)) {
		uint32_t m = geo_metres_e5(gps.lat_e5, gps.lon_e5, s->m.lat_e6 / 10, s->m.lon_e6 / 10);
		int br = geo_bearing_e5(gps.lat_e5, gps.lon_e5, s->m.lat_e6 / 10, s->m.lon_e6 / 10);
		p = put_s(t, "Away "); p = put_dist_m(p, m); p = put_s(p, "   ");
		const char *d[] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
		p = put_s(p, d[((br + 22) / 45) & 7]);
		*p = 0;
		gfx_text(&f_small, CARD_X + 12, 206, t, C_TEXT, C_CARD);
	}
	p = put_s(t, "Heard "); p = put_u(p, s->heard, 1, ' '); put_s(p, " times");
	gfx_text(&f_tiny, CARD_X + 12, 238, t, C_DIM, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 284, "Back: the list", C_DIM, C_BG);
}

static void ais_draw(void)
{
	if (ais_list) {
		const ais_ship_t *s = NULL;
		for (int i = 0; i < (int)AIS_SHIPS; i++) {
			const ais_ship_t *k = ais_ship(i);
			if (!k) break;
			if (k->m.mmsi == ais_mmsi) { s = k; break; }
		}
		if (s) ais_detail_draw(s);
		else { ais_list = 0; ais_draw(); }
		return;
	}
	app_title("Ships AIS");
	if (ais_refuse()) {
		gfx_text_c(&f_small, SAFE_W / 2, 120, "The wide tap is not", C_ORANGE, C_BG);
		gfx_text_c(&f_small, SAFE_W / 2, 144, "on this radio", C_ORANGE, C_BG);
		gfx_text_c(&f_small, SAFE_W / 2, 176, "AIS needs the 32 kHz", C_DIM, C_BG);
		gfx_text_c(&f_small, SAFE_W / 2, 194, "discriminator tap", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 224, "nothing here transmits", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 250, "Back: close", C_DIM, C_BG);
		return;
	}
	list_draw("Ships AIS", "P1/P2: channel   OK: ship   Back: close");
	if (!ais_ship(0))
		empty_card(IC_GPS, C_BLUE, "Nothing heard yet", "Ships on 161.975 / 162.025 MHz");
}

static void ais_row(int i, char *a, char *b)
{
	const ais_ship_t *s = ais_ship(i);
	if (!s) { a[0] = 0; b[0] = 0; return; }
	put_u(a, s->m.mmsi, 1, ' ');
	if (s->m.name[0]) { char *p = put_s(b, s->m.name); *p = 0; }
	else if (s->m.have & AIS_HAVE_POS) {
		int32_t la = s->m.lat_e6 / 10, lo = s->m.lon_e6 / 10;
		char *p = b;
		p = put_u(p, (uint32_t)(la < 0 ? -la : la) / 100000, 1, ' ');
		*p++ = la < 0 ? 'S' : 'N';
		*p++ = ' ';
		p = put_u(p, (uint32_t)(lo < 0 ? -lo : lo) / 100000, 1, ' ');
		*p++ = lo < 0 ? 'W' : 'E';
		*p = 0;
	} else put_s(b, "--");
	fit_dots(&f_small, b, 188);	// a 20-character name must stay in its column
}

static void ais_list_set(void)
{
	list_set(16, lst_i, ais_row);
}

static void ais_retune(void);
static void ais_app_open(void)
{
	if (!ais_moved) {
		ais_moved = 1;
		ais_pv = radio_is_vfo();
		ais_pz = radio_zone();
		ais_pi = radio_index();
		ais_ph = rv.hz;
	}
	ais_fi = ais_fixed() == 1 ? 1 : ais_fixed() == 2 ? 2 : 0;
	radio_ais_ui(1);
	if (!ais_started) { ais_retune(); ais_started = 1; }
	ais_list = 0;
	ais_list_set();
	ais_draw();		// the wide tap itself is radio_ais's (open_app called it)
}

// tune first, then rf_dmr and the wide tap last: tune() starts with c7_wide_close(), so opening before
// tuning loses the tap (C1)
static void ais_retune(void)
{
	radio_ais_tune(ais_freq());	// close, tune, rf_dmr, rebuild: the ships stay, the MMSI is the key
	ais_mode(ais_fi == 2);
}

static void ais_app_leave(void)
{
	radio_ais(0);
	radio_ais_ui(0);
	ais_open(0);			// a refused tap leaves early in radio_ais: free dvmem here too
	ais_started = 0;
	if (!ais_moved) return;
	ais_moved = 0;
	if (rf.hz != AIS_CH_A_HZ && rf.hz != AIS_CH_B_HZ) return;		// tuned elsewhere meanwhile: leave it there
	if (ais_pv) radio_vfo(ais_ph); else radio_select(ais_pz, ais_pi);
	radio_ais_scan_resume();
}

static void ais_key(int k)
{
	if (k == K_BACK && ais_list) { ais_list = 0; ais_draw(); return; }
	if (k == K_P1 || k == K_P2) {
		ais_fi = ais_fi == 2 ? 0 : ais_fi + 1;
		saved.x[70] = (uint8_t)ais_fi;
		settings_dirty();
		ais_retune();
		ais_list_set();
		ais_draw();
		return;
	}
	if (k == K_OK) {
		const ais_ship_t *s = ais_ship(lst_i);
		if (ais_list || !s) { ais_draw(); return; }
		ais_mmsi = s->m.mmsi;
		ais_list = 1;
		ais_draw();
		return;
	}
	if (list_key(k)) { ais_list_set(); }
}

static void ais_tick_ui(void)
{
	if (screen != S_APP || app_id != A_AIS) {
		if (ais_moved) ais_app_leave();	// a screen change closes the app, as TETRA's net in ui_tick
		return;
	}
	static uint32_t slow;
	if (ais_ship(0) && (slow += 1) >= 20) { slow = 0; ais_list_set(); ais_draw(); }
}
