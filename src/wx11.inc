// SPDX-License-Identifier: GPL-3.0-or-later
// ---- WaveX DM-32 1.1: key actions and long presses, the channel editor, Find, your zones on the radio, the
// weather alert screen, the sleep timer, the satellite pass alarm, Tools > GPS track, Freq counter and VOR ident.
// Included by ui.c just before the key handling.

static int light_home; static void home_live(void); static void ched_draw(void);
static void fm_toggle(void); static void scope_off_for_tx(void); static void pttb_begin(void);
static void multitap(char *s, int max, int k);	// (wx11.inc) letters on 0-9
static void wx_mt_reset(void);			// (wx11.inc) forget the multi-tap letter

// Quick settings (remko janse, PR #153): a short Settings page for the field, by a key action (SK2 held on a new radio):
// what the channel in use has of its own first (1.7: DMR talk group, timeslot and colour code; the talk group of a P25,
// NXDN or dPMR channel; an FM channel with a split: the repeater), then "More settings" (GPS, cable, power, width,
// backlight, auto off, brightness); with nothing of the channel's, that page at once. Back: the home screen
static uint8_t qs_prev_screen, qs_prev_app;	// Quick settings came from this screen/app (S_APP: back returns there, state open)
static void qs_leave(void)
{
	set_grp = quick_g; set_i = quick_i; set_top = quick_t;
	if (qs_prev_screen == S_APP) { open_app(qs_prev_app); return; }	// the same app, its state open again
	screen = S_HOME; home_draw();
}
static void quick_open(void)
{
	if (set_grp != QGRP && set_grp != QGRP2) { quick_g = set_grp; quick_i = set_i; quick_t = set_top; }
	int v = radio_is_vfo(), d = radio_digital(); quick_n = 0;
	if (rv.mode == 1) { quick_rows[quick_n++] = v ? SET_TG : QV_TG; quick_rows[quick_n++] = v ? SET_TS : QV_TS; quick_rows[quick_n++] = v ? SET_CC : QV_CC; }
	else if (!v && chm_has_tg(d)) quick_rows[quick_n++] = QV_TG;
	else if (rv.mode == 0 && (radio_repeater_mode_get() || radio_tx_hz() != rv.hz)) quick_rows[quick_n++] = QV_RPT;
	if (quick_n) quick_rows[quick_n++] = QV_MORE;
	if (screen != S_SETTINGS) { qs_prev_screen = (uint8_t)screen; qs_prev_app = (uint8_t)app_id; }	// a second Quick settings keeps the first return target
	if (screen == S_APP) app_state_leave();	// close the app's receiver state while Settings is up
	screen = S_SETTINGS; set_grp = quick_n ? QGRP : QGRP2; set_par = -1; set_i = set_top = 0; settings_draw();
}

// ---- key actions (Settings > Keys): what SK1, and SK1 / SK2 / P1 / P2 held, do ----
static void key_action(int a)
{
	switch (a) {
	case 1: fm_button(); return;
	case 2: light_home = screen == S_HOME; open_app(A_LIGHT); return;
	case 3: radio_monitor(!radio_monitoring()); toast(radio_monitoring() ? "Monitor on" : "Monitor off"); if (screen == S_HOME) home_pills(); return;
	case 4: if (screen == S_APP) app_state_leave(); if (screen != S_HOME) { screen = S_HOME; home_draw(); } radio_scan(!radio_scanning()); home_live(); return;
	case 5: open_app(A_CALL); return;
	case 6: open_app(A_SMETER); return;
	case 7: { int was = radio_is_vfo() ? 0 : vfo_clean(); radio_toggle_vfo(); if (screen == S_HOME) home_draw(); vfo_clean_note(was); return; }	// (1.3: the VFO comes up clean)
	case 8: { int z = radio_zone(), zc = zone_count();
		for (int k = 0; k < zc; k++) { z = (z + 1) % zc; if (zone_len(z)) break; }
		radio_select(z, 0); { char t[80], *p = put_s(t, "Zone "); strncpy(p, zone_name(z), 16); p[16] = 0; toast(t); }
		if (screen == S_HOME) home_draw();
		return; }
	case 9: settings[SET_POWER].v = (uint8_t)((settings[SET_POWER].v + 1) % 3); settings_apply(SET_POWER);
		{ char t[80], *p = put_s(t, "TX power "); put_s(p, v_pow[settings[SET_POWER].v]); toast(t); } return;
	case 10: key_lock = !key_lock; status_bar(); toast(key_lock ? "Keys locked: hold Back or this key to unlock" : "Keys unlocked"); return;	// 1.5: the same key unlocks
	case 11: dual_set(!radio_dual_on()); toast(radio_dual_on() ? "Dual watch on" : "Dual watch off"); if (screen == S_HOME) home_draw(); return;
	case 12: open_app(A_TEXT); return;
	case 13: open_app(A_GPS); return;
	case 14: open_app(A_WEATHER); return;
	case 15: open_app(A_FIND); return;
	case 16: quick_open(); return;	// (PR #153)
	case 17: return;	// (thiccnugget, PR #204) PTT side B is a hold action only: never from key_action
	}
}
// (thiccnugget, PR #204) SK1 hold / SK2 hold = PTT B: from 0.7 s until release, talk on side B. A short press stays the
// key's own job
int pttb_hold; static int pttb_key;
static void pttb_begin(void)
{
	int ok;
	if (keytest_open()) return;	// the key test: no key starts a transmission
	if ((screen == S_PIN && !pin_new) || rv.tx || pttb_hold) return;
	radio_wake();
	if (side_b_now()) {
		if (fm_on) fm_toggle();
		scope_off_for_tx();
		ok = radio_ptt(1);
	} else if (saved.x[140] != 0xB1) {
		toast("Side B is not set");
		return;
	} else {
		if (fm_on) fm_toggle();
		scope_off_for_tx();
		ok = radio_ptt_other(1);
	}
	if (!ok) { toast(radio_tx_why()); return; }
	pttb_hold = 1; pttb_key = raw_key;
	if (screen == S_HOME) home_live();
	else toast("TX B");
}
static void pttb_end(void)
{
	if (!pttb_hold) return;
	pttb_hold = 0;
	if (side_b_now()) { if (rv.tx) radio_ptt(0); }
	else radio_ptt_other(0);
	if (screen == S_HOME) home_live();
}
static int pend_key, pend_fired, k11_bypass;
static uint32_t pend_ms;
static int long_setting(int k)
{
	if (k == K_SK1) return SET_SK1L;
	if (k == K_SK2) return SET_SK2L;
	if (screen != S_HOME) return -1;	// P1 / P2 held: only on the home screen (lists use them)
	return k == K_P1 ? SET_P1L : k == K_P2 ? SET_P2L : -1;
}
static void ui_key2(int k);
static int keys11_key(int k)		// 1: this key is handled (or waits to see whether it is held)
{
	if (k11_bypass) return 0;
	if (keytest_open()) return 0;	// the key test: the side keys and their holds do nothing
	if (pend_key) return k == pend_key;	// its auto-repeat while held
	int ls = long_setting(k);
	if (ls >= 0 && settings[ls].v) { pend_key = k; pend_fired = 0; pend_ms = 0; return 1; }
	// 1.3: SK1 held with no hold job set. On the VFO: straight back to the channels, from any mode. On a channel, with
	// another zone in channel mode to go to: that zone (zone to zone without stepping through every channel). The
	// press then acts when the key is let go; with nothing to hold for it acts at once, as before
	if (k == K_SK1 && ls >= 0 && screen == S_HOME && (radio_is_vfo() || radio_zone_ch_other()) && !settings[SET_SK1K].v && !entry[0] && !chn_entry[0]) { pend_key = k; pend_fired = 0; pend_ms = 0; return 1; }
	if (k == K_SK1 && settings[SET_SK1K].v && screen == S_HOME) { key_action(settings[SET_SK1K].v); return 1; }
	return 0;
}
static void keys11_tick(uint32_t ms)
{
	if (keytest_open()) { pend_key = 0; return; }	// the key test: no hold action
	if (!pend_key) return;
	if (raw_key == pend_key) {
		pend_ms += ms;
		if (pend_ms >= 700 && !pend_fired) {
			int ls = long_setting(pend_key); pend_fired = 1;
			if ((pend_key == K_SK1 || pend_key == K_SK2) && ls >= 0 && settings[ls].v == 17) pttb_begin();	// (PR #204)
			else if (ls >= 0 && settings[ls].v) key_action(settings[ls].v);
			else if (pend_key == K_SK1 && screen == S_HOME && radio_is_vfo()) { if (rv.scan) radio_scan(0); to_channels(); home_draw(); if (!radio_is_vfo()) ch_note(); }	// 1.3
			else if (pend_key == K_SK1 && screen == S_HOME && radio_zone_ch_jump()) { home_draw(); ch_note(); }
		}
		return;
	}
	int k = pend_key; pend_key = 0;
	if (pend_fired) {
		int ls = long_setting(k);
		if ((k == K_SK1 || k == K_SK2) && ls >= 0 && settings[ls].v == 17) pttb_end();	// (PR #204)
		return;
	}
	// 1.1.2: a quick SK1 press does the "SK1 key" action when one is set, also with an "SK1 hold" action (it fell back
	// to the default job then, whatever SK1 key said)
	if (k == K_SK1 && settings[SET_SK1K].v && screen == S_HOME) { key_action(settings[SET_SK1K].v); return; }
	k11_bypass = 1; ui_key2(k); k11_bypass = 0;	// let go quickly: the key's normal job
}

// ---- multi-tap letters (names, Find) ----
static int mt_tap = -1, mt_i; static uint32_t mt_ms;
static void multitap(char *s, int max, int k)
{
	static const char *const nt[10] = { " 0", "-/1", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9" };
	int n = (int)strlen(s), d = k - K_0, m = (int)strlen(nt[d]);
	if (d == mt_tap && mt_ms < 1000 && n) { mt_i = (mt_i + 1) % m; s[n - 1] = nt[d][mt_i]; }
	else if (n < max) { mt_i = 0; s[n] = nt[d][0]; s[n + 1] = 0; }
	mt_tap = d; mt_ms = 0;
}
static void wx_mt_reset(void) { mt_tap = -1; }	// a new text starts with the first letter of a key

// SPDX-License-Identifier: GPL-3.0-or-later
// ---- the channel editor (your zones): Up/Down field, P1 P2 / OK change, digits type, Back saves, * cancels ----
// 1.7: the rows follow the channel's mode, each digital mode with its own settings (chmode.h). "Default" is the
// radio's own setting (Contacts, Settings), so a field left alone works as before (the UI pass: "Default" read badly). Included by wx11.inc
#include "chmode.h"
#include "dstar_refl.h"
#include "m17_refl.h"

enum { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_WIDE, EF_RXT, EF_TXT, EF_TAIL, EF_TG, EF_CC, EF_TS, EF_GRP, EF_RXG, EF_SQ, EF_POW, EF_SCAN,
	EF_ID, EF_NAC, EF_TNAC, EF_SEL, EF_RAN, EF_TRAN, EF_DCC, EF_DGTX, EF_DGRX, EF_ROOM,
	EF_CAN, EF_CANONLY, EF_M17TO, EF_M17REF, EF_M17MOD, EF_DSROUTE, EF_DSRPT, EF_DSUR, EF_DSREF, EF_DSNUM, EF_DSMOD, EF_YSFVW, EF_ALIAS, EF_N };
static const char *const ef_label[EF_N] = { "Name", "Receive", "Transmit", "Mode", "Width", "RX tone", "TX tone", "CTCSS tail", "Talk group", "Color code",
	"Timeslot", "Call", "RX list", "Squelch", "Power", "Scan",
	"My ID", "NAC", "TX NAC", "Hear", "RAN", "TX RAN", "Color code", "DG-ID TX", "DG-ID RX", "Room",
	"CAN", "Hear", "Talk to", "Reflector", "Module", "Route", "Repeater", "To (UR)", "Reflector", "Ref number", "Ref module", "Voice", "Send name" };
// 1.1.3: every mode (dPMR was missing), and AM / SSB receive (100 / 101 here: the record's flags, chan_t.am)
static const uint8_t ed_modes[] = { 0, 100, 101, 1, 2, 3, 4, 5, 6, 7, 8 };
#define ED_NMODES ((int)sizeof ed_modes)
static const char *ed_mode_txt(int m) { static const char *const n[] = { "FM", "DMR", "NXDN", "P25", "NXDN96", "dPMR", "YSF", "M17", "D-STAR" }; return m == 100 ? "AM (RX)" : m == 101 ? "SSB (RX)" : n[m >= 0 && m <= 8 ? m : 0]; }
static int ed_mode_of(const chan_t *c) { return c->digital ? c->digital : c->am == 1 ? 100 : c->am == 2 ? 101 : 0; }
static chan_t ed_c; static int ed_mz, ed_i, ed_typing; static char ed_buf[16];
static int ed_back_app;
static uint8_t ed_rows[20]; static int ed_nr;	// 1.7: the rows of this channel's mode
static chan_t ed_o;		// the channel as it was opened: its mode's settings come back if the mode is stepped away and back
static const char *ed_msg;	// a message for after the screen is drawn again (a toast drawn first would be drawn over)
static void ed_say(const char *s) { ed_msg = s; }
static void ed_row(int i, char *a, char *b);
static char *put_tone(char *p, uint16_t t)
{
	if (!t) return put_s(p, "Off");
	if (t & 0x8000) { *p++ = 'D'; *p++ = (char)('0' + ((t >> 6) & 7)); *p++ = (char)('0' + ((t >> 3) & 7)); *p++ = (char)('0' + (t & 7)); *p++ = t & 0x4000 ? 'I' : 'N'; *p = 0; return p; }
	p = put_u(p, t / 10, 1, ' '); *p++ = '.'; return put_u(p, t % 10, 1, ' ');
}
static uint16_t tone_step(uint16_t t, int dir)	// Off, the 50 CTCSS tones, then the 208 DCS codes (normal, inverted)
{
	int i = 0;
	if (t & 0x8000) { for (int k = 0; k < 104; k++) if (dcs_codes[k] == (t & 0x1FF)) i = 51 + k + (t & 0x4000 ? 104 : 0); }
	else for (int k = 0; k < 51; k++) if (ctcss[k] == t) i = k;
	i = (i + dir + 259) % 259;
	if (i < 51) return ctcss[i];
	i -= 51; return (uint16_t)(0x8000 | (i >= 104 ? 0x4000 : 0) | dcs_codes[i % 104]);
}
static uint32_t ed_parse_mhz(const char *b)	// "14652" -> 146.520 MHz; "*" is the decimal point; 3 digits of MHz otherwise
{
	uint32_t mhz = 0, frac = 0; int fd = 0, dot = -1, nd = 0;
	for (int i = 0; b[i]; i++) if (b[i] == '.') dot = i;
	for (int i = 0; b[i]; i++) {
		if (b[i] == '.') continue;
		int d = b[i] - '0';
		int in_mhz = dot >= 0 ? i < dot : nd < 3;
		if (in_mhz) mhz = mhz * 10 + (uint32_t)d; else if (fd < 6) { frac = frac * 10 + (uint32_t)d; fd++; }
		nd++;
	}
	while (fd < 6) { frac *= 10; fd++; }
	return mhz * 1000000u + frac;
}

// ---- the rows of each mode ----
#define END 0xFF
static const uint8_t er_fm[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_WIDE, EF_RXT, EF_TXT, EF_TAIL, EF_SQ, EF_POW, EF_SCAN, END };
static const uint8_t er_rx[] = { EF_NAME, EF_RX, EF_MODE, EF_WIDE, EF_SQ, EF_SCAN, END };	// AM, SSB: receive only
static const uint8_t er_dmr[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_CC, EF_TS, EF_TG, EF_GRP, EF_RXG, EF_ID, EF_POW, EF_SCAN, END };
static const uint8_t er_p25[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_NAC, EF_TNAC, EF_TG, EF_GRP, EF_RXG, EF_SEL, EF_ID, EF_ALIAS, EF_POW, EF_SCAN, END };
static const uint8_t er_nxdn[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_RAN, EF_TRAN, EF_TG, EF_GRP, EF_RXG, EF_SEL, EF_ID, EF_POW, EF_SCAN, END };
static const uint8_t er_dpmr[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_DCC, EF_TG, EF_GRP, EF_RXG, EF_SEL, EF_ID, EF_POW, EF_SCAN, END };
static const uint8_t er_ysf[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_YSFVW, EF_DGTX, EF_DGRX, EF_ROOM, EF_POW, EF_SCAN, END };	// 1.7: Voice DN / VW
static const uint8_t er_m17[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_CAN, EF_CANONLY, EF_M17TO, EF_M17REF, EF_M17MOD, EF_POW, EF_SCAN, END };
static const uint8_t er_ds[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_DSROUTE, EF_DSRPT, EF_DSUR, EF_DSREF, EF_DSNUM, EF_DSMOD, EF_POW, EF_SCAN, END };
static int ed_shown(int f)	// a row that only matters with another's value
{
	char nm[8];
	switch (f) {
	case EF_DSRPT: { int r = chm_ds_route(&ed_c); return r >= 1 && r <= 26; }
	case EF_DSNUM: case EF_DSMOD: return DSREFL_KIND(chm_ds_refl(&ed_c)) != DSR_NONE;
	case EF_M17MOD: return chm_m17_refl(&ed_c, nm, 0);
	}
	return 1;
}
static void ed_build(void)	// the mode's rows; the row in use stays the same field where it can
{
	int cur = lst_n > 0 && lst_i < ed_nr ? ed_rows[lst_i] : EF_NAME, m = ed_mode_of(&ed_c);
	const uint8_t *r = m == 100 || m == 101 ? er_rx : m == CHM_DMR ? er_dmr : m == CHM_P25 ? er_p25 : m == CHM_NXDN || m == CHM_NXDN96 ? er_nxdn :
		m == CHM_DPMR ? er_dpmr : m == CHM_YSF ? er_ysf : m == CHM_M17 ? er_m17 : m == CHM_DSTAR ? er_ds : er_fm;
	ed_nr = 0;
	for (; *r != END; r++) if (ed_shown(*r)) ed_rows[ed_nr++] = *r;
	int sel = 0, top = lst_top, had = lst_n > 0; for (int i = 0; i < ed_nr; i++) if (ed_rows[i] == cur) sel = i;
	list_set(ed_nr, sel, ed_row);
	if (had) {			// the same view where it can be (a row that comes or goes moves only the rows below it)
		if (top > ed_nr - LROWS) top = ed_nr - LROWS;
		if (top < 0) top = 0;
		if (sel >= top && sel < top + LROWS) lst_top = top;
	}
}
static int ed_kind(void)	// the talk group names that go with the mode (chans.h)
{
	switch (ed_c.digital) { case CHM_DMR: return TGN_DMR; case CHM_P25: return TGN_P25; case CHM_NXDN: case CHM_NXDN96: return TGN_NXDN; case CHM_DPMR: return TGN_DPMR; }
	return 0;
}
static int ed_dec(uint32_t hz) { return hz % 100 == 0 ? 4 : hz % 10 == 0 ? 5 : 6; }	// 1.7: 446.10625 shows whole (it showed 446.1062)
static char *put_hex3(char *p, int v) { static const char hx[] = "0123456789ABCDEF"; *p++ = hx[(v >> 8) & 15]; *p++ = hx[(v >> 4) & 15]; *p++ = hx[v & 15]; *p = 0; return p; }
static char *put_named(char *p, int kind, uint32_t n)	// "3100 USA" (the saved name, if any)
{
	p = kind == TGN_DPMR ? dpmr_id_put(p, n) : put_u(p, n, 1, ' ');	// (1.7: dPMR's as a dPMR radio shows it, "123456*")
	const char *nm = kind ? chans_tg_name(kind, n) : 0;
	if (nm) { *p++ = ' '; p = put_s(p, nm); }
	return p;
}
static void ed_row(int i, char *a, char *b)
{
	int f = i < ed_nr ? ed_rows[i] : EF_NAME, m = ed_c.digital;
	const char *lab = ef_label[f];
	if (f == EF_TG) lab = m == CHM_DPMR ? "Talk to" : ed_c.group ? "Talk group" : "Private ID";	// 1.7: one word for each, every mode
	put_s(a, lab);
	if (ed_typing && i == lst_i) { char *p = put_s(b, ed_buf); put_s(p, "_"); return; }
	char nm[8]; int v;
	if (f == EF_ID && m == CHM_DPMR && chm_own_id(&ed_c)) { dpmr_id_put(b, chm_own_id(&ed_c)); return; }	// 1.7: 7 digits, as a dPMR radio shows it (0000042)
	switch (f) {
	case EF_NAME: put_s(b, ed_c.name); break;
	case EF_RX: put_freq(b, ed_c.rx, ed_dec(ed_c.rx)); break;
	case EF_TX: if (!ed_c.tx) put_s(b, "RX only"); else if (ed_c.tx == ed_c.rx) put_s(b, "Same"); else put_freq(b, ed_c.tx, ed_dec(ed_c.tx)); break;
	case EF_MODE: put_s(b, ed_mode_txt(ed_mode_of(&ed_c))); break;
	case EF_WIDE: put_s(b, ed_c.wide ? "Wide" : "Narrow"); break;
	case EF_RXT: put_tone(b, ed_c.rx_tone); break;
	case EF_TXT: put_tone(b, ed_c.tx_tone); break;
	case EF_TAIL: put_s(b, ed_c.ctcss_tail == 1 ? "180" : ed_c.ctcss_tail == 2 ? "120" : ed_c.ctcss_tail == 3 ? "55 Hz" : "Off"); break;
	case EF_TG:
		if (!ed_c.tg) put_s(b, "Default");
		else if (m == CHM_DPMR && ed_c.tg == 0xFFFFFF) put_s(b, "All call");
		else if ((m == CHM_P25 || m == CHM_NXDN || m == CHM_NXDN96) && ed_c.tg == 65535 && ed_c.group) put_s(b, "All call");
		else if (ed_c.group || m == CHM_DPMR) put_named(b, ed_kind(), ed_c.tg);
		else put_u(b, ed_c.tg, 1, ' ');
		break;
	case EF_CC: put_u(b, ed_c.cc, 1, ' '); break;
	case EF_TS: put_s(b, ed_c.ts == 2 ? "2" : "1"); break;
	case EF_GRP: put_s(b, ed_c.group ? "Group" : "Private"); break;
	case EF_RXG: if (!ed_c.rxg) put_s(b, "None"); else { char n9[9] = ""; char *p = put_u(b, ed_c.rxg, 1, ' '); chans_rxg(ed_c.rxg, n9, 0); if (n9[0]) { *p++ = ' '; put_s(p, n9); } } break;
	case EF_SQ: if (!ed_c.sq) put_s(b, "Default"); else put_u(b, (uint32_t)(ed_c.sq - 1), 1, ' '); break;
	case EF_POW: put_s(b, ed_c.power == 1 ? "Low" : ed_c.power == 2 ? "Mid" : ed_c.power == 3 ? "High" : "Default"); break;
	case EF_SCAN: put_s(b, ed_c.skip ? "Skip" : "On"); break;
	case EF_ALIAS: put_s(b, ed_c.alias ? "On" : "Off"); break;
	case EF_ID: if (!chm_own_id(&ed_c)) put_s(b, "Default"); else put_u(b, chm_own_id(&ed_c), 1, ' '); break;
	case EF_NAC: v = chm_nac_rx(&ed_c); if (v < 0) put_s(b, "Default"); else if (v >= 0xF7E) put_s(b, "Any (F7E)"); else put_hex3(b, v); break;
	case EF_TNAC: v = chm_nac_tx(&ed_c); if (v < 0) put_s(b, "Same"); else put_hex3(b, v); break;
	case EF_SEL: put_s(b, chm_selective(&ed_c) ? "My calls" : "Every call"); break;
	case EF_RAN: v = chm_ran_rx(&ed_c); if (v < 0) put_s(b, "Default"); else if (!v) put_s(b, "Any (0)"); else put_u(b, (uint32_t)v, 1, ' '); break;
	case EF_TRAN: v = chm_ran_tx(&ed_c); if (v < 0) put_s(b, "Same"); else put_u(b, (uint32_t)v, 1, ' '); break;
	case EF_DCC: v = chm_dpmr_cc(&ed_c); if (v < 0) put_s(b, "Default"); else put_u(b, (uint32_t)v, 1, ' '); break;
	case EF_DGTX: v = chm_dgid_tx(&ed_c); if (v < 0) put_s(b, "Default"); else put_u(b, (uint32_t)v, 2, '0'); break;
	case EF_DGRX: v = chm_dgid_rx(&ed_c); if (!v) put_s(b, "Open (all)"); else put_u(b, (uint32_t)v, 2, '0'); break;
	case EF_ROOM: if (!chm_room(&ed_c)) put_s(b, "None"); else put_named(b, TGN_YSF, chm_room(&ed_c)); break;
	case EF_YSFVW: v = chm_ysf_vw(&ed_c); put_s(b, v < 0 ? (radio_ysf_vw_default() ? "Default (VW)" : "Default (DN)") : v ? "VW" : "DN"); break;
	case EF_CAN: v = chm_can(&ed_c); if (v < 0) put_s(b, "Default"); else put_u(b, (uint32_t)v, 1, ' '); break;
	case EF_CANONLY: put_s(b, chm_can_only(&ed_c) ? "This CAN" : "Every CAN"); break;
	case EF_M17TO: v = chm_m17_to(&ed_c); put_s(b, v == M17TO_ALL ? "@ALL" : v == M17TO_ECHO ? "ECHO" : "Default"); break;
	case EF_M17REF: if (chm_m17_refl(&ed_c, nm, 0)) put_s(b, nm); else put_s(b, "None"); break;
	case EF_M17MOD: { char md; chm_m17_refl(&ed_c, nm, &md); b[0] = md ? md : '-'; b[1] = 0; break; }
	case EF_DSROUTE: v = chm_ds_route(&ed_c); if (!v) put_s(b, "Default"); else if (v == DS_DIRECT) put_s(b, "Direct"); else { char *p = put_s(b, "Repeater "); *p++ = (char)('A' + v - 1); *p = 0; } break;
	case EF_DSRPT: if (!chm_ds_rpt(&ed_c, nm)) put_s(b, "Default"); else put_s(b, nm); break;
	case EF_DSUR: v = chm_ds_ur(&ed_c); put_s(b, v == DSUR_CQ ? "CQCQCQ" : v == DSUR_ECHO ? "Echo" : "Default"); break;
	case EF_DSREF: { uint32_t r = chm_ds_refl(&ed_c); int k = r ? DSREFL_KIND(r) : 0; put_s(b, k == DSR_REF ? "REF" : k == DSR_XRF ? "XRF" : k == DSR_DCS ? "DCS" : "None"); break; }
	case EF_DSNUM: { uint32_t r = chm_ds_refl(&ed_c); if (!r) put_s(b, "-"); else put_u(b, (uint32_t)DSREFL_NUM(r), 3, '0'); break; }
	case EF_DSMOD: { uint32_t r = chm_ds_refl(&ed_c); b[0] = r ? (char)('A' + DSREFL_MOD(r) - 1) : '-'; b[1] = 0; break; }
	}
}
// the keys line follows the typing (1.7 test2: dPMR's '*' in Talk to was found by nobody: the line kept saying
// "*: cancel", which it does only before typing starts)
static const char *ched_keys(void)
{
	int f = lst_i < ed_nr ? ed_rows[lst_i] : EF_NAME;
	// (1.7 test2: where the lists themselves are made and changed was found by nobody: Contacts' RX lists page)
	if (!ed_typing && f == EF_RXG) return "P1 P2: pick  Back: save  * cancel  Lists";
	if (!ed_typing) return "OK P1 P2: step  Back: save  *: cancel";
	if (f == EF_TG && ed_c.digital == CHM_DPMR) return "OK: done  Back: delete  *: any digit";
	if (f == EF_RX || f == EF_TX) return "OK: done  Back: delete  *: the point";
	return "OK: done  Back: delete";
}
static void ched_draw(void) { list_draw(ed_i < 0 ? "New channel" : "Edit channel", ched_keys()); }
static void ched_open(int z, int i, const chan_t *src)		// i < 0: a new channel (src: what to start from)
{
	ed_mz = zone_mine_index(z); ed_i = i; ed_typing = 0;
	ed_c = *src; ed_o = ed_c; ed_msg = 0;
	if (i < 0) { if (!ed_c.cc) ed_c.cc = 1; if (!ed_c.ts) ed_c.ts = 1; ed_c.group = 1; }
	open_app(A_CHEDIT);
	lst_n = 0; ed_build();
	ched_draw();
}
// the typed text: letters for names and callsigns (multi-tap), hex for a NAC, digits otherwise
static int ed_letters(int f) { return f == EF_NAME || f == EF_M17REF || f == EF_DSRPT; }
static int ed_typable(int f)
{
	return ed_letters(f) || f == EF_RX || f == EF_TX || f == EF_TG || f == EF_CC || f == EF_ID || f == EF_NAC || f == EF_TNAC || f == EF_RAN || f == EF_TRAN ||
		f == EF_DCC || f == EF_DGTX || f == EF_DGRX || f == EF_ROOM || f == EF_CAN || f == EF_DSNUM;
}
static uint32_t ed_num(void) { uint32_t v = 0; for (int i = 0; ed_buf[i]; i++) if (ed_buf[i] >= '0' && ed_buf[i] <= '9') v = v * 10 + (uint32_t)(ed_buf[i] - '0'); return v; }
static int ed_hex(void) { int v = 0; for (int i = 0; ed_buf[i]; i++) { char ch = ed_buf[i]; v = v * 16 + (ch >= 'A' ? ch - 'A' + 10 : ch - '0'); } return v; }
static void ched_commit_typing(void)
{
	if (!ed_typing) return;
	ed_typing = 0;
	int f = lst_i < ed_nr ? ed_rows[lst_i] : EF_NAME;
	if (f == EF_NAME) { if (ed_buf[0]) { memset(ed_c.name, 0, sizeof ed_c.name); strncpy(ed_c.name, ed_buf, 14); } return; }
	if (f == EF_M17REF) { if (!chm_set_m17_refl(&ed_c, ed_buf, 0)) ed_say("Not a reflector name"); else if (!ed_buf[0]) ed_say("No reflector"); ed_build(); return; }
	if (f == EF_DSRPT) { if (!chm_set_ds_rpt(&ed_c, ed_buf)) ed_say("7 letters at most"); return; }
	if (!ed_buf[0]) { if (f == EF_TX) ed_c.tx = ed_c.rx; return; }
	if (f == EF_RX || f == EF_TX) {
		uint32_t hz = ed_parse_mhz(ed_buf);
		if (hz < 16000000 || hz > 1300000000) { ed_say("Not a frequency"); return; }
		if (f == EF_RX) { int same = ed_c.tx == ed_c.rx; ed_c.rx = hz; if (same) ed_c.tx = hz; } else ed_c.tx = hz;
		return;
	}
	if (f == EF_TG && ed_c.digital == CHM_DPMR) {	// 1.7: a dPMR ID as a dPMR radio has it: 7 digits, or '*' for the rest
		uint32_t id = dpmr_id_parse(ed_buf);
		if (id == 0xFFFFFFFFu) ed_say("Not a dPMR ID: * can follow\n1 digit or 3 to 6");
		else { ed_c.tg = id; if (id >= 10000000u) ed_c.group = 1; }	// (a '*': a talk group)
		return;
	}
	if (f == EF_ID && ed_c.digital == CHM_DPMR && ed_num() > 9999999u) { ed_say("dPMR IDs have 7 digits"); return; }
	uint32_t v = ed_num();
	switch (f) {
	case EF_TG: {
		uint32_t mx = ed_c.digital == CHM_DMR ? 16777215 : ed_c.digital == CHM_P25 && !ed_c.group ? 16777215 : 65535;
		ed_c.tg = v > mx ? mx : v; break; }
	case EF_CC: ed_c.cc = (uint8_t)(v > 15 ? 15 : v); break;
	case EF_ID: chm_set_own_id(&ed_c, v); if (v && !chm_own_id(&ed_c)) ed_say("NXDN unit IDs: 1 to 65519"); break;
	case EF_NAC: chm_set_nac_rx(&ed_c, ed_hex() & 0xFFF); break;
	case EF_TNAC: chm_set_nac_tx(&ed_c, ed_hex() & 0xFFF); break;
	case EF_RAN: chm_set_ran_rx(&ed_c, v > 63 ? 63 : (int)v); break;
	case EF_TRAN: chm_set_ran_tx(&ed_c, v > 63 ? 63 : (int)v); break;
	case EF_DCC: chm_set_dpmr_cc(&ed_c, v > 63 ? 63 : (int)v); break;
	case EF_DGTX: chm_set_dgid_tx(&ed_c, v > 99 ? 99 : (int)v); break;
	case EF_DGRX: chm_set_dgid_rx(&ed_c, v > 99 ? 99 : (int)v); break;
	case EF_ROOM: chm_set_room(&ed_c, v > 99999 ? 99999 : v); break;
	case EF_CAN: chm_set_can(&ed_c, v > 15 ? 15 : (int)v); break;
	case EF_DSNUM: {
		uint32_t r = chm_ds_refl(&ed_c); int k = r ? DSREFL_KIND(r) : DSR_REF, md = r ? DSREFL_MOD(r) : 3;
		if (v < 1 || v > 999) { ed_say("001 to 999"); break; }
		chm_set_ds_refl(&ed_c, DSREFL(k, v, md)); break; }
	}
}
static void ed_mode_set(int nm)		// a new mode: the old mode's own settings go (they mean something else in the new one)
{
	int was = ed_c.digital;
	ed_c.digital = (uint8_t)(nm >= 100 ? 0 : nm); ed_c.am = (uint8_t)(nm == 100 ? 1 : nm == 101 ? 2 : 0);
	if (ed_c.digital == ed_o.digital && ed_c.am == ed_o.am) {	// back on the mode it had: its settings as they were
		ed_c.tg = ed_o.tg; ed_c.group = ed_o.group; ed_c.rxg = ed_o.rxg; ed_c.rx_tone = ed_o.rx_tone; ed_c.tx_tone = ed_o.tx_tone;
		memcpy(ed_c.xt, ed_o.xt, sizeof ed_c.xt); memcpy(ed_c.xb, ed_o.xb, sizeof ed_c.xb); ed_c.x28 = ed_o.x28;
	} else if (ed_c.digital != was) {
		chm_reset(&ed_c);
		if (!(chm_has_tg(was) && chm_has_tg(ed_c.digital))) ed_c.tg = 0;	// (YSF's DG-ID, a DMR talk group: not the same thing)
		if (!chm_has_rxg(ed_c.digital)) ed_c.rxg = 0;
		if (ed_c.digital) ed_c.rx_tone = ed_c.tx_tone = 0;
		if (!ed_c.tg) ed_c.group = 1;
	}
	ed_build();
}
// a value that steps: -1 "the radio's" first, then lo..hi, round
static int step_r(int v, int dir, int lo, int hi) { v += dir; if (v > hi) return -1; if (v < -1) return hi; if (v >= 0 && v < lo) return dir > 0 ? lo : -1; return v; }
static void ed_change(int f, int dir)	// OK (dir 1) and P1 / P2 on a row that steps through its values
{
	int v; char nm[8], md;
	switch (f) {
	case EF_MODE: { int i = 0, cur = ed_mode_of(&ed_c); for (int m = 0; m < ED_NMODES; m++) if (ed_modes[m] == cur) i = m;
		ed_mode_set(ed_modes[(i + dir + ED_NMODES) % ED_NMODES]); return; }
	case EF_RXG: ed_c.rxg = (uint8_t)((ed_c.rxg + dir + CH_RXG + 1) % (CH_RXG + 1)); break;	// 1.1.3
	case EF_SQ: ed_c.sq = (uint8_t)((ed_c.sq + dir + 11) % 11); break;
	case EF_POW: ed_c.power = (uint8_t)((ed_c.power + dir + 4) % 4); break;
	case EF_SCAN: ed_c.skip = !ed_c.skip; break;
	case EF_ALIAS: ed_c.alias = !ed_c.alias; break;
	case EF_WIDE: ed_c.wide = !ed_c.wide; break;
	case EF_RXT: ed_c.rx_tone = tone_step(ed_c.rx_tone, dir); break;
	case EF_TXT: ed_c.tx_tone = tone_step(ed_c.tx_tone, dir); break;
	case EF_TAIL: ed_c.ctcss_tail = (uint8_t)((ed_c.ctcss_tail + dir + 4) % 4); break;	// 1.7 (N2UGS): Off, 180, 120, 55 Hz
	case EF_CC: ed_c.cc = (uint8_t)((ed_c.cc + dir + 16) % 16); break;
	case EF_TS: ed_c.ts = ed_c.ts == 2 ? 1 : 2; break;
	case EF_GRP: ed_c.group = !ed_c.group; break;
	case EF_TG: {			// the mode's saved talk groups (Contacts), in number order
		uint32_t n = chans_tg_step(ed_kind(), ed_c.tg, dir);
		if (n) { ed_c.tg = n; ed_c.group = 1; }
		else if (ed_c.digital == CHM_DPMR) ed_c.tg = ed_c.tg == 0xFFFFFF ? 0 : 0xFFFFFF;	// (dPMR: the all call)
		else ed_say("Type it, or save talk groups\nin Contacts");
		break; }
	case EF_ID: chm_set_own_id(&ed_c, 0); ed_say("Type an ID, or 0 for the radio's"); break;
	case EF_NAC: v = chm_nac_rx(&ed_c); chm_set_nac_rx(&ed_c, v < 0 ? (dir > 0 ? 0xF7E : 0x293) : v == 0xF7E || v == 0xF7F ? (dir > 0 ? 0x293 : -1) : v == 0x293 ? (dir > 0 ? -1 : 0xF7E) : -1); break;
	case EF_TNAC:
		if (chm_nac_tx_has(&ed_c)) chm_set_nac_tx(&ed_c, -1);
		else { int rx = chm_nac_rx(&ed_c); chm_set_nac_tx(&ed_c, rx >= 0 ? rx : 0x293); }
		break;
	case EF_SEL: chm_set_selective(&ed_c, !chm_selective(&ed_c)); break;
	case EF_RAN: chm_set_ran_rx(&ed_c, step_r(chm_ran_rx(&ed_c), dir, 0, 63)); break;
	case EF_TRAN: chm_set_ran_tx(&ed_c, step_r(chm_ran_tx(&ed_c), dir, 0, 63)); break;
	case EF_DCC: chm_set_dpmr_cc(&ed_c, step_r(chm_dpmr_cc(&ed_c), dir, 0, 63)); break;
	case EF_DGTX: chm_set_dgid_tx(&ed_c, step_r(chm_dgid_tx(&ed_c), dir, 0, 99)); break;
	case EF_DGRX: v = chm_dgid_rx(&ed_c) + dir; chm_set_dgid_rx(&ed_c, v < 0 ? 99 : v > 99 ? 0 : v); break;
	case EF_ROOM: { uint32_t n = chans_tg_step(TGN_YSF, chm_room(&ed_c), dir); if (n) chm_set_room(&ed_c, n); else ed_say("Type a room number"); break; }
	case EF_YSFVW: v = chm_ysf_vw(&ed_c) + 1 + dir; chm_ysf_vw_set(&ed_c, (v + 3) % 3 - 1); break;	// Default, DN, VW
	case EF_CAN: chm_set_can(&ed_c, step_r(chm_can(&ed_c), dir, 0, 15)); break;
	case EF_CANONLY: chm_set_can_only(&ed_c, !chm_can_only(&ed_c)); if (chm_can_only(&ed_c) && chm_can(&ed_c) < 0) ed_say("Set the channel's CAN first"); break;
	case EF_M17TO: chm_set_m17_to(&ed_c, (chm_m17_to(&ed_c) + dir + 3) % 3); break;
	case EF_M17REF: {		// the M17 Project's reflectors, in order (m17_refl.h); OK types one
		int i = -1; chm_m17_refl(&ed_c, nm, &md);
		for (int k = 0; k < M17REF_N && nm[0] && i < 0; k++) { char s[9]; memcpy(s, m17_refl[k], 8); s[8] = 0; if (!strcmp(s, nm)) i = k; }
		i = (i + dir + M17REF_N + 1) % (M17REF_N + 1);	// (the step past the last: none; from none, the first or the last)
		if (i == M17REF_N) chm_set_m17_refl(&ed_c, 0, 0); else { char s[9]; memcpy(s, m17_refl[i], 8); s[8] = 0; chm_set_m17_refl(&ed_c, s, md ? md : 'A'); }
		ed_build(); return; }
	case EF_M17MOD: chm_m17_refl(&ed_c, nm, &md); md = (char)(md ? md + dir : 'A'); if (md > 'Z') md = 'A'; if (md < 'A') md = 'Z'; chm_set_m17_refl(&ed_c, nm, md); break;
	case EF_DSROUTE: {		// Default, Direct, then a repeater's module A..Z
		static const uint8_t order[] = { 0, DS_DIRECT, 2, 3, 1, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26 };	// (B, C, A first: 70 cm, 2 m, 23 cm)
		int r = chm_ds_route(&ed_c), i = 0; for (int k = 0; k < (int)sizeof order; k++) if (order[k] == r) i = k;
		chm_set_ds_route(&ed_c, order[(i + dir + (int)sizeof order) % (int)sizeof order]); ed_build(); return; }
	case EF_DSRPT: chm_set_ds_rpt(&ed_c, 0); ed_say("The gateway's callsign\n(OK types one)"); break;
	case EF_DSUR: chm_set_ds_ur(&ed_c, (chm_ds_ur(&ed_c) + dir + 3) % 3); break;
	case EF_DSREF: {		// None, REF, XRF, DCS: a reflector of that kind (the number and module stay)
		uint32_t r = chm_ds_refl(&ed_c); int k = r ? DSREFL_KIND(r) : 0; k = (k + dir + 4) % 4;
		if (!k) { chm_set_ds_refl(&ed_c, 0); }
		else if (r) chm_set_ds_refl(&ed_c, DSREFL(k, DSREFL_NUM(r), DSREFL_MOD(r)));
		else { int first = k == DSR_REF ? 0 : k == DSR_XRF ? DREF_N_REF : DREF_N_REF + DREF_N_XRF; const char *s = dstar_refl[first]; int n = (s[0] - '0') * 100 + (s[1] - '0') * 10 + (s[2] - '0');
			chm_set_ds_refl(&ed_c, DSREFL(k, n ? n : 1, 3)); }
		ed_build(); return; }
	case EF_DSNUM: {		// the gateways' list of that kind (dstar_refl.h), in order
		uint32_t r = chm_ds_refl(&ed_c); if (!r) return;
		int k = DSREFL_KIND(r), first = k == DSR_REF ? 0 : k == DSR_XRF ? DREF_N_REF : DREF_N_REF + DREF_N_XRF, n = k == DSR_REF ? DREF_N_REF : k == DSR_XRF ? DREF_N_XRF : DREF_N_DCS;
		int i = 0, cur = DSREFL_NUM(r);
		for (int j = 0; j < n; j++) { const char *s = dstar_refl[first + j]; if ((s[0] - '0') * 100 + (s[1] - '0') * 10 + (s[2] - '0') == cur) i = j; }
		for (int t = 0; t < n; t++) {
			i = (i + dir + n) % n; const char *s = dstar_refl[first + i]; int num = (s[0] - '0') * 100 + (s[1] - '0') * 10 + (s[2] - '0');
			if (num >= 1) { chm_set_ds_refl(&ed_c, DSREFL(k, num, DSREFL_MOD(r))); break; }
		}
		break; }
	case EF_DSMOD: { uint32_t r = chm_ds_refl(&ed_c); if (!r) return; int md = (DSREFL_MOD(r) - 1 + dir + 26) % 26 + 1; chm_set_ds_refl(&ed_c, DSREFL(DSREFL_KIND(r), DSREFL_NUM(r), md)); break; }
	default: break;
	}
}
static void ched_leave(int save)
{
	ched_commit_typing();
	int ok = 1, z = ed_mz + 3;
	if (save) {
		if (!ed_c.rx) { ed_msg = "No receive frequency: not saved"; save = 0; }
		else ok = ed_i < 0 ? chans_add(ed_mz, lst_n >= 0 ? ed_back_app : -1, &ed_c) : chans_set(ed_mz, ed_i, &ed_c);
	}
	channels_open(z);
	if (save && ed_i >= 0) { lst_i = ed_i; lst_top = lst_i >= LROWS ? lst_i - LROWS + 1 : 0; }
	if (save && ed_i < 0 && ok) { int n = zone_len(z), at = ed_back_app < 0 || ed_back_app > n - 1 ? n - 1 : ed_back_app; lst_i = at; lst_top = lst_i >= LROWS ? lst_i - LROWS + 1 : 0; }
	app_id = A_CHANNELS; channels_draw();
	if (save) toast(!ok ? "Not saved: flash full or busy" : ed_msg ? ed_msg : "Saved");
	else if (ed_msg) toast(ed_msg);
	ed_msg = 0;
}
static void ed_show(int all)	// the screen after a change: the rows (or only this one), then any message
{
	if (all) ched_draw(); else { list_row(lst_i); list_hint(ched_keys()); }	// (the keys: typing may have ended)
	if (ed_msg) { toast(ed_msg); ed_msg = 0; }
}
static void ched_key(int k)
{
	int f = lst_i < ed_nr ? ed_rows[lst_i] : EF_NAME;
	if (k == K_BACK) { if (ed_typing) { int n = (int)strlen(ed_buf); if (n) ed_buf[n - 1] = 0; else { ed_typing = 0; list_hint(ched_keys()); } list_row(lst_i); return; } ched_leave(1); return; }
	if (k == K_STAR && !ed_typing) { ched_leave(0); toast("Not changed"); return; }
	if (k == K_UP || k == K_DOWN) {
		if (ed_typing) {
			int n = ed_nr; uint8_t was[20]; memcpy(was, ed_rows, sizeof was);
			ched_commit_typing(); ed_build();
			if (n != ed_nr || memcmp(was, ed_rows, sizeof was)) ched_draw(); else { list_row(lst_i); list_hint(ched_keys()); }
		}
		{ const char *h0 = ched_keys(); list_key(k); if (ched_keys() != h0) list_hint(ched_keys()); }	// (the RX list row's own line)
		if (ed_msg) { toast(ed_msg); ed_msg = 0; }
		return;
	}
	if (ed_typing && k == K_OK) { ched_commit_typing(); ed_build(); ed_show(1); return; }
	if (k >= K_0 && k <= K_9 && ed_typable(f)) {
		if (!ed_typing) { ed_typing = 1; ed_buf[0] = 0; mt_tap = -1; list_hint(ched_keys()); }
		int n = (int)strlen(ed_buf), d = k - K_0;
		if (ed_letters(f)) multitap(ed_buf, f == EF_NAME ? 13 : 7, k);
		else if (f == EF_NAC || f == EF_TNAC) {	// hex: 2 also A B C, 3 also D E F (pressed again in a second)
			static const char *const hx[10] = { "0", "1", "2ABC", "3DEF", "4", "5", "6", "7", "8", "9" };
			if (d == mt_tap && mt_ms < 1000 && n && hx[d][1]) { const char *s = hx[d]; int j = 0; while (s[j] && s[j] != ed_buf[n - 1]) j++; ed_buf[n - 1] = s[s[j] && s[j + 1] ? j + 1 : 0]; }
			else if (n < 3) { ed_buf[n] = (char)('0' + d); ed_buf[n + 1] = 0; }
			mt_tap = d; mt_ms = 0;
		}
		else if (n < 11) { ed_buf[n] = (char)('0' + d); ed_buf[n + 1] = 0; }
		list_row(lst_i); return;
	}
	if (k == K_STAR && ed_typing && (f == EF_RX || f == EF_TX)) { int n = (int)strlen(ed_buf); if (n < 11) { ed_buf[n] = '.'; ed_buf[n + 1] = 0; } list_row(lst_i); return; }
	if (k == K_STAR && ed_typing && f == EF_TG && ed_c.digital == CHM_DPMR) {	// 1.7: dPMR's '*', any digit from here on
		int n = (int)strlen(ed_buf); if (n < 7 && (!n || ed_buf[n - 1] != '*')) { ed_buf[n] = '*'; ed_buf[n + 1] = 0; } list_row(lst_i); return;
	}
	if (k == K_HASH && f == EF_TX) { ed_c.tx = ed_c.tx ? 0 : ed_c.rx; list_row(lst_i); return; }	// #: receive only / back
	if (k == K_OK || k == K_P1 || k == K_P2) {
		int dir = k == K_P1 ? -1 : 1;
		if (ed_typing) ched_commit_typing();	// (P1 / P2 while typing: what was typed first)
		if (k == K_OK && (f == EF_NAME || f == EF_RX || f == EF_TX || f == EF_TG || f == EF_ID || f == EF_ROOM || f == EF_M17REF || f == EF_DSRPT || f == EF_DSNUM)) {
			ed_typing = 1; ed_buf[0] = 0; mt_tap = -1; list_row(lst_i); list_hint(ched_keys()); return;	// OK types these (P1 / P2 step)
		}
		int n = ed_nr; uint8_t was[20]; memcpy(was, ed_rows, sizeof was);
		if (f != EF_NAME && f != EF_RX && f != EF_TX) ed_change(f, dir);
		ed_build();
		ed_show(n != ed_nr || memcmp(was, ed_rows, sizeof was));
	}
}

// 1.7 (the PC simulator's tests): the editor's rows, so a test can walk them without reading the screen
int ui_ched_n(void) { return app_id == A_CHEDIT ? lst_n : 0; }
int ui_ched_row(int i, char *a, char *b) { if (app_id != A_CHEDIT || i < 0 || i >= lst_n) return 0; ed_row(i, a, b); return 1; }

// ---- your zones in the channel list: # edit, * delete (twice), 2 / 8 move, 5 add here, 7 priority, 1 find, 3 / 9 page ----
static uint32_t del_ms = 999999; static int del_i = -1;
static int channels_key11(int k)	// 1: handled
{
	int mine = zone_is_mine(ch_zone);
	if (k == K_1) { open_app(A_FIND); return 1; }
	if ((k == K_3 || k == K_9) && lst_n) {	// a page up / down
		int step = k == K_9 ? LROWS : -LROWS;
		lst_i = lst_i + step < 0 ? 0 : lst_i + step >= lst_n ? lst_n - 1 : lst_i + step;
		lst_top = lst_i < lst_top ? lst_i : lst_i >= lst_top + LROWS ? lst_i - LROWS + 1 : lst_top;
		channels_draw(); return 1;
	}
	if (k == K_7 && lst_n) {
		int pz, pi; if (radio_prio(&pz, &pi) && pz == ch_zone && pi == lst_i) { radio_set_prio(-1, 0); toast("Priority channel off"); }
		else { radio_set_prio(ch_zone, lst_i); toast(settings[SET_PRIOW].v ? "Priority channel set" : "Priority set: turn on Settings > Scan > Priority ch."); }
		return 1;
	}
	if (k == K_4 && lst_n) {		// 1.3: left out of scans for good, or back in
		int on = !radio_chan_skip(ch_zone, lst_i);
		if (radio_chan_skip_set(ch_zone, lst_i, on)) { list_row(lst_i); toast(on ? "Left out of scans" : "Back in the scans"); }
		else toast("Yours, Memories and WaveX's channels only");
		return 1;
	}
	if (!mine) return 0;
	if (k == K_HASH && lst_n) { ched_open(ch_zone, lst_i, zone_chan(ch_zone, lst_i)); return 1; }
	if (k == K_5) {				// a new channel after this one: what the radio is on now
		chan_t c; memset(&c, 0, sizeof c);
		if (radio_is_vfo()) {
			static const uint8_t rec[9] = { 0, 1, 3, 2, 4, 5, 6, 7, 8 };	// the card's modes (FM DMR P25 NXDN NXDN96 dPMR YSF M17 D-STAR) as the record's
			c.rx = rv.hz; c.tx = radio_tx_hz(); c.rx_tone = radio_tone(); c.tx_tone = radio_tx_tone(); c.wide = (uint8_t)radio_wide();
			c.digital = rv.mode <= 8 ? rec[rv.mode] : 0;	// 1.4: the VFO's mode (only DMR was kept: a P25 or NXDN frequency became an FM channel)
			if (!c.digital && (rv.mode == 9 || rv.am)) c.am = rv.mode == 9 ? 2 : 1;	// SSB / AM (the air band): receive only
			strcpy(c.name, "New");
		}
		else c = *zone_chan(radio_zone(), radio_index());
		c.cc = c.cc ? c.cc : 1; c.ts = c.ts ? c.ts : 1;
		ed_back_app = lst_n ? lst_i + 1 : 0;
		ched_open(ch_zone, -1, &c); return 1;
	}
	if (k == K_STAR && lst_n) {
		if (del_i == lst_i && del_ms < 2000) {
			del_i = -1;
			int ok = chans_remove(zone_mine_index(ch_zone), lst_i);
			int keep = lst_i; channels_open(ch_zone); lst_i = keep < lst_n ? keep : lst_n - 1; if (lst_i < 0) lst_i = 0; lst_top = lst_i >= LROWS ? lst_i - LROWS + 1 : 0;
			channels_draw(); toast(ok ? "Deleted" : "Not deleted"); return 1;
		}
		del_i = lst_i; del_ms = 0; toast("Press * again to delete"); return 1;
	}
	if ((k == K_2 || k == K_8) && lst_n > 1) {
		int to = lst_i + (k == K_8 ? 1 : -1);
		if (to < 0 || to >= lst_n) return 1;
		if (chans_move(zone_mine_index(ch_zone), lst_i, to)) { lst_i = to; lst_top = lst_i < lst_top ? lst_i : lst_i >= lst_top + LROWS ? lst_i - LROWS + 1 : lst_top; channels_draw(); }
		else toast("Not moved");
		return 1;
	}
	return 0;
}
static int zones_key11(int k)
{
	if (k != K_HASH) return 0;
	char nm[80] = "My channels"; int n = chans_zones();
	if (n) { char *p = put_s(nm, "Zone "); put_u(p, (uint32_t)n + 1, 1, ' '); }
	int z = radio_new_zone(nm);	// 1.2: the zone in use keeps its place (radio_channels_reload took it back to WaveX)
	if (z < 0) { toast("No room for another zone"); return 1; }
	channels_open(3 + z); app_id = A_CHANNELS; channels_draw();
	toast("New zone: 5 adds a channel"); return 1;
}

// ---- Find: type part of a name (letters on 2-9); every zone is searched ----
#define NFOUND 40
static char fd_q[13]; static int fd_n; static uint8_t fd_z[NFOUND]; static uint16_t fd_i[NFOUND]; static int fd_dirty;
static int has_text(const char *s, const char *q)
{
	for (; *s; s++) {
		int i = 0;
		while (q[i] && s[i]) { char a = s[i], b = q[i]; if (a >= 'a' && a <= 'z') a = (char)(a - 32); if (a != b) break; i++; }
		if (!q[i]) return 1;
	}
	return 0;
}
static void find_run(void)
{
	fd_n = 0;
	if (!fd_q[0]) return;
	for (int z = 0; z < zone_count() && fd_n < NFOUND; z++)
		for (int i = 0, n = zone_len(z); i < n && fd_n < NFOUND; i++)
			if (has_text(zone_chan(z, i)->name, fd_q)) { fd_z[fd_n] = (uint8_t)z; fd_i[fd_n] = (uint16_t)i; fd_n++; }
}
static void find_row(int i, char *a, char *b)
{
	const chan_t *c = zone_chan(fd_z[i], fd_i[i]);
	strncpy(a, c->name, 12); a[12] = 0;
	put_freq(b, c->rx, 3);
}
static void find_draw(void)
{
	app_title("Find");
	gfx_round(CARD_X, LIST_Y - 6, CARD_W, 30, 10, C_CARD, C_BG);
	gfx_fill(16, LIST_Y, 190, 18, C_CARD);
	gfx_text(&f_small, 16, LIST_Y, fd_q[0] ? fd_q : "Type a name: letters 2-9", fd_q[0] ? C_TEXT : C_DIM, C_CARD);
	gfx_fill(0, LIST_Y + 30, SAFE_W, LROWS * LROW_H - 30 + 30, C_BG);
	int save_top = lst_top;
	// the results under the search box: four rows
	int rows = fd_n - lst_top < 4 ? fd_n - lst_top : 4;
	for (int r = 0; r < rows; r++) {
		int i = lst_top + r, y = LIST_Y + 32 + r * 40, sel = i == lst_i;
		char a[64] = "", b[64] = "";
		find_row(i, a, b);
		gfx_round(6, y, 208, 38, 10, sel ? C_SELBG : C_CARD, C_BG);
		gfx_text(&f_small, 16, y + 10, a, sel ? C_SELTX : C_TEXT, sel ? C_SELBG : C_CARD);
		gfx_text_r(&f_small, 204, y + 10, b, sel ? C_SELTX : C_DIM, sel ? C_SELBG : C_CARD);
	}
	if (fd_q[0] && !fd_n) gfx_text_c(&f_small, SAFE_W / 2, LIST_Y + 60, "Nothing found", C_DIM, C_BG);
	lst_top = save_top;
	gfx_text_c(&f_tiny, SAFE_W / 2, 276, "OK: listen   Up/Down   Back: delete", C_DIM, C_BG);
}
static void find_open(void) { fd_q[0] = 0; fd_n = 0; lst_i = lst_top = 0; lst_n = 0; mt_tap = -1; }
static void find_key(int k)
{
	if (k >= K_0 && k <= K_9) { multitap(fd_q, 12, k); fd_dirty = 1; find_run(); lst_i = lst_top = 0; find_draw(); return; }
	if (k == K_OK && fd_n) { radio_select(fd_z[lst_i], fd_i[lst_i]); screen = S_HOME; home_draw(); return; }
	if ((k == K_UP || k == K_DOWN) && fd_n) {
		lst_i = (lst_i + (k == K_DOWN ? 1 : fd_n - 1)) % fd_n;
		if (lst_i < lst_top) lst_top = lst_i;
		if (lst_i >= lst_top + 4) lst_top = lst_i - 3;
		find_draw();
	}
}
static int find_back(void) { int n = (int)strlen(fd_q); if (!n) return 0; fd_q[n - 1] = 0; mt_tap = -1; find_run(); lst_i = lst_top = 0; find_draw(); return 1; }

// ---- the weather alert: a full screen, a chime every 3 s, any key ends it ----
static uint32_t wxa_chime;
static void wxalert_draw(void)
{
	const same_msg_t *m = wx_alert_msg();	// what its SAME header said (weather.inc), when one came
	if (m) {
		color_t c = wx_level_col(same_event_level(m->ev)); if (c == C_DIM) c = C_ORANGE;
		gfx_clear(C_BG);
		gfx_round(CARD_X, 40, CARD_W, 222, 18, c, C_BG);
		gfx_icon(SAFE_W / 2 - 15, 50, icons[IC_WEATHER], ICON_SIZE, C_WHITE, c);
		wx_alert_body(m, wx_hist_mine[0], 92, C_WHITE, c);
		char t[48], *p = put_s(t, "NOAA "); p = put_freq(p, radio_wx_alert_hz(), 3);
		gfx_text_c(&f_tiny, SAFE_W / 2, 242, t, C_WHITE, c);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, "Listening now. Any key: back", C_DIM, C_BG);
		return;
	}
	gfx_clear(C_BG);
	gfx_round(CARD_X, 40, CARD_W, 210, 18, C_ORANGE, C_BG);
	gfx_icon(SAFE_W / 2 - 15, 56, icons[IC_WEATHER], ICON_SIZE, C_WHITE, C_ORANGE);
	gfx_text_c(&f_big, SAFE_W / 2, 100, "WEATHER", C_WHITE, C_ORANGE);
	gfx_text_c(&f_big, SAFE_W / 2, 134, "ALERT", C_WHITE, C_ORANGE);
	char t[80], *p = put_s(t, "NOAA "); p = put_freq(p, radio_wx_alert_hz(), 3);
	gfx_text_c(&f_small, SAFE_W / 2, 178, t, C_WHITE, C_ORANGE);
	gfx_text_c(&f_small, SAFE_W / 2, 204, "1050 Hz alert tone heard", C_WHITE, C_ORANGE);
	gfx_text_c(&f_tiny, SAFE_W / 2, 270, "Listening now. Any key: back", C_DIM, C_BG);
}
static void wxalert_enter(void)		// an alert begins, or a new one arrives while one plays: the screen and its chime
{
	backlight(1);
	screen = S_APP;
	app_id = A_WXALERT;
	wxalert_draw();
	wxa_chime = 3000;
}
static void wxalert_tick(uint32_t ms)
{
	static int was;
	int on = radio_wx_alert();
	if (on && !was) wxalert_enter();
	was = on;
	if (on && (wxa_chime += ms) >= 3000) { wxa_chime = 0; beep_tone(1050, 300); beep_tone(0, 100); beep_tone(1050, 300); beep_done(); }
}

// ---- the sleep timer: the radio turns itself off after the time set (main.c asks ui_sleep_due) ----
static uint32_t sleep_ms, sleep_left_ms;
static void sleep11_set(int v) { static const uint32_t m[] = { 0, 15, 30, 60, 120 }; sleep_left_ms = m[v % 5] * 60000u; sleep_ms = 0; if (v && !restoring) toast("Sleep timer on"); }
static void sleep11_tick(uint32_t ms)
{
	if (!sleep_left_ms) return;
	uint32_t was = sleep_left_ms;
	sleep_left_ms = sleep_left_ms > ms ? sleep_left_ms - ms : 1;
	if (was > 60000 && sleep_left_ms <= 60000) toast("Sleep: off in 1 minute");
}
int ui_sleep_due(void) { return sleep_left_ms == 1; }

// ---- the satellite pass alarm: a chime and a note this long before a pass begins ----
static double pa_said[MAXSATS];
static void pass_alarm_tick(uint32_t ms)
{
	static uint32_t t;
	if (!settings[SET_SATALARM].v || !gps.have_time || !have_pos() || (t += ms) < 200) return;
	t = 0;
	if (!(screen == S_APP && app_id == A_SAT)) sats_step(jd_now(), obs_lat(), obs_lon(), 1);
	double now = jd_now(), lead = (settings[SET_SATALARM].v == 1 ? 5.0 : 10.0) / 1440.0;
	for (int i = 0; i < NSATS; i++) {
		double r = passes[i].rise_jd;
		if (r > now && r - now <= lead && pa_said[i] != r && passes[i].max_el >= 10.0) {
			pa_said[i] = r;
			char t2[80], *p = put_s(t2, satdefs[i].name); p = put_s(p, " pass in "); put_u(p, (uint32_t)((r - now) * 1440.0 + 0.5), 1, ' '); p = t2 + strlen(t2); put_s(p, " min");
			backlight(1); toast(t2); beep_tone(880, 120); beep_tone(0, 60); beep_tone(1175, 160); beep_done();
		}
	}
}

// ---- Tools > GPS track ----
static uint32_t tr_clear_ms = 999999;
static void trackapp_draw(void)
{
	char t[80], *p;
	app_title("GPS track");
	gfx_round(CARD_X, 56, CARD_W, 150, 14, C_CARD, C_BG);
	uint32_t ev = track_every();
	p = put_s(t, ev ? "Logging every " : "Not logging");
	if (ev) { if (ev >= 60) { p = put_u(p, ev / 60, 1, ' '); put_s(p, " min"); } else { p = put_u(p, ev, 1, ' '); put_s(p, " s"); } }
	gfx_text(&f_small, 16, 66, t, ev ? C_GREEN : C_DIM, C_CARD);
	p = put_u(t, track_points(), 1, ' '); put_s(p, " points saved");
	gfx_text(&f_med, 16, 96, t, C_TEXT, C_CARD);
	gfx_text(&f_small, 16, 130, gps.fix ? "GPS: fix" : "GPS: no fix yet", gps.fix ? C_GREEN : C_ORANGE, C_CARD);
	gfx_text(&f_tiny, 16, 160, "GPX file: on the cable, at", C_DIM, C_CARD);
	gfx_text(&f_tiny, 16, 178, "wavexradio.com/dm32 > Track", C_DIM, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 262, "OK: start / stop   * twice: clear", C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 278, "Settings > Scan & more: how often", C_DIM, C_BG);
}
static void trackapp_key(int k)
{
	if (k == K_OK) { settings[SET_TRACK].v = track_every() ? 0 : (settings[SET_TRACK].v ? settings[SET_TRACK].v : 2); if (!track_every() && !settings[SET_TRACK].v) settings[SET_TRACK].v = 2; settings_apply(SET_TRACK); trackapp_draw(); return; }
	if (k == K_STAR) { if (tr_clear_ms < 2000) { track_clear(); toast("Track cleared"); trackapp_draw(); tr_clear_ms = 999999; } else { tr_clear_ms = 0; toast("Press * again to clear"); } }
}

// ---- Tools > Freq counter (experimental): the receiver chip's own counter finds a strong nearby transmitter ----
static uint32_t fc_last, fc_same;
static void fcount_draw(int full)
{
	char t[80], *p;
	if (full) { app_title("Freq counter"); gfx_text_c(&f_tiny, SAFE_W / 2, 262, "Key up a radio close to this one", C_DIM, C_BG); gfx_text_c(&f_tiny, SAFE_W / 2, 278, "Experimental: OK tunes to it", C_DIM, C_BG); }
	if (full) gfx_round(CARD_X, 70, CARD_W, 120, 14, C_CARD, C_BG);	// 1.5: the card once, the figures in panels (issue #74)
	uint32_t raw0d = 0, raw0e = 0; int v = rf_counter_read(&raw0d, &raw0e);
	if (v > 0 && (uint32_t)v == fc_last) fc_same++; else fc_same = 0;
	if (v > 0) fc_last = (uint32_t)v;
	if (fc_last) { p = put_freq(t, fc_last * 10u, 4); put_s(p, " MHz"); } else put_s(t, "Listening...");
	gfx_text_box(&f_big, CARD_X + 6, 96, CARD_W - 12, 40, (CARD_W - 12 - gfx_text_w(&f_big, t)) / 2, 4, t, fc_same >= 2 ? C_GREEN : C_DIM, C_CARD);
	p = put_s(t, "0D "); for (int i = 12; i >= 0; i -= 4) *p++ = "0123456789ABCDEF"[(raw0d >> i) & 15];
	p = put_s(p, "  0E "); for (int i = 12; i >= 0; i -= 4) *p++ = "0123456789ABCDEF"[(raw0e >> i) & 15]; *p = 0;
	gfx_text_box(&f_tiny, CARD_X + 6, 156, CARD_W - 12, 20, (CARD_W - 12 - gfx_text_w(&f_tiny, t)) / 2, 4, t, C_DIM, C_CARD);
}

#include "vor.inc"	// Tools > VOR

// ---- 1.1: typing a custom repeater offset (kHz, # for + / -) or a custom DMR talk group, from Settings ----
// (1.3: the UTC offset; 1.5.1 (GitHub #111): kind 4, the APRS frequency, six digits, 144630 = 144.630 MHz)
static int ne_kind; static uint32_t ne_val; static int ne_neg;
static int ne_nd, ne_fresh;		// kind 4: the digits typed so far; the one shown is replaced by the first digit
// 1.5 (GitHub #75): the UTC offset also steps with Up / Down through the offsets in use (whole hours, :30 and :45), and
// the local time it gives shows as it changes
static const int16_t utc_offs[] = { -720, -660, -600, -570, -540, -480, -420, -360, -300, -240, -210, -180, -120, -60, 0, 60, 120, 180,
	210, 240, 270, 300, 330, 345, 360, 390, 420, 480, 525, 540, 570, 600, 630, 660, 720, 765, 780, 840 };
static int ne_minutes(void) { return (int)(ne_val / 100 * 60 + (ne_val % 100 > 59 ? 59 : ne_val % 100)) * (ne_neg ? -1 : 1); }
static void ne_set_minutes(int m) { ne_neg = m < 0; if (m < 0) m = -m; ne_val = (uint32_t)(m / 60 * 100 + m % 60); }
static void nument_draw(void)
{
	char t[32], *p;
	app_title(ne_kind == 1 ? "Custom offset" : ne_kind == 3 ? "UTC offset" : ne_kind == 4 ? "APRS frequency" : "Talk group");
	gfx_round(CARD_X, 70, CARD_W, 110, 14, C_CARD, C_BG);
	p = t;
	if (ne_kind == 1) { *p++ = ne_neg ? '-' : '+'; p = put_u(p, ne_val / 1000, 1, ' '); *p++ = '.'; p = put_u(p, ne_val % 1000, 3, '0'); put_s(p, " MHz"); }
	else if (ne_kind == 3) { p = put_s(p, "UTC"); *p++ = ne_neg ? '-' : '+'; p = put_u(p, ne_val / 100, 1, ' '); *p++ = ':'; put_u(p, ne_val % 100, 2, '0'); }	// hours:minutes
	else if (ne_kind == 4) {		// "144.6__ MHz": the digits so far, the rest to come
		char d[7]; uint32_t v = ne_val; for (int k = ne_nd - 1; k >= 0; k--) { d[k] = (char)('0' + v % 10); v /= 10; }
		for (int k = 0; k < 6; k++) { if (k == 3) *p++ = '.'; *p++ = k < ne_nd ? d[k] : '_'; }
		put_s(p, " MHz");
	}
	else { if (ne_val) put_u(p, ne_val, 1, ' '); else put_s(p, "_"); }
	gfx_text_c(&f_big, SAFE_W / 2, ne_kind == 3 ? 82 : 104, t, C_TEXT, C_CARD);
	if (ne_kind == 3) {
		if (gps.tod_ok) {		// the local time with this offset (no summer time: the offset is the whole of it)
			int lm = ((gps.hour * 60 + gps.minute + ne_minutes()) % 1440 + 1440) % 1440, h = lm / 60;
			p = put_s(t, "Local time "); if (!settings[SET_HOURS].v) h = h % 12 ? h % 12 : 12;
			p = put_u(p, (uint32_t)h, 1, ' '); *p++ = ':'; p = put_u(p, (uint32_t)(lm % 60), 2, '0');
			p = put_s(p, "   UTC "); p = put_u(p, gps.hour, 2, '0'); *p++ = ':'; put_u(p, gps.minute, 2, '0');
			gfx_text_c(&f_small, SAFE_W / 2, 126, t, C_TEXT, C_CARD);
		} else gfx_text_c(&f_small, SAFE_W / 2, 126, "No time yet (GPS)", C_DIM, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 152, "Up Dn: change   or type 545 = 5:45", C_DIM, C_CARD);
	}
	else if (ne_kind == 4) {
		gfx_text_c(&f_tiny, SAFE_W / 2, 136, "Type 144630 for 144.630 MHz", C_DIM, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 154, "144.000 to 148.000 MHz", C_DIM, C_CARD);
	}
	else gfx_text_c(&f_tiny, SAFE_W / 2, 150, ne_kind == 1 ? "Type kHz: 7600 = 7.6 MHz" : ne_kind == 5 ? "On this channel until you change it" : "Any DMR talk group number", C_DIM, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 262, ne_kind == 1 || ne_kind == 3 ? "#: + / -   OK: save   Back: delete" : "OK: save   Back: delete", C_DIM, C_BG);
}
static void nument_open(int kind)
{
	ne_kind = kind;
	if (kind == 1) { int32_t o = custom_offs(); ne_neg = o < 0; ne_val = (uint32_t)(o < 0 ? -o : o) / 1000; }
	else if (kind == 3) { int m = tz_custom(); ne_neg = m < 0; if (m < 0) m = -m; ne_val = (uint32_t)(m / 60 * 100 + m % 60); }
	else if (kind == 4) { uint32_t k = aprs_custom_khz(); ne_val = k ? k : radio_aprs_hz() / 1000; ne_nd = 6; ne_fresh = 1; }	// the one in use to start
	else if (kind == 5) ne_val = ne_seed;	// Quick settings: a talk group on this channel, for now (PR #153)
	else ne_val = custom_tg();
	screen = S_APP; app_id = A_NUMENT; nument_draw();
}
static void nument_key(int k)
{
	if (ne_kind == 4) {		// 1.5.1 (#111): the APRS frequency
		if (k >= K_0 && k <= K_9) { if (ne_fresh) ne_val = 0, ne_nd = 0, ne_fresh = 0; if (ne_nd < 6) { ne_val = ne_val * 10 + (uint32_t)(k - K_0); ne_nd++; } nument_draw(); return; }
		if (k == K_BACK && ne_nd) { ne_val /= 10; ne_nd--; ne_fresh = 0; nument_draw(); return; }
		if (k == K_OK) {		// 4 or 5 digits are the rest zero: 14463 is 144.630
			uint32_t v = ne_val; for (int d = ne_nd; d < 6; d++) v *= 10;
			if (ne_nd < 4 || v < 144000 || v > 148000) { toast("144.000 to 148.000 MHz"); return; }
			aprs_custom_set(v); settings_dirty(); settings_apply(SET_APRSF); nument_want = 0; toast("APRS frequency saved");
		} else if (k != K_BACK) return;
		if (settings[SET_APRSF].v == APRS_CUSTOM && !aprs_custom_khz()) { settings[SET_APRSF].v = aprsf_last; settings_apply(SET_APRSF); }	// left with none: the list's again
		screen = S_SETTINGS; settings_draw();
		return;
	}
	if (k >= K_0 && k <= K_9) { uint32_t m = ne_kind == 1 ? 99999 : ne_kind == 3 ? 1400 : 16777215; uint32_t v = ne_val * 10 + (uint32_t)(k - K_0); if (v <= m) ne_val = v; nument_draw(); return; }
	if (k == K_HASH && (ne_kind == 1 || ne_kind == 3)) { ne_neg = !ne_neg; nument_draw(); return; }
	if ((k == K_UP || k == K_DOWN) && ne_kind == 3) {	// 1.5: the next offset in use, up or down
		int m = ne_minutes(), n = (int)(sizeof utc_offs / sizeof utc_offs[0]), j;
		if (k == K_UP) { for (j = 0; j < n && utc_offs[j] <= m; j++) ; if (j < n) ne_set_minutes(utc_offs[j]); }
		else { for (j = n - 1; j >= 0 && utc_offs[j] >= m; j--) ; if (j >= 0) ne_set_minutes(utc_offs[j]); }
		nument_draw(); return;
	}
	if (k == K_BACK && ne_val) { ne_val /= 10; nument_draw(); return; }
	if (k == K_OK || k == K_BACK) {
		if (k == K_OK) {
			if (ne_kind == 1) { int32_t o = (int32_t)ne_val * 1000 * (ne_neg ? -1 : 1); memcpy(&saved.x[126], &o, 4); settings_dirty(); settings_apply(SET_OFFS); nument_want = 0; toast("Offset saved"); }
			else if (ne_kind == 3) {		// 1.3: the UTC offset, hours and minutes
				if (ne_val % 100 > 59 || ne_val > 1400) { toast("Minutes 00-59, up to 14:00"); return; }
				int16_t m = (int16_t)((int)(ne_val / 100 * 60 + ne_val % 100) * (ne_neg ? -1 : 1)); memcpy(&saved.x[137], &m, 2); settings_dirty(); nument_want = 0; toast("Time zone saved");
				if (gps.tod_ok) local_time();
				region_update(); status_bar();	// 1.5: the new time at once
			}
			else if (ne_kind == 5) {	// Quick settings (PR #153): on this channel until you change channel, as Contacts
				int d = radio_digital(); uint32_t top = d == 1 || d == 5 ? 16777215u : 65535u;
				if (!ne_val || ne_val > top) { toast(top > 65535 ? "1-16777215" : "1-65535"); return; }
				radio_dst_set(ne_val, 1); nument_want = 0; toast("Talk group on this channel\n(until you change channel)");
			}
			else if (ne_val) { memcpy(&saved.x[130], &ne_val, 4); settings_dirty(); settings_apply(SET_TG); nument_want = 0; toast("Talk group saved"); }
		}
		screen = S_SETTINGS; settings_draw();
	}
}
