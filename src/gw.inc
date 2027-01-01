// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// ---- Reflectors (Tools): talking through a hotspot or a repeater with Pi-Star / MMDVMHost and G4KLX's gateways.
// What the gateways listen for, as their code has it:
//   D-STAR (ircDDBGateway / DStarGateway, RepeaterHandler.cpp): RPT1 the hotspot's callsign and module, RPT2 its
//     gateway (G), the repeater flag; URCALL "REF030CL" links (six letters, the module, L), "       U" unlinks,
//     "       I" says the link, "       E" is the echo test. MMDVMHost drops any other header.
//   M17 (M17Gateway, the M17 Project's since G4KLX dropped M17 in 2025; WPSD-M17): the destination "M17-USA C" or
//     "URF097  B" links (the reflector padded to 8, the module 9th), UNLINK, INFO, ECHO.
//   P25 / NXDN (P25Gateway, NXDNGateway): the talk group is the reflector; 9999 unlinks, 10 is the parrot.
//   YSF (YSFGateway, DGIdGateway): WIRES-X rooms (Tools > WIRES-X) and the DG-ID sent.
//   DMR (BrandMeister, TGIF and others): a private call to 4000 unlinks, to 5000 says the link, to 9990 is the parrot.
//   DMR+ (IPSC2 servers): a private call to 4001-4999 links that reflector, to 5000 asks the link, to 4000 unlinks; talk
//     on TG9 time slot 2. With DMRGateway and more than one network, a gateway prefix (Settings row) steers those calls.
//   XLX through DMRGateway (its [XLX Network], DMRGateway.cpp; Base=64000 in its DMRGateway.ini, as Pi-Star): on the
//     XLX slot (Slot=, 1 in its .ini) a private call to Base+4000+nnn links XLXnnn, to Base+1..26 module A..Z, to
//     Base unlinks, to Base+1000 says the link (a voice prompt); talk on TG 6 (TG=).
// Included by ui.c after wx11.inc. Settings: radio.c (Gateways)
#include "dstar_refl.h"
#include "m17_refl.h"

enum { GR_ROUTE, GR_GWCALL, GR_MODULE, GR_TALK, GR_LINK, GR_UNLINK, GR_INFO,
       GR_M17TALK, GR_M17LINK, GR_M17UNLINK, GR_M17INFO,
       GR_TG, GR_TGUNLINK, GR_PARROT, GR_DGID, GR_WIRESX, GR_DMRUNLINK, GR_DMRPARROT,
       GR_DMRSTATUS, GR_XLXLINK, GR_XLXMOD, GR_XLXSTATUS, GR_XLXUNLINK, GR_DMRPLINK, GR_DMRPREFIX };	// (EA7JRS, PR #105: DMR+)
static uint8_t gw_rows[10]; static int gw_nrows, gw_mode;
static int gw_v;			// 0 the rows, 1 D-STAR reflectors, 2 the module letter, 3 letters typed, 4 a number typed
static int gw_list, gw_kind, gw_pick, gw_jump;	// the reflector list (0 D-STAR, 1 M17), REF / XRF / DCS, the one picked, digits typed
static char gw_mod = 'C';		// the reflector's module
static char gw_txt[10]; static int gw_txt_what;	// letters: 0 the gateway's callsign, 1 an M17 reflector (after "M17-")
static int gw_typed;			// the M17 reflector was typed, not picked
static uint32_t gw_num; static int gw_num_n, gw_num_what;	// a number: 0 a talk group to link, 1 the DG-ID, 3 an XLX reflector
static uint32_t gw_burst_ms;		// a command on the air: PTT up after 1.2 s
static int gw_parrot;			// DMR: PTT talks to the parrot (9990) while this app is open
static uint16_t gw_xlx_last = 0xFFFF; static char gw_xlx_mod;	// the XLX reflector and module last asked for
#define XLX_BASE 64000u			// DMRGateway.ini's [XLX Network] Base (Pi-Star's too)
// EA7JRS (PR #105): the DMR+ reflector last linked, and the gateway prefix (0 none, 1-9) kept in x[39] bits 4-7
// (bit 0: M17 "talk to"). With a prefix, a private call to 4001-4999 goes to prefix*10000 + the reflector.
static uint16_t gw_dmrp_last;
#define DMRP_PFX ((uint32_t)(saved.x[39] >> 4))
static uint32_t dmrp_id(uint32_t n) { return DMRP_PFX && DMRP_PFX <= 9 ? DMRP_PFX * 10000u + n : n; }

static void gw_build(void)
{
	gw_mode = radio_digital(); gw_nrows = 0;
	static const uint8_t ds[] = { GR_ROUTE, GR_GWCALL, GR_MODULE, GR_TALK, GR_LINK, GR_UNLINK, GR_INFO };
	static const uint8_t ds_direct[] = { GR_ROUTE, GR_TALK };
	static const uint8_t m17[] = { GR_M17TALK, GR_M17LINK, GR_M17UNLINK, GR_M17INFO };
	static const uint8_t tg[] = { GR_TG, GR_TGUNLINK, GR_PARROT };
	static const uint8_t ysf[] = { GR_DGID, GR_WIRESX };
	static const uint8_t dmr[] = { GR_DMRPLINK, GR_DMRUNLINK, GR_DMRSTATUS, GR_DMRPARROT, GR_XLXLINK, GR_XLXMOD, GR_XLXSTATUS, GR_XLXUNLINK, GR_DMRPREFIX };
	const uint8_t *r = 0; int n = 0;
	if (gw_mode == 8) { if (saved.x[28]) { r = ds; n = sizeof ds; } else { r = ds_direct; n = sizeof ds_direct; } }
	else if (gw_mode == 7) { r = m17; n = sizeof m17; }
	else if (gw_mode == 2 || gw_mode == 3 || gw_mode == 4) { r = tg; n = sizeof tg; }
	else if (gw_mode == 6) { r = ysf; n = sizeof ysf; }
	else if (gw_mode == 1) { r = dmr; n = sizeof dmr; }
	for (int i = 0; i < n; i++) gw_rows[gw_nrows++] = r[i];
}
static uint32_t gw_tg_now(void) { return gw_mode == 3 ? radio_p25_tg() : saved.nxdn_tg ? saved.nxdn_tg : 1; }
static void gw_row(int i, char *a, char *b)
{
	char r1[9], r2[9];
	switch (gw_rows[i]) {
	case GR_ROUTE: put_s(a, "Route"); put_s(b, saved.x[28] ? "Gateway" : "Direct"); break;
	case GR_GWCALL: put_s(a, "Gateway"); if (radio_dstar_via(r1, r2)) put_s(b, r1); break;
	case GR_MODULE: put_s(a, "Module"); b[0] = saved.x[29] >= 'A' && saved.x[29] <= 'Z' ? (char)saved.x[29] : 'B'; b[1] = 0; break;
	case GR_TALK: put_s(a, "Talk to"); put_s(b, saved.x[38] == 1 ? "Echo test" : "CQCQCQ"); break;
	case GR_LINK: case GR_M17LINK: put_s(a, "Link reflector"); put_s(b, ">"); break;
	case GR_UNLINK: case GR_M17UNLINK: put_s(a, "Unlink"); put_s(b, "Send"); break;
	case GR_INFO: case GR_M17INFO: put_s(a, "Link status"); put_s(b, "Send"); break;
	case GR_M17TALK: put_s(a, "Talk to"); put_s(b, (saved.x[39] & 1) ? "ECHO" : "@ALL"); break;	// (bit 0; bits 4-7: the DMR+ gateway prefix)
	case GR_TG: put_s(a, "Talk group"); put_u(b, gw_tg_now(), 1, ' '); break;
	case GR_TGUNLINK: put_s(a, "Unlink (9999)"); put_s(b, "Send"); break;
	case GR_PARROT: put_s(a, "Parrot (TG 10)"); put_s(b, gw_tg_now() == 10 ? "On" : "Set"); break;
	case GR_DGID: { int f, d = radio_dgid_sent(&f); put_s(a, "DG-ID sent"); if (!f) put_s(b, "As heard"); else { char *p = put_u(b, (uint32_t)d, 2, '0'); if (f == 2) put_s(p, " (channel)"); } break; }
	case GR_WIRESX: put_s(a, "WIRES-X rooms"); put_s(b, ">"); break;
	case GR_DMRUNLINK: put_s(a, "Unlink (4000)"); put_s(b, "Send"); break;
	case GR_DMRPARROT: put_s(a, "Parrot (9990)"); put_s(b, gw_parrot ? "On" : "Off"); break;
	case GR_DMRSTATUS: put_s(a, "Link status (5000)"); put_s(b, "Send"); break;
	case GR_DMRPLINK: put_s(a, "DMR+ reflector"); if (gw_dmrp_last) put_u(b, gw_dmrp_last, 1, ' '); else put_s(b, ">"); break;	// (EA7JRS)
	case GR_DMRPREFIX: put_s(a, "Gateway prefix"); if (DMRP_PFX && DMRP_PFX <= 9) { b[0] = (char)('0' + DMRP_PFX); b[1] = 0; } else put_s(b, "None"); break;
	case GR_XLXLINK: put_s(a, "XLX reflector"); if (gw_xlx_last <= 999) { b[0] = 'X'; b[1] = 'L'; b[2] = 'X'; put_u(b + 3, gw_xlx_last, 3, '0'); } else put_s(b, ">"); break;
	case GR_XLXMOD: put_s(a, "XLX module"); if (gw_xlx_mod) { b[0] = gw_xlx_mod; b[1] = 0; } else put_s(b, ">"); break;
	case GR_XLXSTATUS: put_s(a, "XLX status"); put_s(b, "Send"); break;
	case GR_XLXUNLINK: put_s(a, "XLX unlink"); put_s(b, "Send"); break;
	}
}
static int dref_first(int k) { return k == 0 ? 0 : k == 1 ? DREF_N_REF : DREF_N_REF + DREF_N_XRF; }
static int dref_count(int k) { return k == 0 ? DREF_N_REF : k == 1 ? DREF_N_XRF : DREF_N_DCS; }
static const char *const dref_kind[3] = { "REF", "XRF", "DCS" };
static void dref_name(int k, int i, char *o)	// "REF030"
{
	const char *n = dstar_refl[dref_first(k) + i];
	put_s(o, dref_kind[k]); o[3] = n[0]; o[4] = n[1]; o[5] = n[2]; o[6] = 0;
}
static int refl_count(void) { return gw_list ? M17REF_N : dref_count(gw_kind); }
static void refl_name(int i, char *o) { if (gw_list) { memcpy(o, m17_refl[i], 8); o[7] = 0; } else dref_name(gw_kind, i, o); }
static const char *refl_desig(int i)	// what digits jump to: after REF / XRF / DCS, M17- or URF / VEX
{
	if (!gw_list) return dstar_refl[dref_first(gw_kind) + i];
	const char *n = m17_refl[i];
	return n[3] == '-' ? n + 4 : n + 3;
}
static int m17_group(int i) { return memcmp(m17_refl[i], m17_refl[0], 3) ? (m17_refl[i][0] == 'U' ? 1 : 2) : 0; }	// M17-, URF, VEX...
static void dref_row(int i, char *a, char *b) { refl_name(i, a); b[0] = 0; }
static void refl_open(int list) { gw_list = list; gw_v = 1; gw_jump = 0; list_set(refl_count(), gw_pick < refl_count() ? gw_pick : 0, dref_row); }
static void gw_card(const char *label, const char *big, const char *l1, const char *l2)
{
	gfx_round(CARD_X, 70, CARD_W, 96, 14, C_CARD, C_BG);
	gfx_text(&f_tiny, 14, 76, label, C_DIM, C_CARD);
	gfx_text_c(gfx_text_w(&f_big, big) <= CARD_W - 16 ? &f_big : &f_med, SAFE_W / 2, 104, big, C_TEXT, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 262, l1, C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 278, l2, C_DIM, C_BG);
}
static void gw_target(char *t)		// what the module step links to: "REF030 C", "M17-USA C"
{
	char *p;
	if (gw_list && gw_typed) { p = put_s(t, "M17-"); p = put_s(p, gw_txt); }
	else { refl_name(gw_pick, t); p = t + strlen(t); }
	*p++ = ' '; *p++ = gw_mod; *p = 0;
}
static void gw_draw(int full)
{
	char t[40], *p;
	(void)full;
	if (gw_v == 1) {
		if (gw_list) { put_s(t, "M17 reflectors"); list_draw(t, "P1 P2: M17- URF VEX  0-9  #: type"); return; }
		p = put_s(t, "D-STAR "); put_s(p, dref_kind[gw_kind]);
		list_draw(t, "P1 P2: REF XRF DCS  0-9: number  OK");
		return;
	}
	if (gw_v == 2) {
		app_title("Module");
		if (gw_list == 2) { p = put_s(t, "XLX module "); *p++ = gw_mod; *p = 0; gw_card("LINK TO", t, "Up Down or 2-9: module letter", "OK: link   Then talk on TG 6"); return; }
		gw_target(t);
		gw_card("LINK TO", t, "Up Down or 2-9: module letter", "OK: link   Back: other reflector");
		return;
	}
	if (gw_v == 3) {
		app_title(gw_txt_what ? "M17 reflector" : "Gateway callsign");
		p = put_s(t, gw_txt_what ? "M17-" : ""); p = put_s(p, gw_txt); put_s(p, "_");
		gw_card(gw_txt_what ? "THE 3 LETTERS AFTER M17-" : "EMPTY: YOUR CALLSIGN", t, "0-9: letters   #: delete", "OK: next   Back: leave it");
		return;
	}
	if (gw_v == 4) {
		app_title(gw_num_what == 3 ? "XLX reflector" : gw_num_what == 2 ? "DMR+ reflector" : gw_num_what ? "DG-ID" : "Talk group");
		if (gw_num_n) put_u(t, gw_num, 1, ' '); else put_s(t, "-");
		if (gw_num_what == 3) { gw_card("XLX REFLECTOR (000-999)", t, "#: delete   OK: link", "Then the module, talk on TG 6"); return; }
		if (gw_num_what == 2) { gw_card("DMR+ REFLECTOR (4001-4999)", t, "#: delete   OK: link", "Then talk on TG 9, time slot 2"); return; }	// (EA7JRS)
		gw_card(gw_num_what ? "DG-ID SENT (0-99)" : "REFLECTOR TALK GROUP", t, gw_num_what ? "*: as heard   #: delete" : "#: delete",
			gw_num_what ? "OK: save" : "OK: link to it");
		return;
	}
	gw_build();
	if (!gw_nrows) {
		app_title("Reflectors");
		empty_card_at(LIST_Y, IC_REPEAT, C_BLUE, "Pick a digital channel", "D-STAR, M17, YSF, P25,", "NXDN or DMR");
		return;
	}
	if (lst_n != gw_nrows || lst_row != gw_row) list_set(gw_nrows, lst_i, gw_row);
	const char *hint = "OK: choose   PTT: talk";
	if (gw_mode == 8 && dstar.text[0]) hint = dstar.text;		// the gateway's reply ("LINKED TO REF030 C")
	if (gw_mode == 7 && m17.dst[0]) { p = put_s(t, m17.src); p = put_s(p, " > "); put_s(p, m17.dst); hint = t; }
	static const char *const name[9] = { "Reflectors", "DMR gateway", "NXDN gateway", "P25 gateway", "NXDN gateway", "", "YSF gateway", "M17 gateway", "D-STAR gateway" };
	list_draw(name[gw_mode], hint);
}
static void gw_send(const char *s, uint32_t n, const char *what)
{
	if (!radio_gw_send(s, n)) { toast(radio_tx_why()); return; }
	gw_burst_ms = 1;
	toast(what);
}
static void gw_tick(uint32_t ms)
{
	if (!gw_burst_ms) return;
	gw_burst_ms += ms;
	if (gw_burst_ms > 1200) { gw_burst_ms = 0; ui_ptt(0); if (screen == S_APP && app_id == A_GW) gw_draw(1); }
}
static void gw_open(void) { gw_v = 0; gw_jump = 0; list_set(0, 0, gw_row); lst_n = -1; gw_draw(1); }
static void gw_leave(void) { if (gw_parrot) { gw_parrot = 0; radio_call_target(0); } gw_v = 0; }
static void gw_choose(void)
{
	char r1[9], r2[9];
	switch (gw_rows[lst_i]) {
	case GR_ROUTE: saved.x[28] = !saved.x[28]; settings_dirty(); gw_build(); list_set(gw_nrows, 0, gw_row); break;
	case GR_GWCALL: gw_txt_what = 0; gw_txt[0] = 0; if (saved.x[30]) { for (int i = 0; i < 8 && saved.x[30 + i]; i++) { gw_txt[i] = (char)saved.x[30 + i]; gw_txt[i + 1] = 0; } }
		mt_tap = -1; gw_v = 3; break;
	case GR_MODULE: { int m = saved.x[29] >= 'A' && saved.x[29] <= 'Z' ? saved.x[29] : 'B'; saved.x[29] = (uint8_t)(m >= 'E' ? 'A' : m + 1); settings_dirty(); break; }
	case GR_TALK: saved.x[38] = saved.x[38] == 1 ? 0 : 1; settings_dirty(); break;
	case GR_LINK: if (gw_list != 0) gw_pick = 0; refl_open(0); break;
	case GR_UNLINK: if (!radio_dstar_via(r1, r2)) { toast("Route: Gateway first"); return; } gw_send("       U", 0, "Unlinking..."); return;
	case GR_INFO: if (!radio_dstar_via(r1, r2)) { toast("Route: Gateway first"); return; } gw_send("       I", 0, "Asking the gateway..."); return;
	case GR_M17TALK: saved.x[39] ^= 1; settings_dirty(); break;	// (bit 0; bits 4-7: the DMR+ gateway prefix)
	case GR_M17LINK: if (gw_list != 1) gw_pick = 0; gw_typed = 0; refl_open(1); break;
	case GR_M17UNLINK: gw_send("UNLINK", 0, "Unlinking..."); return;
	case GR_M17INFO: gw_send("INFO", 0, "Asking the gateway..."); return;
	case GR_TG: gw_num_what = 0; gw_num = 0; gw_num_n = 0; gw_v = 4; break;
	case GR_TGUNLINK: gw_send(0, 9999, "Unlinking..."); return;
	case GR_PARROT:
		if (gw_mode == 3) radio_set_p25(radio_p25_nac(), 10); else saved.nxdn_tg = 10;
		settings_dirty(); toast("PTT: talk to the parrot"); break;
	case GR_DGID: gw_num_what = 1; gw_num = 0; gw_num_n = 0; gw_v = 4; break;
	case GR_WIRESX: open_app(A_WIRESX); return;
	case GR_DMRUNLINK: gw_send(0, dmrp_id(4000), "Unlinking..."); gw_dmrp_last = 0; return;	// (EA7JRS: with the gateway prefix)
	case GR_DMRSTATUS: gw_send(0, dmrp_id(5000), "Asking the network..."); return;
	case GR_DMRPLINK: gw_num_what = 2; gw_num = 0; gw_num_n = 0; gw_v = 4; break;	// (EA7JRS)
	case GR_DMRPREFIX: saved.x[39] = (uint8_t)((saved.x[39] & 0x0F) | (DMRP_PFX >= 9 ? 0 : DMRP_PFX + 1) << 4); settings_dirty(); break;
	case GR_XLXLINK: gw_num_what = 3; gw_num = 0; gw_num_n = 0; gw_v = 4; break;
	case GR_XLXMOD: gw_list = 2; gw_mod = gw_xlx_mod ? gw_xlx_mod : 'A'; gw_v = 2; mt_tap = -1; break;
	case GR_XLXSTATUS: gw_send(0, XLX_BASE + 1000u, "Asking the gateway..."); return;
	case GR_XLXUNLINK: gw_send(0, XLX_BASE, "Unlinking XLX..."); gw_xlx_mod = 0; return;
	case GR_DMRPARROT: gw_parrot = !gw_parrot; radio_call_target(gw_parrot ? 9990 : 0); toast(gw_parrot ? "PTT: talk to the parrot" : "Parrot off"); break;
	}
	gw_draw(1);
}
static void gw_letter(int k)		// the module letter: 2-9 as on a phone (the same key again within a second: next)
{
	static const char *const nt[10] = { "", "", "ABC", "DEF", "GHI", "JKL", "MNO", "PQRS", "TUV", "WXYZ" };
	int d = k - K_0;
	if (d < 2) return;
	int m = (int)strlen(nt[d]);
	if (d == mt_tap && mt_ms < 1000) mt_i = (mt_i + 1) % m; else mt_i = 0;
	gw_mod = nt[d][mt_i]; mt_tap = d; mt_ms = 0;
}
static void gw_key(int k)
{
	if (gw_v == 1) {
		int n = refl_count();
		if (k == K_HASH && gw_list) { gw_txt_what = 1; gw_txt[0] = 0; mt_tap = -1; gw_v = 3; gw_draw(1); return; }
		if ((k == K_P1 || k == K_P2) && gw_list) {	// M17: to the next / previous group (M17-, URF, VEX)
			int g = m17_group(lst_i), want = (g + (k == K_P2 ? 1 : 2)) % 3, at = 0;
			for (int t = 0; t < 3; t++, want = (want + (k == K_P2 ? 1 : 2)) % 3) { int i = 0; while (i < n && m17_group(i) != want) i++; if (i < n) { at = i; break; } }
			gw_jump = 0; list_set(n, at, dref_row); gw_draw(1); return;
		}
		if ((k == K_P1 || k == K_P2) && !gw_list) { gw_kind = (gw_kind + (k == K_P2 ? 1 : 2)) % 3; gw_jump = 0; list_set(dref_count(gw_kind), 0, dref_row); gw_draw(1); return; }
		if (k >= K_0 && k <= K_9) {		// digits: the first reflector starting with them ("03" REF030)
			static char j[4];
			if (gw_jump >= 3 || !gw_jump) { gw_jump = 0; j[0] = j[1] = j[2] = 0; }
			j[gw_jump++] = (char)('0' + k - K_0);
			for (int i = 0; i < n; i++) { if (gw_list && m17_group(i) != m17_group(lst_i)) continue; const char *x = refl_desig(i); int m = 0; while (m < gw_jump && x[m] == j[m]) m++; if (m == gw_jump) { list_set(n, i, dref_row); break; } }
			gw_draw(1); return;
		}
		if (k == K_OK) { gw_pick = lst_i; gw_typed = 0; gw_v = 2; mt_tap = -1; gw_draw(1); return; }
		list_key(k);
		return;
	}
	if (gw_v == 2) {
		if (k == K_UP) gw_mod = (char)(gw_mod <= 'A' ? 'Z' : gw_mod - 1);
		else if (k == K_DOWN) gw_mod = (char)(gw_mod >= 'Z' ? 'A' : gw_mod + 1);
		else if (k >= K_0 && k <= K_9) gw_letter(k);
		else if (k == K_OK) {
			char t[12], c[10];
			gw_v = 0;
			if (gw_list == 2) {		// XLX module: a private call to Base + 1..26
				gw_xlx_mod = gw_mod; gw_list = 0; gw_build(); list_set(gw_nrows, 0, gw_row); gw_draw(1);
				gw_send(0, XLX_BASE + (uint32_t)(gw_mod - 'A' + 1), "Linking: talk on TG 6"); return;
			}
			gw_target(t);
			if (gw_list) {			// M17: "M17-USA C", "URF097  B": the reflector padded to 8, the module 9th
				char n[8]; if (gw_typed) { put_s(n, "M17-"); for (int i = 0; i < 3; i++) n[4 + i] = gw_txt[i]; n[7] = 0; } else refl_name(gw_pick, n);
				memset(c, ' ', 8); for (int i = 0; i < 8 && n[i]; i++) c[i] = n[i];
				c[8] = gw_mod; c[9] = 0;
				gw_send(c, 0, "Linking...");
			} else {			// D-STAR: "REF030CL"
				char r1[9], r2[9];
				if (!radio_dstar_via(r1, r2)) { toast("Route: Gateway first"); gw_draw(1); return; }
				dref_name(gw_kind, gw_pick, c); c[6] = gw_mod; c[7] = 'L'; c[8] = 0;
				gw_send(c, 0, "Linking...");
			}
			gw_build(); list_set(gw_nrows, 0, gw_row);
			gw_draw(1);
			return;
		} else return;
		gw_draw(1); return;
	}
	if (gw_v == 3) {
		int n = (int)strlen(gw_txt), max = gw_txt_what ? 3 : 8;
		if (k >= K_0 && k <= K_9) { multitap(gw_txt, max, k); gw_draw(1); return; }
		if (k == K_HASH) { if (n) gw_txt[n - 1] = 0; mt_tap = -1; gw_draw(1); return; }
		if (k != K_OK) return;
		if (gw_txt_what) { if (!n) { toast("Type the reflector"); return; } gw_typed = 1; gw_v = 2; mt_tap = -1; gw_draw(1); return; }
		memset(&saved.x[30], 0, 8); for (int i = 0; i < 8 && gw_txt[i]; i++) saved.x[30 + i] = (uint8_t)gw_txt[i];
		settings_dirty(); gw_v = 0; gw_draw(1); return;
	}
	if (gw_v == 4) {
		if (k >= K_0 && k <= K_9) { if (gw_num_n < (gw_num_what == 3 ? 3 : gw_num_what == 2 ? 4 : gw_num_what ? 2 : 5)) { gw_num = gw_num * 10 + (uint32_t)(k - K_0); gw_num_n++; } gw_draw(1); return; }
		if (k == K_HASH) { gw_num /= 10; if (gw_num_n) gw_num_n--; gw_draw(1); return; }
		if (k == K_STAR && gw_num_what == 1) { saved.x[40] = 0; radio_dgid_typed(-1); settings_dirty(); gw_v = 0; gw_draw(1); return; }
		if (k != K_OK || !gw_num_n) return;
		gw_v = 0;
		if (gw_num_what == 2) {		// EA7JRS: DMR+ reflector: a short private call to it
			if (gw_num < 4001 || gw_num > 4999) { toast("Reflector 4001-4999"); gw_v = 4; gw_draw(1); return; }
			gw_dmrp_last = (uint16_t)gw_num; gw_build(); list_set(gw_nrows, 0, gw_row); gw_draw(1);
			gw_send(0, dmrp_id(gw_num), "Linking: then TG 9 TS2");
			return;
		}
		if (gw_num_what == 3) {		// XLX reflector: a private call to Base + 4000 + nnn
			gw_xlx_last = (uint16_t)gw_num; gw_xlx_mod = 0; gw_build(); list_set(gw_nrows, 0, gw_row); gw_draw(1);
			gw_send(0, XLX_BASE + 4000u + gw_num, "Linking: then the module");
			return;
		}
		if (gw_num_what) { saved.x[40] = (uint8_t)((gw_num > 99 ? 99 : gw_num) + 1); radio_dgid_typed(gw_num > 99 ? 99 : (int)gw_num); settings_dirty(); gw_draw(1); return; }
		if (!gw_num || gw_num > 65535) { toast("Talk group 1-65535"); gw_draw(1); return; }
		if (gw_mode == 3) radio_set_p25(radio_p25_nac(), (uint16_t)gw_num); else saved.nxdn_tg = (uint16_t)gw_num;
		settings_dirty();
		gw_draw(1);
		gw_send(0, gw_num, "Linking...");
		return;
	}
	if (!gw_nrows) return;
	if (k == K_OK) { gw_choose(); return; }
	list_key(k);
}
static int gw_back(void)		// 1 when Back stayed in the app
{
	if (gw_v == 2 && gw_list == 2) { gw_list = 0; gw_v = 0; gw_build(); list_set(gw_nrows, 0, gw_row); gw_draw(1); return 1; }	// (XLX module)
	if (gw_v == 2) { if (gw_typed) gw_v = 3; else refl_open(gw_list); gw_draw(1); return 1; }
	if (gw_v == 3 && gw_txt_what) { refl_open(1); gw_draw(1); return 1; }
	if (gw_v) { gw_v = 0; gw_build(); list_set(gw_nrows, 0, gw_row); gw_draw(1); return 1; }
	gw_leave();
	return 0;
}
