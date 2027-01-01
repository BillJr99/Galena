// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32, APRS+: MESSAGES > Inbox: everything received as text, newest first (inbox.c). New ones bright, read
// ones dimmed. OK: the message whole; there Up / Down the next one, #: open it where it came from (APRS messages, the
// Pager, Text; D-STAR and M17 on the home screen), Back: the list. Included by ui.c after aprs_ui.inc.
// The MESSAGES tile first lists Inbox, APRS messages, Pager and Text; Back from them comes back to it.

static int inb_view = -1;		// the message shown whole, or -1 the list
static uint8_t msg_from;		// an app opened from MESSAGES: Back goes back there
#define NMSGAPPS 5
static const struct { const char *name, *what; uint8_t app; } msg_apps[NMSGAPPS] = {
	{ "Chats", "DMR, by person or talk group", A_CHATS },
	{ "Inbox", "Everything received, newest first", A_INBOX }, { "APRS messages", "To you, and bulletins", A_APRS },
	{ "Pager", "POCSAG and FLEX pages", A_PAGER }, { "Text", "DMR and WaveX texts", A_TEXT } };
static void msg_row(int i, char *a, char *b)
{
	char *p = put_s(a, msg_apps[i].name); put_s(b, ">");
	int u = msg_apps[i].app == A_INBOX ? inbox_unread() : msg_apps[i].app == A_CHATS ? chats_unread() : 0;
	if (u) { p = put_s(p, "  ("); p = put_u(p, (uint32_t)u, 1, ' '); put_s(p, " new)"); }
}
static void msgs_draw(void)
{
	if (lst_row != msg_row || lst_n != NMSGAPPS) list_set(NMSGAPPS, 0, msg_row);
	list_draw("Messages", msg_apps[lst_i < NMSGAPPS ? lst_i : 0].what);
}
static void aprs_open_msgs(void) { aprs_v = AV_MSGS; aprs_msgs_draw(1); }
static int inb_wrap(const char *s, char out[4][56])	// word wrap for the small font, 188 pixels, up to 4 lines
{
	int n = 0, len = (int)strlen(s), i = 0;
	while (i < len && n < 4) {
		while (s[i] == ' ') i++;
		int end = i, brk = -1; char ln[56];
		while (end < len && end - i < 54) {
			memcpy(ln, s + i, (size_t)(end - i + 1)); ln[end - i + 1] = 0;
			if (gfx_text_w(&f_small, ln) > 188) break;
			if (s[end] == ' ') brk = end;
			end++;
		}
		if (end < len && brk > i && n < 3) end = brk;
		memcpy(out[n], s + i, (size_t)(end - i)); out[n][end - i] = 0;
		n++; i = end;
	}
	return n;
}
// 1.6: a DMR sender by its callsign and name when the radio's ID list has it, as the text banner shows it (else the ID
// and its country); every other kind as it came
static char *inb_put_from(char *p, const inbox_t *m, int full)	// full: the message opened (else a list row: the callsign only)
{
	if (m->type == IN_DMR && m->from[0] >= '0' && m->from[0] <= '9') {
		uint32_t id = 0; for (const char *q = m->from; *q >= '0' && *q <= '9'; q++) id = id * 10 + (uint32_t)(*q - '0');
		char c[8], n[16];
		if (full) return put_caller(p, id, 0);
		if (iddb_find(id, c, n)) return put_s(p, c);
	}
	return put_s(p, m->from[0] ? m->from : "?");
}
static void inb_row(int i, char *a, char *b)	// 1.6: who, then the message on two lines (tall rows); its kind and time on the right
{
	char *p = inb_put_from(a, &inbox[i], 0); *p++ = '\n'; put_s(p, inbox[i].text);
	p = put_s(b, inbox_type_name(inbox[i].type)); p = put_s(p, " "); p = put_u(p, inbox[i].hour, 2, '0'); *p++ = ':'; put_u(p, inbox[i].minute, 2, '0');
}
static void inb_list(void)
{
	uint32_t dim = 0; for (int i = 0; i < ninbox && i < 32; i++) if (!inbox[i].unread) dim |= 1u << i;
	if (lst_row != inb_row || lst_n != ninbox) list_set(ninbox, lst_row == inb_row ? lst_i : 0, inb_row);
	lst_small = 1; lst_dim = dim; list_tall();
}
static void inbox_draw(int full)
{
	char t[80], *p;
	if (inb_view >= 0 && inb_view < ninbox) {
		const inbox_t *m = &inbox[inb_view];
		inbox_read(inb_view);
		app_title(inbox_type_name(m->type));
		gfx_fill(0, 50, SAFE_W, 230, C_BG);
		gfx_round(CARD_X, 52, CARD_W, 190, 14, C_CARD, C_BG);
		{ char fr[40]; inb_put_from(fr, m, 1); text_fit(&f_med, 16, 62, fr, C_CYAN, C_CARD, 146); }	// (1.6: clear of the time on the right)
		p = put_u(t, m->hour, 2, '0'); *p++ = ':'; p = put_u(p, m->minute, 2, '0'); *p = 0;
		gfx_text_r(&f_small, 204, 66, t, C_DIM, C_CARD);
		char ln[4][56]; int n = inb_wrap(m->text, ln);
		for (int k = 0; k < n; k++) gfx_text(&f_small, 16, 100 + 26 * k, ln[k], C_TEXT, C_CARD);
		p = put_u(t, (uint32_t)(inb_view + 1), 1, ' '); p = put_s(p, " of "); put_u(p, (uint32_t)ninbox, 1, ' ');
		gfx_text_c(&f_tiny, SAFE_W / 2, 222, t, C_DIM, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, m->type == IN_DSTAR || m->type == IN_M17 ? "#: home   Back: list" : "#: open in its app   Back: list", C_DIM, C_BG);
		return;
	}
	inb_view = -1;
	if (!ninbox) {
		app_title("Inbox");
		gfx_fill(0, 50, SAFE_W, 230, C_BG);
		empty_card_at(LIST_Y, IC_MAIL, C_BLUE, "No messages yet", "APRS, pager, DMR, WaveX,", "D-STAR and M17");
		return;
	}
	inb_list();
	int u = inbox_unread();
	p = put_s(t, "Inbox"); if (u) { p = put_s(p, "  "); p = put_u(p, (uint32_t)u, 1, ' '); put_s(p, " new"); }
	if (full) gfx_fill(0, 0, SAFE_W, SAFE_H, C_BG);
	list_draw(t, "OK: the whole message");	// 1.6: each row shows its kind and time
	(void)full;
}
static void inbox_key(int k)
{
	if (inb_view >= 0) {
		if (k == K_UP || k == K_DOWN) { int n = inb_view + (k == K_DOWN ? 1 : -1); if (n >= 0 && n < ninbox) { inb_view = n; inbox_draw(1); } return; }
		if (k == K_HASH) {
			int ty = inbox[inb_view].type, was = inb_view; inb_view = -1;
			if (ty == IN_APRS) { open_app(A_APRS); msg_from = 1; aprs_open_msgs(); }
			else if (ty == IN_POCSAG || ty == IN_FLEX) { open_app(A_PAGER); msg_from = 1; }
			else if (ty == IN_DMR) { chats_open_dmr(inbox[was].from, inbox[was].text); msg_from = 1; }	// its chat (chats.inc)
			else if (ty == IN_WAVEX) { open_app(A_TEXT); msg_from = 1; }
			else { screen = S_HOME; home_draw(); }
		}
		return;
	}
	if (!ninbox) return;
	if (k == K_UP || k == K_DOWN) { list_key(k); inbox_draw(1); return; }
	if (k == K_OK) { inb_view = lst_i; inbox_draw(1); }
}
static void msgs_open(int i)
{
	int a = msg_apps[i].app;
	open_app(a);
	msg_from = 1;
	if (a == A_APRS) aprs_open_msgs();
}
static void msgs_back(int app)	// back to MESSAGES, on that app's row
{
	int i = 0; while (i < NMSGAPPS - 1 && msg_apps[i].app != app) i++;
	open_app(A_MSGS); list_set(NMSGAPPS, i, msg_row); msgs_draw();
}
static int inbox_back(void) { if (inb_view < 0) return 0; inb_view = -1; lst_row = 0; inbox_draw(1); return 1; }
