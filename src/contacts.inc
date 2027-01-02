// SPDX-License-Identifier: GPL-3.0-or-later
// ---- Contacts (1.7): a page for each mode, P1 / P2 to the next. Each page: that mode's settings (your IDs and the
// radio's own values, on a page of their own), "+ New", then what you keep for the mode. OK on one uses it: on a
// channel of that mode until you change channel, else on the VFO in that mode. # edits, * twice deletes.
//   DMR: your contacts made on the radio (contacts.h): a name, a DMR ID or talk group, group or private call, in name
//   order; "Last heard" (the last DMR caller: # keeps it as a contact) and, while one is in use on the channel,
//   "Channel's TG" (OK goes back to the channel's own). The built-in talk groups are put in once.
//   "PC talk groups": the DMR talk group names the PC wrote (the names table), to use, keep as a contact or delete.
//   P25, NXDN, dPMR: the talk groups (or IDs) you keep names for (chans.h, the names table the PC writes too).
//   YSF: WIRES-X rooms (OK connects on a YSF channel). FM: your MDC ID. The last page: the 16 receive lists.
// Galena drops WaveX's DMR privacy/encryption rows (there is no encryption here) and the chat row (chats come later).
// Included by ui.c after wx11.inc and gw.inc.
enum { CT_DMR, CT_P25, CT_NXDN, CT_DPMR, CT_YSF, CT_FM, CT_RXL, CT_N };
static const char *const ct_title[CT_N] = { "DMR contacts", "P25 talk groups", "NXDN talk groups", "dPMR contacts", "YSF rooms", "FM IDs", "RX lists" };
static const char *const ct_newrow[CT_N] = { "+ New contact", "+ New talk group", "+ New talk group", "+ New contact", "+ New room", "", "" };
static const char *const ct_setrow[CT_N] = { "DMR settings", "P25 settings", "NXDN settings", "dPMR settings", "YSF settings", "", "" };
static const uint8_t ct_kind[CT_N] = { 0, TGN_P25, TGN_NXDN, TGN_DPMR, TGN_YSF, 0, 0 };	// the names table's kind (DMR: contacts.h)
static const uint32_t ct_max[CT_N] = { CT_ID_MAX, 65535u, 65535u, 9999999u, 99999u, 0, 16777215u };	// a number of each kind (1.7: dPMR's 7 digits)
// the radio's own settings of each mode (the page's settings), each typed or stepped in place
enum { CR_DMRID, CR_EMERG, CR_P25ID, CR_P25NAC, CR_P25TG, CR_NXID, CR_NXTG, CR_NXRAN, CR_DPMRID, CR_DGID, CR_YSFVW, CR_MDC, CR_N };
static const char *const cr_title[CR_N] = { "My DMR ID", "Emergency calls", "My P25 ID", "NAC", "Talk group",
	"My NXDN ID", "Talk group", "RAN", "My dPMR ID", "DG-ID sent", "Voice sent", "My MDC ID" };
static const char *const cr_card[CR_N] = { "My DMR ID", "", "My P25 ID", "P25 NAC", "P25 talk group", "My NXDN ID",
	"NXDN talk group", "NXDN RAN", "My dPMR ID", "DG-ID sent", "", "My MDC ID" };	// the typing card's title
static const char *const cr_help[CR_N] = { "Your radioid.net ID", "", "The same as your DMR ID",
	"Press 2 or 3 again for A-F", "1 to 65535", "1 to 65519", "1 to 65519", "0 to 63", "The same as your DMR ID", "0 to 99   *: as heard", "", "1 to 65535 (sent as 4 hex digits)" };
static const uint32_t cr_max[CR_N] = { 16777215u, 1u, 16777215u, 0xFFFu, 65535u, 65519u, 65519u, 63u, 9999999u, 99u, 1u, 65535u };
static const uint8_t ct_fix_dmr[] = { CR_DMRID, CR_EMERG }, ct_fix_p25[] = { CR_P25ID, CR_P25NAC, CR_P25TG },
	ct_fix_nxdn[] = { CR_NXID, CR_NXTG, CR_NXRAN }, ct_fix_dpmr[] = { CR_DPMRID }, ct_fix_ysf[] = { CR_DGID, CR_YSFVW }, ct_fix_fm[] = { CR_MDC };
static const uint8_t *const ct_fix[CT_N] = { ct_fix_dmr, ct_fix_p25, ct_fix_nxdn, ct_fix_dpmr, ct_fix_ysf, ct_fix_fm, 0 };
static const uint8_t ct_nfix[CT_N] = { sizeof ct_fix_dmr, sizeof ct_fix_p25, sizeof ct_fix_nxdn, sizeof ct_fix_dpmr, sizeof ct_fix_ysf, sizeof ct_fix_fm, 0 };

enum { CK_SET, CK_NEW, CK_PCTG, CK_BACK, CK_LAST, CK_ONE, CK_FIX, CK_LIST };	// what a row of a page is
enum { CV_PAGE, CV_VALUE, CV_NUM, CV_NAME, CV_LIST, CV_LNUM, CV_LNAME, CV_SET, CV_EDIT, CV_PCTG };	// what is on the screen
static int ct_tab, ct_v, ct_what, ct_n;	// the page, the screen, what is typed, how many on the page (the names or contacts)
static int ct_dback, ct_dpc; static uint32_t ct_dlast;	// DMR: "Channel's TG" shown, the PC's talk groups (how many), the last caller
static uint32_t ct_val; static int ct_digits;
static uint32_t ct_num;			// the number being named
static char ct_name[13];
static uint32_t ct_rx[CH_RXG_N]; static int ct_rxn; static char ct_rxname[9];	// the receive list open
static int ct_del_row = -1; static uint32_t ct_del_ms;	// * pressed once on this row (a second * within 3 s deletes)
// the DMR contact editor: Name, DMR ID / TG, Call
enum { CF_NAME, CF_ID, CF_TYPE, CF_N };
static int ct_ed_i, ct_typing; static contact_t ct_c; static char ct_buf[16];

static uint32_t ct_last_caller(void) { for (int i = 0; i < recent_n; i++) if (recent[i].src) return recent[i].src; return 0; }
static char *put_who(char *p, uint32_t id)	// a contact's name, else the callsign from the ID database, else the ID
{
	contact_t c; char call[8], name[16];
	if (contacts_find(id, &c) >= 0 && c.name[0]) return put_s(p, c.name);
	if (iddb_count() && iddb_find(id, call, name)) return put_s(p, call);
	return put_u(p, id, 1, ' ');
}
static int ct_rows(void)		// the page's length (and which of DMR's extra rows it has)
{
	if (ct_tab == CT_RXL) return CH_RXG;
	if (ct_tab == CT_FM) return ct_nfix[CT_FM];
	if (ct_tab == CT_DMR) { ct_dpc = chans_tg_count(TGN_DMR); ct_dback = radio_dst_active(); ct_dlast = ct_last_caller(); ct_n = contacts_count(); return 2 + (ct_dpc > 0) + ct_dback + (ct_dlast ? 1 : 0) + ct_n; }
	ct_n = chans_tg_count(ct_kind[ct_tab]);
	return 2 + ct_n;
}
static int ct_first(void) { return ct_tab == CT_DMR ? 2 + (ct_dpc > 0) + ct_dback + (ct_dlast ? 1 : 0) : 2; }	// the row of the first one kept
static int ct_kind_of(int i, int *k)	// what row i is (k: which one)
{
	*k = i;
	if (ct_tab == CT_RXL) return CK_LIST;
	if (ct_tab == CT_FM) return CK_FIX;
	if (i == 0) return CK_SET;
	if (i == 1) return CK_NEW;
	i -= 2;
	if (ct_tab == CT_DMR) {
		if (ct_dpc > 0) { if (!i) return CK_PCTG; i--; }
		if (ct_dback) { if (!i) return CK_BACK; i--; }
		if (ct_dlast) { if (!i) return CK_LAST; i--; }
	}
	*k = i; return CK_ONE;
}
static uint32_t cr_get(int r)
{
	switch (r) {
	case CR_DMRID: case CR_P25ID: return radio_dmr_id();
	case CR_DPMRID: return radio_dmr_id() % 10000000u;	// 1.7: the 7-digit ID dPMR sends (radio.c dpmr_me)
	case CR_P25NAC: return radio_p25_nac();
	case CR_P25TG: return radio_p25_tg();
	case CR_NXID: return saved.nxdn_id ? saved.nxdn_id : 1;
	case CR_NXTG: return saved.nxdn_tg ? saved.nxdn_tg : 1;
	case CR_NXRAN: return saved.nxdn_ran ? saved.nxdn_ran : 1;	// (what NXDN sends with: radio.c nxdn_cfg)
	case CR_MDC: { uint32_t m = (uint32_t)(saved.x[0] << 8 | saved.x[1]); return m ? m : 1; }
	}
	return 0;
}
static void cr_row(int r, char *a, char *b)	// one of the radio's own settings
{
	put_s(a, cr_title[r]);
	switch (r) {
	case CR_EMERG: put_s(b, dmr_emergency ? "On" : "Off"); return;
	case CR_P25NAC: put_hex3(b, (int)radio_p25_nac()); return;
	case CR_DGID: if (!saved.x[40]) put_s(b, "As heard"); else put_u(b, (uint32_t)(saved.x[40] - 1), 2, '0'); return;
	case CR_YSFVW: put_s(b, radio_ysf_vw_default() ? "VW" : "DN"); return;	// 1.7: a channel may set its own
	case CR_DMRID: case CR_P25ID: if (!radio_dmr_id()) { put_s(b, "Not set"); return; } break;
	case CR_DPMRID: if (!cr_get(r)) put_s(b, "Not set"); else dpmr_id_put(b, cr_get(r)); return;	// 1.7: as a dPMR radio shows it (0000042)
	}
	put_u(b, cr_get(r), 1, ' ');
}
static const char *ct_name_of(uint32_t n)	// a name for a number in a receive list: this mode's first, then the others
{
	static const uint8_t kinds[3] = { TGN_P25, TGN_NXDN, TGN_DPMR };
	int d = radio_digital(), mine = d == 3 ? TGN_P25 : d == 2 || d == 4 ? TGN_NXDN : d == 5 ? TGN_DPMR : TGN_DMR;
	const char *nm = mine == TGN_DMR ? tg_name(n) : chans_tg_name(mine, n);
	if (!nm) nm = tg_name(n);
	for (int k = 0; !nm && k < 3; k++) nm = chans_tg_name(kinds[k], n);
	return nm;
}
static void ct_row(int i, char *a, char *b)
{
	char *p; int k;
	if (ct_v == CV_SET) { cr_row(ct_fix[ct_tab][i], a, b); return; }
	if (ct_v == CV_LIST || ct_v == CV_LNUM || ct_v == CV_LNAME) {	// a receive list's talk groups
		const char *nm = ct_name_of(ct_rx[i]);
		put_u(a, ct_rx[i], 1, ' ');
		if (nm) put_s(b, nm);
		return;
	}
	if (ct_v == CV_PCTG) {			// the PC's DMR talk groups (the names table), in number order
		uint32_t n = chans_tg_at(TGN_DMR, i);
		const char *nm = chans_tg_name(TGN_DMR, n);
		put_u(a, n, 1, ' ');
		if (nm) put_s(b, nm);
		return;
	}
	if (ct_v == CV_EDIT) {			// the DMR contact editor
		static const char *const lab[CF_N] = { "Name", "DMR ID / TG", "Call" };
		put_s(a, lab[i]);
		if (ct_typing && i == lst_i) { put_s(put_s(b, ct_buf), "_"); return; }
		if (i == CF_NAME) put_s(b, ct_c.name[0] ? ct_c.name : "-");
		else if (i == CF_ID) { if (ct_c.id) put_u(b, ct_c.id, 1, ' '); else put_s(b, "-"); }
		else put_s(b, ct_c.priv ? "Private (a person)" : "Group (a TG)");
		return;
	}
	switch (ct_kind_of(i, &k)) {
	case CK_LIST: {
		char nm[9]; int n = chans_rxg(i + 1, nm, 0);
		p = put_u(a, (uint32_t)(i + 1), 1, ' ');
		if (nm[0]) { *p++ = ' '; *p++ = ' '; put_s(p, nm); }
		if (!n) put_s(b, "Empty"); else { p = put_u(b, (uint32_t)n, 1, ' '); put_s(p, n == 1 ? " group" : " groups"); }
		return; }
	case CK_FIX: cr_row(ct_fix[ct_tab][i], a, b); return;
	case CK_SET: put_s(a, ct_setrow[ct_tab]); put_s(b, ">"); return;
	case CK_NEW: put_s(a, ct_newrow[ct_tab]); p = put_u(b, (uint32_t)ct_n, 1, ' '); if (ct_tab == CT_DMR) { *p++ = '/'; put_u(p, CT_MAX, 1, ' '); } return;
	case CK_PCTG: put_s(a, "PC talk groups"); put_u(b, (uint32_t)ct_dpc, 1, ' '); return;
	case CK_BACK: put_s(a, "Channel's TG"); put_u(b, radio_chan_own_tg(), 1, ' '); return;
	case CK_LAST: put_s(a, "Last heard"); put_who(b, ct_dlast); return;
	}
	if (ct_tab == CT_DMR) {
		contact_t c;
		if (!contacts_get(k, &c)) return;
		if (c.name[0]) put_s(a, c.name); else put_u(a, c.id, 1, ' ');
		put_u(put_s(b, c.priv ? "ID " : "TG "), c.id, 1, ' ');
		return;
	}
	uint32_t n = chans_tg_at(ct_kind[ct_tab], k);
	if (ct_tab == CT_DPMR) dpmr_id_put(a, n); else put_u(a, n, ct_tab == CT_YSF ? 5 : 1, '0');	// 1.7: dPMR's 7 digits (0000042, 123456*)
	const char *nm = chans_tg_name(ct_kind[ct_tab], n);
	if (nm) put_s(b, nm);
}
static uint32_t ct_num_at(int i)	// the number on row i of a names page (0: not one)
{
	int k;
	if (ct_tab == CT_DMR || ct_kind_of(i, &k) != CK_ONE) return 0;
	return chans_tg_at(ct_kind[ct_tab], k);
}
static void ct_set(int sel)		// the screen's rows (sel: the row to be on)
{
	int n;
	switch (ct_v) {
	case CV_SET: n = ct_nfix[ct_tab]; break;
	case CV_LIST: n = ct_rxn; break;
	case CV_EDIT: n = CF_N; break;
	case CV_PCTG: n = chans_tg_count(TGN_DMR); break;
	default: n = ct_rows(); break;
	}
	list_set(n, sel < n ? sel : n - 1, ct_row);
	if (lst_i < 0) lst_i = 0;
}
static void contacts_open(void)		// on the page of the mode in use
{
	int d = radio_digital();
	ct_tab = d == 3 ? CT_P25 : d == 2 || d == 4 ? CT_NXDN : d == 5 ? CT_DPMR : d == 6 ? CT_YSF : CT_DMR;
	ct_v = CV_PAGE; ct_del_row = -1;
	ct_set(1);				// on "+ New" (the settings above it)
}
static void ct_card(const char *title, const char *big, const char *help, const char *keys)
{
	app_title(title);
	gfx_round(CARD_X, 80, CARD_W, 60, 14, C_CARD, C_BG);
	gfx_text_c(gfx_text_w(&f_big, big) <= CARD_W - 16 ? &f_big : &f_med, SAFE_W / 2, 94, big, C_TEXT, C_CARD);
	if (help[0]) gfx_text_c(&f_small, SAFE_W / 2, 160, help, C_DIM, C_BG);
	gfx_text_c(&f_small, SAFE_W / 2, 184, keys, C_DIM, C_BG);
}
static const char *ct_edit_keys(void) { return ct_typing ? "OK: done   Back: delete" : "OK: change  Back: save  *: cancel"; }
// the keys under a page
static const char *ct_page_hint(void)
{
	if (ct_tab == CT_RXL) return "P1 P2: page   OK: open (an empty one starts a list)";
	if (ct_tab == CT_FM) return "P1 P2: page   OK: change";
	if (ct_tab == CT_DMR) {
		int kk, kind = ct_kind_of(lst_i, &kk);
		if (kind == CK_ONE) return "OK: use  #: edit  *: delete";
		if (kind == CK_LAST) return "OK: use  #: keep as a contact";
	}
	return "P1 P2: page  OK: use  #: edit  *: delete";
}
static void contacts_draw(void)
{
	char t[40], *p;
	switch (ct_v) {
	case CV_VALUE:
		if (!ct_digits) put_s(t, "-");
		else if (ct_what == CR_P25NAC) put_hex3(t, (int)ct_val);
		else put_u(t, ct_val, ct_what == CR_DPMRID ? ct_digits : 1, '0');	// (1.7: dPMR's zeros in front count)
		ct_card(cr_card[ct_what], t, cr_help[ct_what], "Back: delete    OK: save");
		return;
	case CV_NUM: case CV_LNUM:
		if (!ct_digits) put_s(t, "-"); else put_u(t, ct_val, ct_tab == CT_DPMR ? ct_digits : 1, '0');	// (1.7: dPMR's zeros in front count)
		ct_card(ct_v == CV_LNUM ? "Add a talk group" : ct_newrow[ct_tab] + 2, t, ct_tab == CT_YSF && ct_v == CV_NUM ? "The room's 5 digits" : "Its number", "Back: delete    OK: next");
		return;
	case CV_NAME: case CV_LNAME:
		p = put_s(t, ct_v == CV_LNAME ? ct_rxname : ct_name); put_s(p, "_");
		ct_card(ct_v == CV_LNAME ? "List name" : "Name", t, ct_v == CV_LNAME ? "0-9: letters (8 at most)" : "0-9: letters (12 at most)", "Back: delete    OK: save");
		return;
	case CV_LIST:
		p = put_s(t, "List "); p = put_u(p, (uint32_t)ct_what, 1, ' ');
		if (ct_rxname[0]) { p = put_s(p, ": "); put_s(p, ct_rxname); }
		if (!ct_rxn) { app_title(t); empty_card_at(LIST_Y, IC_CONTACTS, C_BLUE, "No talk groups yet", "#: add one", "0: name the list"); return; }
		list_draw(t, "#: add   *: delete   0: list name");
		return;
	case CV_SET: list_draw(ct_setrow[ct_tab], "OK: change   Back: contacts"); return;
	case CV_EDIT: list_draw(ct_ed_i < 0 ? "New contact" : "Edit contact", ct_edit_keys()); return;
	case CV_PCTG:
		if (!lst_n) { app_title("PC talk groups"); empty_card_at(LIST_Y, IC_CONTACTS, C_BLUE, "None left", "", ""); return; }
		list_draw("PC talk groups", "OK: use   #: keep as contact   *: delete");
		return;
	}
	list_draw(ct_title[ct_tab], ct_page_hint());
}
static void ct_back_to(int v, int sel) { ct_v = v; ct_set(sel); contacts_draw(); }
static void ct_edit_key(int k);
static int contacts_back(void)		// 1 when Back stayed in the app
{
	switch (ct_v) {
	case CV_VALUE: case CV_NUM: case CV_LNUM:
		if (ct_digits) { ct_val = ct_what == CR_P25NAC && ct_v == CV_VALUE ? ct_val >> 4 : ct_val / 10; ct_digits--; contacts_draw(); return 1; }
		if (ct_v == CV_VALUE) ct_back_to(ct_tab == CT_FM ? CV_PAGE : CV_SET, 0); else if (ct_v == CV_LNUM) ct_back_to(CV_LIST, 0); else ct_back_to(CV_PAGE, 1);
		return 1;
	case CV_NAME: case CV_LNAME: {
		char *s = ct_v == CV_LNAME ? ct_rxname : ct_name; int n = (int)strlen(s);
		if (n) { s[n - 1] = 0; mt_tap = -1; contacts_draw(); return 1; }
		if (ct_v == CV_LNAME) ct_back_to(CV_LIST, 0); else ct_back_to(CV_PAGE, 1);
		return 1; }
	case CV_LIST: ct_back_to(CV_PAGE, ct_what - 1); return 1;
	case CV_SET: ct_back_to(CV_PAGE, 0); return 1;
	case CV_PCTG: ct_back_to(CV_PAGE, 2); return 1;
	case CV_EDIT: ct_edit_key(K_BACK); return 1;
	}
	return 0;
}
static void ct_go_vfo(int mode)		// the VFO in a mode (from a channel: the VFO, without an offset or tones)
{
	int was = 0;
	settings[SET_MODE].v = (uint8_t)mode; saved.v[SET_MODE] = (uint8_t)mode; settings_dirty();
	if (!radio_is_vfo()) { was = vfo_clean(); radio_toggle_vfo(); }
	settings_apply(SET_MODE);
	screen = S_HOME; home_draw(); vfo_clean_note(was);
}
static void ct_use_dmr(uint32_t id, int group, const char *name)	// on a DMR channel or the DMR VFO the radio stays; else the DMR VFO
{
	char t[80], *p;
	if (radio_dmr_in_use()) radio_dst_set(id, group);	// only where PTT goes changes, until another channel (1.6 radio_chan_call)
	else {
		settings[SET_TG].v = TG_CUSTOM; memcpy(&saved.x[130], &id, 4);	// a talk group not in the short list: kept as Custom
		for (int t2 = 0; t2 < 12; t2++) if (group && tg_ids[t2] == id) settings[SET_TG].v = (uint8_t)t2;
		settings[SET_MODE].v = 1;
		saved.v[SET_TG] = settings[SET_TG].v; saved.v[SET_MODE] = 1; settings_dirty();
		int was = 0;
		if (!radio_is_vfo()) { was = vfo_clean(); radio_toggle_vfo(); }
		radio_set_dmr(1, settings[SET_CC].v, settings[SET_TS].v + 1, group ? id : 9);
		if (!group) radio_dst_set(id, 0);
		screen = S_HOME; home_draw(); vfo_clean_note(was);
		return;
	}
	p = put_s(t, group ? "Talk group " : "Private call to ");
	if (name && name[0]) put_s(p, name); else put_u(p, id, 1, ' ');
	screen = S_HOME; home_draw(); toast(t);
}
static void ct_use(uint32_t n)		// OK on a talk group / ID / room of the other modes
{
	int d = radio_digital();
	if (ct_tab == CT_YSF) {
		if (d != 6) { toast("Pick a YSF channel first"); return; }
		if (!radio_ysf_wx(2, n, 0)) { toast(radio_tx_why()); return; }
		toast("Connecting to the room..."); return;
	}
	int same = ct_tab == CT_P25 ? d == 3 : ct_tab == CT_NXDN ? d == 2 || d == 4 : d == 5;
	if (same && !radio_is_vfo()) {	// a channel of this mode: until you change channel (bug 29: the channel stays)
		radio_chan_tg(n); screen = S_HOME; home_draw(); toast("Talk group on this channel\n(until you change channel)"); return;
	}
	if (ct_tab == CT_P25) { radio_set_p25(radio_p25_nac(), (uint16_t)n); p25_save_tx(); if (!same) ct_go_vfo(3); else { screen = S_HOME; home_draw(); } return; }
	if (ct_tab == CT_NXDN) { saved.nxdn_tg = (uint16_t)n; settings_dirty(); if (!same) ct_go_vfo(2); else { screen = S_HOME; home_draw(); } return; }
	if (!same) { toast("Pick a dPMR channel first"); return; }	// dPMR: the ID called on the VFO
	radio_chan_call(n, 1); screen = S_HOME; home_draw();
}
// ---- the DMR contact editor: Up/Down field, digits type, OK changes, Back saves, * cancels ----
static void ct_edit_open(int i, const contact_t *from)
{
	ct_v = CV_EDIT; ct_ed_i = i; ct_typing = 0; ct_del_row = -1;
	ct_c = *from;
	ct_set(CF_NAME); contacts_draw();
}
static void ct_edit_commit(void)
{
	if (!ct_typing) return;
	ct_typing = 0;
	if (lst_i == CF_NAME) { memset(ct_c.name, 0, sizeof ct_c.name); strncpy(ct_c.name, ct_buf, CT_NAME); return; }
	if (lst_i == CF_ID && ct_buf[0]) {
		uint32_t v = 0; for (int i = 0; ct_buf[i]; i++) v = v * 10 + (uint32_t)(ct_buf[i] - '0');
		ct_c.id = v <= CT_ID_MAX ? v : 0;	// (typing stops at the limit)
		if (v >= 1000000) ct_c.priv = 1;	// a 7-digit number is a person's ID (talk groups are shorter)
	}
}
static void ct_edit_leave(int save)
{
	ct_edit_commit();
	int at = -1, noid = 0;
	if (save) {
		char call[8], name[16];
		if (!ct_c.id) { noid = 1; save = 0; }
		else {
			if (!ct_c.name[0] && iddb_count() && iddb_find(ct_c.id, call, name)) { strncpy(ct_c.name, name[0] ? name : call, CT_NAME); ct_c.name[CT_NAME] = 0; }	// no name: the database's
			at = contacts_put(ct_ed_i, &ct_c);
		}
	}
	ct_v = CV_PAGE; ct_rows();
	ct_set(at >= 0 ? ct_first() + at : 1);	// on it, or on "+ New contact"
	contacts_draw();
	if (save) toast(at >= 0 ? "Saved" : at == -2 ? "That ID is already in the list" :
		contacts_count() >= CT_MAX ? "Not saved: list full" : "Not saved: flash busy");
	else toast(noid ? "No DMR ID: not saved" : "Not changed");
}
static void ct_edit_key(int k)
{
	int f = lst_i, was = ct_typing;
	if (k == K_BACK) { if (ct_typing) { int n = (int)strlen(ct_buf); if (n) ct_buf[n - 1] = 0; else ct_typing = 0; list_row(f); } else { ct_edit_leave(1); return; } }
	else if (k == K_STAR && !ct_typing) { ct_edit_leave(0); return; }
	else if (k == K_UP || k == K_DOWN) { ct_edit_commit(); list_key(k); list_row(CF_TYPE); }	// (list_key redraws the two rows)
	else if (ct_typing && k == K_OK) { ct_edit_commit(); list_row(f); list_row(CF_TYPE); }	// (7 digits turn Call to Private)
	else if (k >= K_0 && k <= K_9 && (f == CF_NAME || f == CF_ID)) {
		if (!ct_typing) { ct_typing = 1; ct_buf[0] = 0; mt_tap = -1; }
		if (f == CF_NAME) multitap(ct_buf, CT_NAME, k);
		else {				// DMR carries 24-bit IDs: a digit that would go past 16777215 is refused
			uint32_t v = 0; for (int i = 0; ct_buf[i]; i++) v = v * 10 + (uint32_t)(ct_buf[i] - '0');
			if (v * 10 + (uint32_t)(k - K_0) > CT_ID_MAX) { toast("DMR IDs go up to 16777215"); return; }
			int n = (int)strlen(ct_buf); ct_buf[n] = (char)('0' + k - K_0); ct_buf[n + 1] = 0;
		}
		list_row(f);
	}
	else if (k == K_OK || k == K_P1 || k == K_P2) {
		if (f == CF_TYPE) { ct_c.priv = !ct_c.priv; list_row(f); }
		else if (k == K_OK) { ct_typing = 1; ct_buf[0] = 0; mt_tap = -1; list_row(f); }
	}
	if (ct_v == CV_EDIT && was != ct_typing) list_hint(ct_edit_keys());
}
static void ct_save_rx(void) { if (!chans_rxg_set(ct_what, ct_rxname, ct_rx, ct_rxn)) toast("Not saved: flash busy"); }
static void ct_value_open(int r)	// one of the radio's own settings: OK steps it, or opens its typing card
{
	if (r == CR_EMERG) { dmr_emergency = !dmr_emergency; ct_set(lst_i); contacts_draw(); toast(dmr_emergency ? "DMR calls go out as emergency" : "Emergency off"); return; }
	if (r == CR_YSFVW) {			// 1.7: VW (full-rate IMBE, as many Yaesu repeaters use) or DN
		radio_set_ysf_vw_default(!radio_ysf_vw_default()); ct_set(lst_i); contacts_draw();
		toast(radio_ysf_vw_default() ? "YSF goes out as VW (full rate)" : "YSF goes out as DN"); return;
	}
	ct_what = r; ct_v = CV_VALUE; ct_val = 0; ct_digits = 0; mt_tap = -1; contacts_draw();	// typed fresh
}
static void ct_value_key(int k)		// typing one of the radio's own settings
{
	int dig = k >= K_0 && k <= K_9 ? k - K_0 : -1;
	if (ct_what == CR_P25NAC) {		// hex: 2 again within a second A B C, 3 again D E F
		static const char *const hx[10] = { "0", "1", "2ABC", "3DEF", "4", "5", "6", "7", "8", "9" };
		if (dig >= 0) {
			if (dig == mt_tap && mt_ms < 1000 && ct_digits && hx[dig][1]) {
				int cur = (int)(ct_val & 15), j = 0, L = (int)strlen(hx[dig]);
				while (j < L && (hx[dig][j] >= 'A' ? hx[dig][j] - 'A' + 10 : hx[dig][j] - '0') != cur) j++;
				char c = hx[dig][(j + 1) % L]; ct_val = (ct_val & ~15u) | (uint32_t)(c >= 'A' ? c - 'A' + 10 : c - '0');
			} else if (ct_digits < 3) { ct_val = ct_val << 4 | (uint32_t)dig; ct_digits++; }
			mt_tap = dig; mt_ms = 0; contacts_draw(); return;
		}
	} else if (dig >= 0) {
		if (ct_val * 10 + (uint32_t)dig <= cr_max[ct_what] && ct_digits < 8) { ct_val = ct_val * 10 + (uint32_t)dig; ct_digits++; }
		contacts_draw(); return;
	}
	int back = ct_tab == CT_FM ? CV_PAGE : CV_SET, row = 0;
	for (int i = 0; i < ct_nfix[ct_tab]; i++) if (ct_fix[ct_tab][i] == ct_what) row = i;
	if (k == K_STAR && ct_what == CR_DGID) { saved.x[40] = 0; radio_dgid_typed(-1); settings_dirty(); ct_back_to(back, row); return; }
	if (k != K_OK) return;
	uint32_t v = ct_val; int r = ct_what;
	if (!ct_digits && r != CR_DMRID) { ct_back_to(back, row); return; }	// nothing typed: unchanged
	switch (r) {
	case CR_DMRID: case CR_P25ID: case CR_DPMRID: saved.dmr_id = v; break;
	case CR_P25NAC: radio_set_p25((uint16_t)v, radio_p25_tg()); p25_save_tx(); break;
	case CR_P25TG: if (v) { radio_set_p25(radio_p25_nac(), (uint16_t)v); p25_save_tx(); } break;
	case CR_NXID: if (v) saved.nxdn_id = (uint16_t)v; break;
	case CR_NXTG: if (v) saved.nxdn_tg = (uint16_t)v; break;
	case CR_NXRAN: saved.nxdn_ran = (uint8_t)v; break;
	case CR_DGID: saved.x[40] = (uint8_t)(v + 1); radio_dgid_typed((int)v); break;
	case CR_MDC: if (v) { saved.x[0] = (uint8_t)(v >> 8); saved.x[1] = (uint8_t)v; analog_apply(); } break;
	}
	settings_dirty(); ct_back_to(back, row);
}
static void ct_name_open(uint32_t n)	// a name for a number of a names page (the one it has, to change)
{
	ct_num = n; ct_name[0] = 0; mt_tap = -1;
	const char *nm = chans_tg_name(ct_kind[ct_tab], n);
	if (nm) { strncpy(ct_name, nm, 12); ct_name[12] = 0; }
	ct_v = CV_NAME; contacts_draw();
}
static int ct_del_twice(const char *what)	// 1 on the second * (within 3 s, on the same row)
{
	if (ct_del_row != lst_i || ct_del_ms > 3000) { ct_del_row = lst_i; ct_del_ms = 0; toast(what); return 0; }
	ct_del_row = -1; return 1;
}
static void contacts_key(int k)
{
	int dig = k >= K_0 && k <= K_9 ? k - K_0 : -1;
	switch (ct_v) {
	case CV_EDIT: ct_edit_key(k); return;
	case CV_VALUE: ct_value_key(k); return;
	case CV_SET:
		if (k == K_OK) { ct_value_open(ct_fix[ct_tab][lst_i]); return; }
		list_key(k); return;
	case CV_NUM: case CV_LNUM:		// a number typed
		if (dig >= 0) { if (ct_val * 10 + (uint32_t)dig <= ct_max[ct_tab] && ct_digits < 8) { ct_val = ct_val * 10 + (uint32_t)dig; ct_digits++; } contacts_draw(); return; }
		if (k != K_OK) return;
		if (!ct_digits || !ct_val) { toast("Type a number"); return; }
		if (ct_v == CV_LNUM) {			// into the receive list
			for (int i = 0; i < ct_rxn; i++) if (ct_rx[i] == ct_val) { toast("Already in the list"); return; }
			ct_rx[ct_rxn++] = ct_val; ct_save_rx(); ct_back_to(CV_LIST, ct_rxn - 1); return;
		}
		ct_name_open(ct_val); return;
	case CV_NAME: case CV_LNAME: {		// a name typed
		char *s = ct_v == CV_LNAME ? ct_rxname : ct_name;
		if (dig >= 0) { multitap(s, ct_v == CV_LNAME ? 8 : 12, k); contacts_draw(); return; }
		if (k != K_OK) return;
		int n = (int)strlen(s); while (n && s[n - 1] == ' ') s[--n] = 0;	// (spaces at the end)
		if (ct_v == CV_LNAME) { ct_save_rx(); ct_back_to(CV_LIST, 0); return; }
		if (!n) { toast("Type a name"); return; }
		if (!chans_tg_set(ct_kind[ct_tab], ct_num, ct_name)) { toast(chans_tg_names() >= CH_TGN_MAX ? "Full: 511 names at most" : "Not saved: flash busy"); return; }
		ct_v = CV_PAGE; ct_rows();
		int at = 1; for (int i = ct_first(); i < ct_first() + ct_n; i++) if (ct_num_at(i) == ct_num) { at = i; break; }
		ct_set(at); contacts_draw(); toast("Saved");
		return; }
	case CV_PCTG: {				// the PC's talk groups
		uint32_t n = chans_tg_at(TGN_DMR, lst_i);
		if (!n) { list_key(k); return; }
		if (k == K_OK) { const char *nm = chans_tg_name(TGN_DMR, n); ct_use_dmr(n, 1, nm); return; }
		if (k == K_HASH) {			// kept as a contact (its name with it)
			contact_t c; memset(&c, 0, sizeof c); c.id = n; c.priv = 0;
			const char *nm = chans_tg_name(TGN_DMR, n); if (nm) strncpy(c.name, nm, CT_NAME);
			ct_edit_open(-1, &c); return;
		}
		if (k == K_STAR) {
			if (!ct_del_twice("Press * again to delete it")) return;
			int ok = chans_tg_del(TGN_DMR, n);
			ct_set(lst_i); contacts_draw(); toast(ok ? "Deleted" : "Not deleted: flash busy");
			return;
		}
		if (list_key(k)) ct_del_row = -1;
		return; }
	case CV_LIST:				// a receive list
		if (k == K_HASH) { if (ct_rxn >= CH_RXG_N) { toast("12 talk groups at most"); return; } ct_v = CV_LNUM; ct_val = 0; ct_digits = 0; contacts_draw(); return; }
		if (k == K_0) { ct_v = CV_LNAME; mt_tap = -1; contacts_draw(); return; }
		if (k == K_STAR && ct_rxn) {
			if (!ct_del_twice("Press * again to take it out")) return;
			for (int i = lst_i; i + 1 < ct_rxn; i++) ct_rx[i] = ct_rx[i + 1];
			ct_rxn--; ct_save_rx(); ct_back_to(CV_LIST, lst_i < ct_rxn ? lst_i : ct_rxn - 1); return;
		}
		if (list_key(k)) ct_del_row = -1;
		return;
	}
	// a page
	if (k == K_P1 || k == K_P2) { ct_tab = (ct_tab + (k == K_P2 ? 1 : CT_N - 1)) % CT_N; ct_del_row = -1; ct_set(ct_tab == CT_RXL || ct_tab == CT_FM ? 0 : 1); contacts_draw(); return; }
	int kk, kind = ct_kind_of(lst_i, &kk);
	contact_t c; memset(&c, 0, sizeof c);
	if (k != K_STAR) ct_del_row = -1;
	if (kind == CK_LIST) {
		if (k == K_OK) { ct_what = lst_i + 1; ct_rxn = chans_rxg(ct_what, ct_rxname, ct_rx); ct_back_to(CV_LIST, 0); return; }
		list_key(k); return;
	}
	if (kind == CK_FIX) { if (k == K_OK) { ct_value_open(ct_fix[ct_tab][lst_i]); return; } list_key(k); return; }
	if (k == K_OK) {
		switch (kind) {
		case CK_SET: ct_back_to(CV_SET, 0); return;
		case CK_PCTG: ct_back_to(CV_PCTG, 0); return;
		case CK_NEW: if (ct_tab == CT_DMR) ct_edit_open(-1, &c); else { ct_v = CV_NUM; ct_val = 0; ct_digits = 0; contacts_draw(); } return;
		case CK_BACK: radio_dst_clear(); screen = S_HOME; home_draw(); toast("The channel's talk group again"); return;
		case CK_LAST: { char nm[24]; put_who(nm, ct_dlast); ct_use_dmr(ct_dlast, 0, nm); return; }
		}
		if (ct_tab == CT_DMR) { if (contacts_get(kk, &c)) ct_use_dmr(c.id, !c.priv, c.name); return; }
		ct_use(ct_num_at(lst_i)); return;
	}
	if (k == K_HASH) {			// edit (or keep the last caller / the talk group in use as a contact); elsewhere: a new one
		if (ct_tab == CT_DMR) {
			if (kind == CK_ONE && contacts_get(kk, &c)) { ct_edit_open(kk, &c); return; }
			if (kind == CK_LAST) { c.id = ct_dlast; c.priv = 1; ct_edit_open(-1, &c); return; }
			if (kind == CK_BACK && radio_dst_active()) { c.id = rv.tg; c.priv = !radio_dst_group(); ct_edit_open(-1, &c); return; }
			ct_edit_open(-1, &c); return;
		}
		if (kind == CK_ONE) { ct_name_open(ct_num_at(lst_i)); return; }
		ct_v = CV_NUM; ct_val = 0; ct_digits = 0; contacts_draw(); return;
	}
	if (k == K_0 && ct_tab == CT_DMR && (kind == CK_ONE || kind == CK_LAST)) {	// a text to them: their chat (chats.inc)
		if (kind == CK_LAST) { c.id = ct_dlast; c.priv = 1; } else if (!contacts_get(kk, &c)) return;
		chat_from_ct = 1; chats_with(c.id, !c.priv); return;
	}
	if (k == K_STAR && kind == CK_ONE) {
		if (!ct_del_twice("Press * again to delete it")) return;
		int ok = ct_tab == CT_DMR ? contacts_del(kk) : chans_tg_del(ct_kind[ct_tab], ct_num_at(lst_i));
		ct_set(lst_i); contacts_draw(); toast(ok ? "Deleted" : "Not deleted: flash busy");
		return;
	}
	if (list_key(k)) { ct_del_row = -1; if (ct_tab == CT_DMR) list_hint(ct_page_hint()); }
}
static void contacts_tick(uint32_t ms) { if (ct_del_ms < 100000) ct_del_ms += ms; }
int ui_ct_state(void) { return (ct_tab << 24) | (ct_v << 16) | (ct_typing << 12) | (lst_i & 0xFFF); }	// tests: the Contacts page's state
