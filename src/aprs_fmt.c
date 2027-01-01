// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32 APRS: reading and writing APRS packets (see aprs_fmt.h). Written from the APRS 1.0.1 specification
// (APRS101.pdf) and its addenda on aprs.org (APRS 1.1 reply-acks, the Mic-E device suffixes, DAO, the SSID symbols);
// Dire Wolf's decode_aprs.c was the reference for the corner cases of Mic-E.
#include "aprs_fmt.h"
#include "ax25.h"
#include "mini.h"

const char *const aprs_mice_names[9] = { "Off duty", "En route", "In service", "Returning", "Committed", "Special",
					 "Priority", "EMERGENCY", "Custom" };

static int isdig(char c) { return c >= '0' && c <= '9'; }
// the UTC time of a 7-character stamp: DDHHMMz or HHMMSSh (DDHHMM/ is local time: not taken)
static void stamp(aprs_pkt_t *p, const char *t)
{
	for (int i = 0; i < 6; i++) if (!isdig(t[i])) return;
	int a = (t[0] - '0') * 10 + t[1] - '0', b = (t[2] - '0') * 10 + t[3] - '0', c = (t[4] - '0') * 10 + t[5] - '0';
	if (t[6] == 'z' && a >= 1 && a <= 31 && b < 24 && c < 60) { p->ts_h = (uint8_t)b; p->ts_m = (uint8_t)c; p->ts_s = 0xFF; }
	else if (t[6] == 'h' && a < 24 && b < 60 && c < 60) { p->ts_h = (uint8_t)a; p->ts_m = (uint8_t)b; p->ts_s = (uint8_t)c; }
}
static int starts(const char *s, const char *pre) { while (*pre) if (*s++ != *pre++) return 0; return 1; }
static int num(const char *p, int n, int *v)		// n digits (a leading '-' allowed), 0 if not
{
	int s = 1, r = 0, i = 0;
	if (n > 1 && p[0] == '-') { s = -1; i = 1; }
	for (; i < n; i++) { if (!isdig(p[i])) return 0; r = r * 10 + p[i] - '0'; }
	*v = s * r;
	return 1;
}
static double fsqrt(double x) { if (x <= 0) return 0; double r = x > 1 ? x / 2 : 1; for (int i = 0; i < 30; i++) r = (r + x / r) / 2; return r; }
static double powi(double b, int e) { double r = 1; while (e > 0) { if (e & 1) r *= b; b *= b; e >>= 1; } return r; }
static void cpy(char *d, const char *s, int n, int max)	// n chars (stops at NUL), printable only, trailing spaces cut
{
	int k = 0;
	for (int i = 0; i < n && s[i] && k < max - 1; i++) d[k++] = s[i] >= 32 && s[i] < 127 ? s[i] : ' ';
	while (k && d[k - 1] == ' ') k--;
	d[k] = 0;
}
static int has(const char *s, int n, const char *w)	// w appears in s[0..n)
{
	int wl = (int)strlen(w);
	for (int i = 0; i + wl <= n; i++) if (!memcmp(s + i, w, (size_t)wl)) return 1;
	return 0;
}
#define KN2KMH(k) ((int)(((int32_t)(k) * 1852 + 500) / 1000))
#define MPH2KMH(m) ((int)(((int32_t)(m) * 1609 + 500) / 1000))

// ---- positions ----
static int32_t plain_coord(const char *p, int deg, char *hemi, int *amb)	// "4903.50N" / "07201.75W" -> 1e-5 deg
{
	char d[9];
	int blanks = 0;
	for (int i = 0; i < deg + 5; i++) {
		char c = p[i];
		if (i == deg + 2) { if (c != '.' && c != ' ') return APRS_NOPOS; d[i] = '.'; continue; }
		if (c == ' ') { blanks++; c = '0'; } else if (!isdig(c)) return APRS_NOPOS;
		d[i] = c;
	}
	int v, mm, hh;
	if (!num(d, deg, &v) || !num(d + deg, 2, &mm) || !num(d + deg + 3, 2, &hh) || mm > 59) return APRS_NOPOS;
	*hemi = p[deg + 5];
	if (amb && blanks > *amb) *amb = (uint8_t)blanks;
	return v * 100000 + (mm * 100 + hh) * 50 / 3;
}
static int b91(const char *p, int n, int32_t *v)
{
	int32_t r = 0;
	for (int i = 0; i < n; i++) { if (p[i] < 33 || p[i] > 124) return 0; r = r * 91 + (p[i] - 33); }
	*v = r;
	return 1;
}

static void wx_fields(aprs_pkt_t *p, const char *s, int n, int start_wind);
static void comment(aprs_pkt_t *p, const char *s, int n)	// the rest: /A= altitude, DAO, EMERGENCY, the text
{
	char t[80];
	int k = 0;
	for (int i = 0; i < n && k < (int)sizeof t - 1; i++) {
		if (s[i] == '/' && i + 9 <= n && s[i + 1] == 'A' && s[i + 2] == '=') {	// /A=001234 feet (may be -01234)
			int v;
			if (num(s + i + 3, 6, &v)) { p->alt = (int32_t)v * 3048 / 10000; i += 8; continue; }
		}
		if (s[i] == '!' && i + 5 <= n && s[i + 4] == '!' && (s[i + 1] == 'W' || s[i + 1] == 'w') && p->lat != APRS_NOPOS) {
			int dy, dx;					// DAO: one more digit of each coordinate's minutes
			if (s[i + 1] == 'W' && isdig(s[i + 2]) && isdig(s[i + 3])) { dy = (s[i + 2] - '0') * 5 / 3; dx = (s[i + 3] - '0') * 5 / 3; }
			else if (s[i + 1] == 'w' && s[i + 2] >= 33 && s[i + 2] <= 123 && s[i + 3] >= 33 && s[i + 3] <= 123) {
				dy = (s[i + 2] - 33) * 1000 / 5460; dx = (s[i + 3] - 33) * 1000 / 5460;
			} else dy = dx = -1;
			if (dy >= 0) { p->lat += p->lat < 0 ? -dy : dy; p->lon += p->lon < 0 ? -dx : dx; i += 4; continue; }
		}
		if (s[i] == '|' && i + 5 < n) {				// |ss1122..| base-91 telemetry (APRS 1.2): 2 to 7 pairs
			int e = i + 1;
			while (e < n && s[e] >= 33 && s[e] <= 123) e++;
			int len = e - i - 1;
			if (e < n && s[e] == '|' && len >= 4 && len <= 14 && !(len & 1)) {
				int np = len / 2, na = np - 1 > 5 ? 5 : np - 1;
				#define B91(k) ((s[i + 1 + 2 * (k)] - 33) * 91 + (s[i + 2 + 2 * (k)] - 33))
				p->tl_seq = (uint16_t)B91(0);
				for (int a = 0; a < na; a++) p->tl_a[a] = (uint16_t)B91(a + 1);
				if (np == 7) {				// the digital channels: B1 is the lowest bit there, the top one here
					int v = B91(6); uint8_t b = 0;
					for (int d = 0; d < 8; d++) if (v >> d & 1) b |= (uint8_t)(0x80 >> d);
					p->tl_bits = b; p->tl_hasbits = 1;
				}
				#undef B91
				p->telem = (uint8_t)na; i = e; continue;
			}
		}
		t[k++] = s[i] >= 32 && s[i] < 127 ? s[i] : ' ';
	}
	t[k] = 0;
	if (has(t, k, "EMERGENCY")) p->emergency = 1;
	int b = 0; while (t[b] == ' ') b++;
	cpy(p->text, t + b, k - b, sizeof p->text);
}

// after a position (plain or compressed): the data extension, then the comment (or the weather)
static void after_pos(aprs_pkt_t *p, const char *s, int n, int plain)
{
	int v1, v2;
	if (plain && n >= 7 && s[3] == '/' && num(s, 3, &v1) && num(s + 4, 3, &v2)) {	// CSE/SPD (wind for a weather station)
		if (p->sym_c == '_') { p->wx_dir = (int16_t)v1; p->wx_wind = (int16_t)MPH2KMH(v2); p->type = AP_WX; s += 7; n -= 7; wx_fields(p, s, n, 0); return; }
		if (v1 >= 1 && v1 <= 360) p->course = (int16_t)v1;
		p->speed = (int16_t)KN2KMH(v2);
		s += 7; n -= 7;
		if (n >= 8 && s[0] == '/' && s[4] == '/') { s += 8; n -= 8; }	// /BRG/NRQ (direction finding)
	} else if (plain && n >= 7 && !memcmp(s, "PHG", 3) && isdig(s[3]) && s[4] >= '0' && isdig(s[5]) && isdig(s[6])) {
		// PHGphgd: power p^2 W, height 10 x 2^h ft, gain g dB; range = sqrt(2 x height x sqrt(P / 10 x gain / 2)) miles
		static const uint16_t g100[10] = { 100, 126, 158, 200, 251, 316, 398, 501, 631, 794 };
		int pw = (s[3] - '0') * (s[3] - '0');
		double ht = 10.0; for (int h = s[4] - '0'; h > 0; h--) ht *= 2;
		double mi = fsqrt(2.0 * ht * fsqrt(pw / 10.0 * g100[s[5] - '0'] / 200.0));
		p->phg_km = (int16_t)(mi * 1.609 + 0.5);
		s += 7; n -= 7;
		if (n > 0 && s[0] >= '0' && s[0] <= 'Z' && (n == 1 || s[1] == '/' || s[1] == ' ')) { s++; n--; }	// PHGR: the beacon rate
	} else if (plain && n >= 7 && (!memcmp(s, "RNG", 3) || !memcmp(s, "DFS", 3))) {
		if (s[0] == 'R') { int v; if (num(s + 3, 4, &v)) p->phg_km = (int16_t)(v * 1609 / 1000); }	// RNGrrrr: miles
		s += 7; n -= 7;
	}
	if (p->sym_c == '_' && n > 0 && (s[0] == 'c' || s[0] == 'g' || s[0] == 't')) { p->type = AP_WX; wx_fields(p, s, n, 1); return; }
	comment(p, s, n);
}

static int plain_pos(aprs_pkt_t *p, const char *s, int n)	// 19 chars; 1 if read
{
	if (n < 19) return 0;
	char h1, h2;
	int amb = 0;
	int32_t la = plain_coord(s, 2, &h1, &amb), lo = plain_coord(s + 9, 3, &h2, 0);
	if (la == APRS_NOPOS || lo == APRS_NOPOS || (h1 != 'N' && h1 != 'S') || (h2 != 'E' && h2 != 'W') || la > 9000000 || lo > 18000000) return 0;
	p->lat = h1 == 'S' ? -la : la; p->lon = h2 == 'W' ? -lo : lo; p->amb = (uint8_t)amb;
	p->sym_t = s[8]; p->sym_c = s[18];
	if (p->type == AP_NONE) p->type = AP_POS;
	after_pos(p, s + 19, n - 19, 1);
	return 1;
}
static int compressed_pos(aprs_pkt_t *p, const char *s, int n)	// 13 chars
{
	int32_t y, x;
	if (n < 13 || !b91(s + 1, 4, &y) || !b91(s + 5, 4, &x)) return 0;
	char t = s[0];
	if (t >= 'a' && t <= 'j') t = (char)(t - 'a' + '0');		// overlay digits are sent as a..j
	p->sym_t = t; p->sym_c = s[9];
	p->lat = (int32_t)(9000000 - (int64_t)y * 100000 / 380926);
	p->lon = (int32_t)(-18000000 + (int64_t)x * 100000 / 190463);
	if (p->type == AP_NONE) p->type = AP_POS;
	char c = s[10], sp = s[11];
	int typ = s[12] - 33;
	if (c != ' ' && c >= 33 && sp >= 33 && sp <= 124) {
		if (((typ >> 3) & 3) == 2) { int e = (c - 33) * 91 + (sp - 33); p->alt = (int32_t)(powi(1.002, e) * 0.3048); }	// GGA: altitude
		else if (c >= '!' && c <= 'z') {
			int crs = (c - 33) * 4;
			p->course = (int16_t)(crs ? crs : 360);
			p->speed = (int16_t)KN2KMH((int)(powi(1.08, sp - 33) - 1 + 0.5));
		}
	}
	after_pos(p, s + 13, n - 13, 0);
	return 1;
}
static int any_pos(aprs_pkt_t *p, const char *s, int n)
{
	if (n > 0 && isdig(s[0])) return plain_pos(p, s, n);
	return compressed_pos(p, s, n);
}

// ---- weather: c/s/g/t/r/p/P/h/b fields (APRS101 chapter 12) ----
static void wx_fields(aprs_pkt_t *p, const char *s, int n, int start_wind)
{
	int i = 0;
	while (i < n) {
		char k = s[i];
		int w = k == 'b' ? 5 : k == 'h' ? 2 : (k == 'c' || k == 's' || k == 'g' || k == 't' || k == 'r' || k == 'p' || k == 'P' || k == 'L' || k == 'l') ? 3 : 0;
		if (!w || i + 1 + w > n) break;
		int v, ok = num(s + i + 1, w, &v);
		if (ok) switch (k) {
		case 'c': p->wx_dir = (int16_t)v; break;
		case 's': p->wx_wind = (int16_t)MPH2KMH(v); break;
		case 'g': p->wx_gust = (int16_t)MPH2KMH(v); break;
		case 't': p->wx_temp = (int16_t)((v - 32) * 50 / 9); break;
		case 'r': p->wx_rain = (int16_t)(v * 254 / 100); break;
		case 'h': p->wx_hum = (int16_t)(v ? v : 100); break;
		case 'b': p->wx_press = (int16_t)v; break;
		}
		i += 1 + w;
	}
	(void)start_wind;
	int b = i; while (b < n && s[b] == ' ') b++;
	cpy(p->text, s + b, n - b, sizeof p->text);
}

// ---- Mic-E ----
static void mice(aprs_pkt_t *p, const char *s, int n)
{
	const char *d = p->dst;
	if ((int)strlen(d) < 6 || n < 9) { p->type = AP_OTHER; return; }
	int dg[6], std = 0, cust = 0, abc = 0;
	for (int i = 0; i < 6; i++) {
		char c = d[i]; int v, bit = 0;
		if (c >= '0' && c <= '9') v = c - '0';
		else if (c >= 'A' && c <= 'J') { v = c - 'A'; bit = 1; if (i < 3) cust = 1; }
		else if (c >= 'P' && c <= 'Y') { v = c - 'P'; bit = 1; if (i < 3) std = 1; }
		else if (c == 'K') { v = 0; bit = 1; if (i < 3) cust = 1; p->amb++; }
		else if (c == 'L') { v = 0; p->amb++; }
		else if (c == 'Z') { v = 0; bit = 1; if (i < 3) std = 1; p->amb++; }
		else { p->type = AP_OTHER; return; }
		dg[i] = v;
		if (i < 3) abc = abc << 1 | bit;
	}
	int north = d[3] >= 'P' && d[3] <= 'Z', offs = d[4] >= 'P' && d[4] <= 'Z', west = d[5] >= 'P' && d[5] <= 'Z';
	int32_t la = (dg[0] * 10 + dg[1]) * 100000 + ((dg[2] * 10 + dg[3]) * 100 + dg[4] * 10 + dg[5]) * 50 / 3;
	p->lat = north ? la : -la;
	// the longitude: degrees, minutes, hundredths (Dire Wolf's ranges)
	int c0 = (uint8_t)s[1], c1 = (uint8_t)s[2], c2 = (uint8_t)s[3], deg, min;
	if (offs && c0 >= 118 && c0 <= 127) deg = c0 - 118;
	else if (!offs && c0 >= 38 && c0 <= 127) deg = c0 - 38 + 10;
	else if (offs && c0 >= 108 && c0 <= 117) deg = c0 - 108 + 100;
	else if (offs && c0 >= 38 && c0 <= 107) deg = c0 - 38 + 110;
	else { p->type = AP_OTHER; return; }
	if (c1 >= 88 && c1 <= 97) min = c1 - 88; else if (c1 >= 38 && c1 <= 87) min = c1 - 38 + 10; else { p->type = AP_OTHER; return; }
	if (c2 < 28 || c2 > 127) { p->type = AP_OTHER; return; }
	int32_t lo = deg * 100000 + (min * 100 + c2 - 28) * 50 / 3;
	p->lon = west ? -lo : lo;
	int sp = ((uint8_t)s[4] - 28) * 10 + ((uint8_t)s[5] - 28) / 10, cr = (((uint8_t)s[5] - 28) % 10) * 100 + ((uint8_t)s[6] - 28);
	if (sp >= 800) sp -= 800;
	if (cr >= 400) cr -= 400;
	p->speed = (int16_t)KN2KMH(sp);
	p->course = (int16_t)(cr >= 1 && cr <= 360 ? cr : -1);
	p->sym_c = s[7]; p->sym_t = s[8];
	p->msg_cap = 1;
	p->type = AP_MICE;
	if (std && cust) p->mice = MICE_CUSTOM;
	else if (!abc) { p->mice = MICE_EMERG; p->emergency = 1; }
	else if (cust) p->mice = MICE_CUSTOM;
	else p->mice = (uint8_t)(7 - abc);
	// the rest: a device prefix or suffix, an altitude "xxx}", the comment
	const char *c = s + 9; int cn = n - 9;
	while (cn > 0 && (c[cn - 1] == '\r' || c[cn - 1] == '\n')) cn--;
	static const struct { char pre, suf; const char *name; } legacy[] = {
		{ '>', '=', "Kenwood TH-D72" }, { '>', '^', "Kenwood TH-D74" }, { '>', '&', "Kenwood TH-D75" }, { '>', 0, "Kenwood TH-D7" },
		{ ']', '=', "Kenwood TM-D710" }, { ']', '&', "Kenwood TM-D750" }, { ']', 0, "Kenwood TM-D700" },
	};
	static const struct { char a, b; const char *name; } suff[] = {
		{ '_', ' ', "Yaesu VX-8" }, { '_', '"', "Yaesu FTM-350" }, { '_', '#', "Yaesu VX-8G" }, { '_', '$', "Yaesu FT1D" },
		{ '_', '(', "Yaesu FT2D" }, { '_', '0', "Yaesu FT3D" }, { '_', '3', "Yaesu FT5D" }, { '_', '1', "Yaesu FTM-300D" },
		{ '_', '2', "Yaesu FTM-200D" }, { '_', '4', "Yaesu FTM-500D" }, { '_', '5', "Yaesu FTM-510D" }, { '_', '6', "Yaesu FTX-1" },
		{ '_', '7', "Yaesu FTM-310D" }, { '_', ')', "Yaesu FTM-100D" }, { '_', '%', "Yaesu FTM-400DR" },
		{ '(', '5', "Anytone D578UV" }, { '(', '8', "Anytone D878UV" }, { '|', '3', "Byonics TinyTrak3" },
		{ '|', '4', "Byonics TinyTrak4" }, { '[', '1', "APRSdroid" }, { ' ', 'X', "SainSonic AP510" },
	};
	if (cn > 0 && (c[0] == '>' || c[0] == ']')) {
		for (unsigned i = 0; i < sizeof legacy / sizeof legacy[0]; i++)
			if (legacy[i].pre == c[0] && (!legacy[i].suf || (cn > 1 && c[cn - 1] == legacy[i].suf))) {
				p->dev = legacy[i].name;
				if (legacy[i].suf) cn--;
				break;
			}
		c++; cn--;
	} else if (cn > 0 && (c[0] == '`' || c[0] == '\'')) {
		c++; cn--;
		if (cn >= 2)
			for (unsigned i = 0; i < sizeof suff / sizeof suff[0]; i++)
				if (c[cn - 2] == suff[i].a && c[cn - 1] == suff[i].b) { p->dev = suff[i].name; cn -= 2; break; }
	}
	int32_t a;
	if (cn >= 4 && c[3] == '}' && b91(c, 3, &a)) { p->alt = a - 10000; c += 4; cn -= 4; }
	comment(p, c, cn);
}

// ---- messages ----
int aprs_group_addr(const char *to)	// a group or bulletin addressee, never acknowledged: BLNn, BLNnGROUP, NWS, SKY, CWA, ALL, QST, CQ
{
	char t[10]; int n = 0;
	while (n < 9 && to[n] && to[n] != ' ') { t[n] = to[n] >= 'a' && to[n] <= 'z' ? (char)(to[n] - 32) : to[n]; n++; }
	t[n] = 0;
	if (!strcmp(t, "ALL") || !strcmp(t, "QST") || !strcmp(t, "CQ")) return 1;
	if (n >= 4 && !memcmp(t, "BLN", 3) && ((t[3] >= '0' && t[3] <= '9') || (t[3] >= 'A' && t[3] <= 'Z'))) return 1;
	return n >= 3 && (!memcmp(t, "NWS", 3) || !memcmp(t, "SKY", 3) || !memcmp(t, "CWA", 3));
}
static void message(aprs_pkt_t *p, const char *s, int n)	// after ':'
{
	if (n < 10 || s[9] != ':') { p->type = AP_OTHER; return; }
	cpy(p->to, s, 9, sizeof p->to);
	const char *t = s + 10; int tn = n - 10;
	while (tn > 0 && (t[tn - 1] == '\r' || t[tn - 1] == '\n')) tn--;
	// and the group addressees ALL, QST, CQ: shown, never acknowledged
	if (!memcmp(p->to, "BLN", 3) || !memcmp(p->to, "NWS", 3) || !memcmp(p->to, "SKY", 3) || !memcmp(p->to, "CWA", 3) || aprs_group_addr(p->to)) {
		p->type = AP_BULLETIN; cpy(p->text, t, tn, sizeof p->text); return;
	}
	if (tn >= 3 && (!memcmp(t, "ack", 3) || !memcmp(t, "rej", 3))) {
		p->type = t[0] == 'a' ? AP_ACK : AP_REJ;
		int k = 0;
		for (int i = 3; i < tn && k < 5 && t[i] != '}' && t[i] != ' '; i++) p->id[k++] = t[i];
		p->id[k] = 0;
		return;
	}
	if (tn >= 5 && (!memcmp(t, "PARM.", 5) || !memcmp(t, "UNIT.", 5) || !memcmp(t, "EQNS.", 5) || !memcmp(t, "BITS.", 5))) {
		p->type = AP_TELEM; cpy(p->text, t, tn, sizeof p->text); return;
	}
	p->type = AP_MSG;
	int br = -1;
	for (int i = tn - 1; i >= 0 && i >= tn - 12; i--) if (t[i] == '{') { br = i; break; }
	if (br >= 0) {				// {MM or, APRS 1.1 reply-ack, {MM}AA
		int k = 0, i = br + 1;
		for (; i < tn && t[i] != '}' && k < 5; i++) p->id[k++] = t[i];
		p->id[k] = 0;
		if (i < tn && t[i] == '}') { k = 0; for (i++; i < tn && k < 5; i++) p->ackid[k++] = t[i]; p->ackid[k] = 0; }
		tn = br;
	}
	if (tn > 0 && t[0] == '?') p->type = AP_QUERY;	// a directed query (?APRSP, ?APRSS, ...)
	cpy(p->text, t, tn, sizeof p->text);
}

// ---- raw GPS: $GPRMC / $GPGGA (any talker) ----
static int field(const char *s, int n, int idx, const char **f)
{
	int i = 0;
	while (idx && i < n) { if (s[i++] == ',') idx--; }
	if (idx) return 0;
	*f = s + i;
	int k = 0; while (i + k < n && s[i + k] != ',' && s[i + k] != '*') k++;
	return k;
}
static int32_t nmea_coord(const char *f, int k, int deg)	// "4916.45" style
{
	int dot = 0; while (dot < k && f[dot] != '.') dot++;
	if (dot != deg + 2) return APRS_NOPOS;
	int d, m, frac = 0, fl = 0;
	if (!num(f, deg, &d) || !num(f + deg, 2, &m)) return APRS_NOPOS;
	for (int i = dot + 1; i < k && fl < 4; i++, fl++) { if (!isdig(f[i])) return APRS_NOPOS; frac = frac * 10 + f[i] - '0'; }
	while (fl < 4) { frac *= 10; fl++; }			// 1/10000 minute
	return d * 100000 + (int32_t)(((int64_t)m * 10000 + frac) / 6);
}
static void nmea(aprs_pkt_t *p, const char *s, int n)
{
	const char *f; int k, li, ni;
	if (n >= 6 && !memcmp(s + 3, "RMC", 3)) { li = 3; ni = 5; }
	else if (n >= 6 && !memcmp(s + 3, "GGA", 3)) { li = 2; ni = 4; }
	else { p->type = AP_OTHER; return; }
	int32_t la, lo;
	k = field(s, n, li, &f); la = k ? nmea_coord(f, k, 2) : APRS_NOPOS;
	k = field(s, n, li + 2, &f); lo = k ? nmea_coord(f, k, 3) : APRS_NOPOS;
	if (la == APRS_NOPOS || lo == APRS_NOPOS) { p->type = AP_OTHER; return; }
	k = field(s, n, li + 1, &f); if (k && f[0] == 'S') la = -la;
	k = field(s, n, ni + 1, &f); if (k && f[0] == 'W') lo = -lo;
	p->lat = la; p->lon = lo; p->type = AP_POS; p->sym_t = '/'; p->sym_c = '/';
}

#define APRS_THIRD_MAX 3	// sweep item 9: at most this many nested third-party packets
static void aprs_parse_info_d(const char *s, int n, aprs_pkt_t *p, int depth);
void aprs_parse_info(const char *s, int n, aprs_pkt_t *p) { aprs_parse_info_d(s, n, p, 0); }
static void aprs_parse_info_d(const char *s, int n, aprs_pkt_t *p, int depth)
{
	if (n < 1) { p->type = AP_OTHER; return; }
	char dti = s[0];
	switch (dti) {
	case '!': case '=': case '/': case '@': {
		p->msg_cap = dti == '=' || dti == '@';
		int skip = 1;
		if (dti == '/' || dti == '@') { if (n < 8) break; p->ts = 1; skip = 8; stamp(p, s + 1); }
		if (!any_pos(p, s + skip, n - skip)) p->type = AP_OTHER;
		return;
	}
	case '`': case '\'': case 0x1C: case 0x1D: mice(p, s, n); return;
	case ';':					// object: name (9), * or _, time (7), position
		if (n < 18 || (s[10] != '*' && s[10] != '_')) break;
		cpy(p->name, s + 1, 9, sizeof p->name);
		p->killed = s[10] == '_'; p->ts = 1;
		p->type = AP_OBJECT;
		if (!any_pos(p, s + 18, n - 18)) p->type = AP_OTHER;
		return;
	case ')': {					// item: name (3..9), ! or _, position
		int e = 1; while (e < n && e <= 10 && s[e] != '!' && s[e] != '_') e++;
		if (e < 4 || e > 10 || e >= n) break;
		cpy(p->name, s + 1, e - 1, sizeof p->name);
		p->killed = s[e] == '_';
		p->type = AP_ITEM;
		if (!any_pos(p, s + e + 1, n - e - 1)) p->type = AP_OTHER;
		return;
	}
	case '>': {					// status, maybe with a DHMz time first
		int b = 1;
		if (n >= 8 && s[7] == 'z' && isdig(s[1]) && isdig(s[6])) { b = 8; p->ts = 1; stamp(p, s + 1); }
		p->type = AP_STATUS;
		cpy(p->text, s + b, n - b, sizeof p->text);
		if (has(p->text, (int)strlen(p->text), "EMERGENCY")) p->emergency = 1;
		return;
	}
	case ':': message(p, s + 1, n - 1); return;
	case '_':					// weather without a position: MDHM time (8), then c...s...
		if (n < 9) break;
		p->type = AP_WX; p->ts = 1;
		wx_fields(p, s + 9, n - 9, 1);
		return;
	case 'T': {					// T#seq,a1,a2,a3,a4,a5,bbbbbbbb (values may have decimals: the whole part)
		p->type = AP_TELEM; cpy(p->text, s, n, sizeof p->text);
		if (n < 4 || s[1] != '#') return;
		int f;
		const char *q = s + 2, *e = s + n;
		for (f = 0; f < 7 && q < e; f++) {
			int v = 0, frac = 0, any = 0;
			uint8_t b = 0; int nb = 0;
			const char *st = q;
			while (q < e && *q != ',') {
				if (*q == '.') frac = 1;
				else if (isdig(*q) && !frac) { if (v < 60000) v = v * 10 + *q - '0'; any = 1; }
				if (f == 6 && nb < 8 && (*q == '0' || *q == '1')) { b = (uint8_t)(b << 1 | (*q - '0')); nb++; }
				q++;
			}
			if (f == 0) { if (st[0] == 'M' && q - st >= 2) v = 0; p->tl_seq = (uint16_t)v; }	// (MIC: no number)
			else if (f <= 5) { if (!any) break; p->tl_a[f - 1] = (uint16_t)(v > 65535 ? 65535 : v); p->telem = (uint8_t)f; }
			else if (nb == 8) { p->tl_bits = b; p->tl_hasbits = 1; }
			q++;
		}
		return;
	}
	case '?': p->type = AP_QUERY; cpy(p->text, s, n, sizeof p->text); return;
	case '$': nmea(p, s, n); return;
	case '}': {					// third party: SRC>DST,PATH:info
		const char *gt = 0, *co = 0;
		for (int i = 1; i < n; i++) { if (s[i] == '>' && !gt) gt = s + i; if (s[i] == ':') { co = s + i; break; } }
		if (!gt || !co || gt - (s + 1) > 9) break;
		cpy(p->src, s + 1, (int)(gt - s - 1), sizeof p->src);
		const char *de = gt + 1; while (de < co && *de != ',') de++;
		cpy(p->dst, gt + 1, (int)(de - gt - 1), sizeof p->dst);
		p->third = 1; p->via[0] = 0;
		if (depth >= APRS_THIRD_MAX) { p->type = AP_OTHER; break; }	// sweep item 9: refuse a deeper nest, and say it
		aprs_parse_info_d(co + 1, (int)(s + n - co - 1), p, depth + 1);
		return;
	}
	}
	// no known type: a '!' in the first 40 characters (old TNC beacon texts)
	for (int i = 1; i < n && i < 40; i++) if (s[i] == '!' && i + 20 <= n && isdig(s[i + 1])) { if (plain_pos(p, s + i + 1, n - i - 1)) return; }
	p->type = AP_OTHER;
	cpy(p->text, s, n, sizeof p->text);
}

int aprs_parse(const uint8_t *f, int len, aprs_pkt_t *p)
{
	memset(p, 0, sizeof *p);
	p->ts_h = 0xFF;
	p->lat = p->lon = APRS_NOPOS; p->alt = APRS_NOALT; p->course = p->speed = -1;
	p->wx_temp = APRS_NOTEMP; p->wx_dir = p->wx_wind = p->wx_gust = p->wx_hum = p->wx_press = p->wx_rain = -1;
	if (!ax25_is_ui(f, len)) return 0;
	int a = ax25_addr_end(f, len);
	ax25_get_addr(f + 7, p->src);
	ax25_get_addr(f, p->dst);
	for (int i = 14; i < a; i += 7) if (f[i + 6] & 0x80) ax25_get_addr(f + i, p->via);	// the last one used
	if (starts(p->via, "WIDE") || starts(p->via, "TRACE") || starts(p->via, "RELAY")) {	// an untraced alias: the digi before it
		char prev[10] = "";
		for (int i = 14; i < a; i += 7) { char c[10]; ax25_get_addr(f + i, c); if (!(f[i + 6] & 0x80)) break; if (!starts(c, "WIDE")) strcpy(prev, c); }
		strcpy(p->via, prev[0] ? prev : "digi");
	}
	aprs_parse_info((const char *)f + a + 2, len - a - 2, p);
	if (!p->dev) p->dev = aprs_device(p->dst);
	return 1;
}

// ---- writing ----
static char *put_n(char *p, int32_t v, int digits) { for (int i = digits - 1; i >= 0; i--) { p[i] = (char)('0' + v % 10); v /= 10; } return p + digits; }
static char *put_s(char *p, const char *s, char *end) { while (*s && p < end) *p++ = *s++; return p; }
static void b91_put(char *p, int32_t v, int n) { for (int i = n - 1; i >= 0; i--) { p[i] = (char)(33 + v % 91); v /= 91; } }

int aprs_info_pos(const aprs_pos_t *q, int fmt, char *info, int max, char *dest)
{
	if (max < 64) return 0;
	char *p = info, *end = info + max - 1;
	int32_t la = q->lat < 0 ? -q->lat : q->lat, lo = q->lon < 0 ? -q->lon : q->lon;
	int moving = q->speed > 0 && q->course >= 0;
	int kn = q->speed > 0 ? (q->speed * 1000 + 926) / 1852 : 0;		// km/h -> knots
	int crs = q->course >= 0 ? (q->course % 360 ? q->course % 360 : 360) : 0;
	if (fmt == FMT_MICE && dest) {
		// destination: the latitude's six digits, carrying the message bits, N/S, the longitude offset, W/E
		int32_t lam = (la % 100000) * 6000 / 100000;			// minutes x 100
		int dg[6] = { (int)(la / 100000 / 10), (int)(la / 100000 % 10), (int)(lam / 1000), (int)(lam / 100 % 10), (int)(lam / 10 % 10), (int)(lam % 10) };
		int bits = q->mice == MICE_EMERG ? 0 : 7 - (q->mice > 6 ? 1 : q->mice);
		int deg = (int)(lo / 100000), offs = deg < 10 || deg >= 100;
		for (int i = 0; i < 6; i++) {
			int on = i < 3 ? (bits >> (2 - i)) & 1 : i == 3 ? q->lat >= 0 : i == 4 ? offs : q->lon < 0;
			dest[i] = (char)(on ? 'P' + dg[i] : '0' + dg[i]);
		}
		dest[6] = 0;
		int32_t lom = (lo % 100000) * 6000 / 100000;
		int mn = (int)(lom / 100), hh = (int)(lom % 100);
		*p++ = '`';
		*p++ = (char)(deg < 10 ? deg + 118 : deg < 100 ? deg + 28 : deg < 110 ? deg + 8 : deg - 72);
		*p++ = (char)(mn < 10 ? mn + 88 : mn + 28);
		*p++ = (char)(hh + 28);
		int sp = kn > 799 ? 799 : kn, ct = moving ? crs : 0, spt = sp / 10;
		*p++ = (char)(spt + (spt <= 3 ? 108 : 28));
		*p++ = (char)((sp % 10) * 10 + ct / 100 + 28);
		*p++ = (char)(ct % 100 + 28);
		*p++ = q->sym_c; *p++ = q->sym_t;
		if (q->alt != APRS_NOALT) { int32_t a = q->alt + 10000; if (a < 0) a = 0; b91_put(p, a, 3); p += 3; *p++ = '}'; }
	} else if (fmt == FMT_COMPRESSED) {
		*p++ = q->msg_cap ? '=' : '!';
		*p++ = q->sym_t;
		int32_t y = (int32_t)((int64_t)(9000000 - q->lat) * 380926 / 100000), x = (int32_t)((int64_t)(18000000 + q->lon) * 190463 / 100000);
		b91_put(p, y, 4); p += 4; b91_put(p, x, 4); p += 4;
		*p++ = q->sym_c;
		if (moving) {				// course and speed (T: current fix, RMC, software)
			int s = 0; double v = 1;
			while (s < 89 && v - 1 < kn) { v *= 1.08; s++; }
			if (s > 0 && v - 1 - kn > kn - (v / 1.08 - 1)) s--;
			*p++ = (char)(33 + crs / 4 % 90); *p++ = (char)(33 + s); *p++ = (char)(33 + 0x3A);
		} else if (q->alt != APRS_NOALT && q->alt > 0) {	// altitude (T: current fix, GGA, software)
			double ft = q->alt / 0.3048;
			int lo2 = 0, hi2 = 8280;
			while (lo2 < hi2) { int m = (lo2 + hi2) / 2; if (powi(1.002, m) < ft) lo2 = m + 1; else hi2 = m; }
			*p++ = (char)(33 + lo2 / 91); *p++ = (char)(33 + lo2 % 91); *p++ = (char)(33 + 0x32);
		} else { *p++ = ' '; *p++ = ' '; *p++ = (char)(33 + 0x22); }
	} else {
		*p++ = q->msg_cap ? '=' : '!';
		int32_t lam = (int32_t)((int64_t)(la % 100000) * 60000 / 100000), lom = (int32_t)((int64_t)(lo % 100000) * 60000 / 100000);	// minutes x 1000 (DAO)
		p = put_n(p, la / 100000, 2); p = put_n(p, lam / 1000, 2); *p++ = '.'; p = put_n(p, lam / 10 % 100, 2); *p++ = q->lat < 0 ? 'S' : 'N';
		*p++ = q->sym_t;
		p = put_n(p, lo / 100000, 3); p = put_n(p, lom / 1000, 2); *p++ = '.'; p = put_n(p, lom / 10 % 100, 2); *p++ = q->lon < 0 ? 'W' : 'E';
		*p++ = q->sym_c;
		if (moving) { p = put_n(p, crs, 3); *p++ = '/'; p = put_n(p, kn > 999 ? 999 : kn, 3); }
		if (q->alt != APRS_NOALT) {
			int32_t ft = (int32_t)((int64_t)q->alt * 10000 / 3048);
			*p++ = '/'; *p++ = 'A'; *p++ = '=';
			if (ft < 0) { *p++ = '-'; p = put_n(p, -ft > 99999 ? 99999 : -ft, 5); } else p = put_n(p, ft > 999999 ? 999999 : ft, 6);
		}
		if (q->dao) { *p++ = '!'; *p++ = 'W'; *p++ = (char)('0' + lam % 10); *p++ = (char)('0' + lom % 10); *p++ = '!'; }
	}
	if (q->comment && q->comment[0]) p = put_s(p, q->comment, end);
	*p = 0;
	return (int)(p - info);
}

int aprs_info_status(const char *text, char *info, int max)
{
	if (max < 8) return 0;
	char *p = info, *end = info + max - 1;
	*p++ = '>';
	p = put_s(p, text, end);
	*p = 0;
	return (int)(p - info);
}

static char *addressee(char *p, const char *to, char *end)
{
	if (p >= end) return p;
	*p++ = ':';
	int i = 0;
	for (; i < 9 && to[i] && p < end; i++) *p++ = to[i] >= 'a' && to[i] <= 'z' ? (char)(to[i] - 32) : to[i];
	for (; i < 9 && p < end; i++) *p++ = ' ';
	if (p < end) *p++ = ':';
	return p;
}
int aprs_info_msg(const char *to, const char *text, const char *id, char *info, int max)
{
	if (max < 20) return 0;	// review item 3: the 11-byte address block needs a payload byte
	char *p = addressee(info, to, info + max - 8), *end = info + max - 8;
	for (int i = 0; text[i] && i < 67 && p < end; i++) { char c = text[i]; if (c == '|' || c == '~' || c == '{') c = ' '; *p++ = c; }
	if (id && id[0]) { *p++ = '{'; p = put_s(p, id, info + max - 1); }
	*p = 0;
	return (int)(p - info);
}
int aprs_info_ack(const char *to, const char *id, int reject, char *info, int max)
{
	if (max < 20) return 0;	// review item 3: the 11-byte address block needs a payload byte
	char *p = addressee(info, to, info + max - 8);
	p = put_s(p, reject ? "rej" : "ack", info + max - 1);
	p = put_s(p, id, info + max - 1);
	*p = 0;
	return (int)(p - info);
}

// ---- devices (a short list of the common ones; the full list: github.com/aprsorg/aprs-deviceid, by OH7LZB) ----
const char *aprs_device(const char *t)
{
	static const struct { const char *pre; const char *name; } dev[] = {
		{ "APZWVX", "WaveX DM-32" }, { "APLJRT", "APRS LoRa+" }, { "APLJRA", "APRS LoRa+ app" },
		{ "APLRT", "CA2RXU LoRa Tracker" }, { "APLRG", "CA2RXU LoRa iGate" }, { "APDW", "Dire Wolf" },
		{ "APDR", "APRSdroid" }, { "APX", "Xastir" }, { "APRX", "aprx" }, { "APWW", "APRSIS32" },
		{ "APK003", "Kenwood TH-D72" }, { "APK004", "Kenwood TH-D74" }, { "APK005", "Kenwood TH-D75" },
		{ "APK0", "Kenwood TH-D7" }, { "APK103", "Kenwood TM-D750" }, { "APK1", "Kenwood TM-D700" },
		{ "APFMLT", "FMO-LITE" }, { "APJMF1", "AR-APRS" }, { "APJMF2", "AR-LORA" },
		{ "APNETC", "APRS.NET APRS-IS CLI" },
		{ "APY01D", "Yaesu FT1D" }, { "APY02D", "Yaesu FT2D" }, { "APY05D", "Yaesu FT5D" }, { "APY200", "Yaesu FTM-200D" },
		{ "APY300", "Yaesu FTM-300D" }, { "APY310", "Yaesu FTM-310D" }, { "APY400", "Yaesu FTM-400" },
		{ "APY500", "Yaesu FTM-500D" }, { "APY510", "Yaesu FTM-510D" }, { "APYX01", "Yaesu FTX-1" },
		{ "APAT51", "AnyTone AT-D578" }, { "APAT81", "AnyTone AT-D878" }, { "APAT", "AnyTone" },
		{ "APBTUV", "BTECH UV-PRO" }, { "APBT", "BTECH" }, { "APBM", "BrandMeister" }, { "APOT", "OpenTracker" },
		{ "APTT", "TinyTrak" }, { "APIN", "PinPoint" }, { "APMI06", "WX3in1 Plus 2.0" }, { "APMI", "Microsat" },
		{ "APNU", "UIdigi" }, { "APFI", "aprs.fi app" }, { "APLG", "LoRa Gateway" }, { "APLO", "LoRa Tracker" },
		{ "APOSB", "SharkRF openSPOT" }, { "APDG", "ircDDB Gateway" }, { "APKVPA", "kv4p HT" },
	};
	for (unsigned i = 0; i < sizeof dev / sizeof dev[0]; i++)
		if (starts(t, dev[i].pre)) return dev[i].name;
	return 0;
}

// ---- symbols ----
const char *aprs_sym_name(char t, char c)
{
	static const struct { char c; const char *name; } prim[] = {
		{ '!', "Police station" }, { '#', "Digipeater" }, { '$', "Phone" }, { '%', "DX cluster" }, { '&', "HF gateway" },
		{ '\'', "Small aircraft" }, { '(', "Mobile satellite" }, { '*', "Snowmobile" }, { '+', "Red Cross" }, { '-', "House" },
		{ '/', "Dot" }, { ';', "Campground" }, { '<', "Motorcycle" }, { '=', "Railroad" }, { '>', "Car" }, { '?', "Server" },
		{ '@', "Hurricane" }, { 'A', "Aid station" }, { 'E', "Eyeball" }, { 'O', "Balloon" }, { 'P', "Police car" }, { 'R', "RV" },
		{ 'S', "Shuttle" }, { 'U', "Bus" }, { 'X', "Helicopter" }, { 'Y', "Yacht" }, { '[', "Person" }, { '\\', "DF triangle" },
		{ '^', "Large aircraft" }, { '_', "Weather station" }, { 'a', "Ambulance" }, { 'b', "Bicycle" }, { 'f', "Fire truck" },
		{ 'g', "Glider" }, { 'h', "Hospital" }, { 'j', "Jeep" }, { 'k', "Truck" }, { 'n', "Node" }, { 'r', "Repeater" },
		{ 's', "Ship" }, { 'u', "Truck 18 wheels" }, { 'v', "Van" }, { 'w', "Water station" }, { 'y', "House with yagi" },
		{ 'o', "EOC" }, { 'c', "Incident post" }, { 'd', "Fire station" }, { 'e', "Horse" }, { 'i', "IOTA" }, { 'l', "Laptop" },
		{ 'm', "Mic-E repeater" }, { 'p', "Dog" }, { 't', "Truck stop" }, { 'z', "Shelter" }, { 'H', "Hotel" }, { 'K', "School" },
		{ 'N', "NTS station" }, { '`', "Dish antenna" }, { ']', "Mailbox" }, { 'I', "TCP/IP" }, { 'C', "Canoe" }, { 'F', "Tractor" },
		{ 'G', "Grid square" }, { '0', "Circle" }, { 'W', "NWS site" },
	};
	static const struct { char c; const char *name; } alt[] = {
		{ '#', "Digipeater" }, { '&', "Gateway" }, { '-', "House, HF antenna" }, { '>', "Car" }, { '_', "Weather site" }, { 'a', "Red diamond" },
		{ 'n', "Red triangle" }, { 'k', "SUV" }, { 'u', "Truck" }, { 's', "Ship" }, { '!', "Emergency" }, { 'o', "Small circle" }, { 'L', "Lighthouse" },
		{ 'N', "Navigation buoy" }, { 'O', "Rocket" }, { '[', "Wall cloud" }, { 'S', "Satellite" }, { 'W', "NWS site" },
	};
	if (t == '/') { for (unsigned i = 0; i < sizeof prim / sizeof prim[0]; i++) if (prim[i].c == c) return prim[i].name; }
	else for (unsigned i = 0; i < sizeof alt / sizeof alt[0]; i++) if (alt[i].c == c) return alt[i].name;
	return "Station";
}

void aprs_sym_for_ssid(int ssid, char *t, char *c)
{
	// aprs.org/aprs11/SSIDs.txt: 0 home, 1-4 other stations, 5 phones and other networks, 6 special events and
	// satellites, 7 handhelds, 8 boats and RVs, 9 cars, 10 internet links, 11 balloons and aircraft, 12 one-way trackers,
	// 13 weather, 14 trucks, 15 others
	static const char sym[16] = { '-', '-', '-', '-', '-', '$', ';', '[', 's', '>', '&', 'O', '[', '_', 'k', '-' };
	*t = '/'; *c = sym[ssid & 15];
}

// ---- APRS QSY (EA7JRS): the frequency a station announces, read as the APRS LoRa+ tracker reads it (FmCore::parseQsy)
static int qsy_freq(const char *p, uint32_t *hz)	// "FFF.FF" or "FFF.FFF": characters read, 0 if none
{
	for (int i = 0; i < 6; i++) if (i == 3 ? p[i] != '.' : (p[i] < '0' || p[i] > '9')) return 0;
	uint32_t mhz = (uint32_t)((p[0] - '0') * 100 + (p[1] - '0') * 10 + (p[2] - '0')), khz = (uint32_t)((p[4] - '0') * 100 + (p[5] - '0') * 10);
	int n = 6;
	if (p[6] >= '0' && p[6] <= '9') { khz += (uint32_t)(p[6] - '0'); n = 7; }
	*hz = mhz * 1000000u + khz * 1000u;
	return n;
}
static int qsy_end(char c) { return c == ' ' || c == 0; }
static int qsy_d3(const char *p) { return p[0] >= '0' && p[0] <= '9' && p[1] >= '0' && p[1] <= '9' && p[2] >= '0' && p[2] <= '9'; }
static const uint16_t qsy_ctcss[] = { 670, 693, 719, 744, 770, 797, 825, 854, 885, 915, 948, 974, 1000, 1035, 1072, 1109, 1148, 1188,
	1230, 1273, 1318, 1365, 1413, 1462, 1500, 1567, 1598, 1622, 1655, 1679, 1713, 1738, 1773, 1799, 1835, 1862, 1899, 1928, 1966,
	1995, 2035, 2065, 2107, 2181, 2257, 2291, 2336, 2418, 2503, 2541 };
int aprs_qsy(const char *name, const char *comment, aprs_qsy_t *q)
{
	memset(q, 0, sizeof *q);
	const char *p = comment ? comment : "";
	uint32_t hz = 0;
	if (name && qsy_freq(name, &hz)) q->hz = hz;		// a frequency object: "146.94-R"
	{							// the comment's first bytes: "146.940MHz", "146.52 MHz" (an object may say it again)
		while (*p == ' ') p++;
		uint32_t c = 0;
		int n = qsy_freq(p, &c);
		const char *m = p + n;
		if (*m == ' ') m++;			// "146.52 MHz" and "439.125 MHz": the space is optional at any width
		if (n && (m[0] | 32) == 'm' && (m[1] | 32) == 'h' && (m[2] | 32) == 'z') { if (!q->hz) q->hz = c; p = m + 3; }
		else if (!q->hz) return 0;
	}
	if (q->hz < 28000000u || q->hz > 1300000000u) { q->hz = 0; return 0; }
	for (int f = 0; f < 4; f++) {				// tone, offset, range, in any order
		while (*p == ' ') p++;
		if (!*p) break;
		char c = *p, lc = (char)(c | 32);
		int lower = c >= 'a' && c <= 'z';
		if ((lc == 't' || lc == 'c' || lc == 'd') && qsy_d3(p + 1) && qsy_end(p[4])) {
			int v = (p[1] - '0') * 100 + (p[2] - '0') * 10 + (p[3] - '0');
			if (lc == 'd') {
				if (p[1] > '7' || p[2] > '7' || p[3] > '7') break;
				q->tone = q->rtone = (uint16_t)(0x8000 | ((p[1] - '0') << 6 | (p[2] - '0') << 3 | (p[3] - '0')));
			} else {
				uint16_t t = 0;
				for (unsigned i = 0; i < sizeof qsy_ctcss / sizeof qsy_ctcss[0]; i++) if (qsy_ctcss[i] / 10 == v) { t = qsy_ctcss[i]; break; }
				if (!t) break;
				q->tone = t; if (lc == 'c') q->rtone = t;
			}
			q->narrow = (uint8_t)lower; p += 4;
		} else if (lc == 't' && (p[1] | 32) == 'o' && (p[2] | 32) == 'f' && (p[3] | 32) == 'f' && qsy_end(p[4])) {
			q->tone = q->rtone = 0; q->said_offset = 1; q->offset = 0; q->narrow = (uint8_t)lower; p += 4;	// no tone, simplex
		} else if ((c == '1' || c == 'l') && p[1] == '7' && p[2] == '5' && p[3] == '0' && qsy_end(p[4])) {
			q->burst = 1; q->narrow = c == 'l'; p += 4;
		} else if ((c == '+' || c == '-') && qsy_d3(p + 1) && qsy_end(p[4])) {
			int32_t v = ((p[1] - '0') * 100 + (p[2] - '0') * 10 + (p[3] - '0')) * 10000;
			q->said_offset = 1; q->offset = c == '-' ? -v : v; p += 4;
		} else if (lc == 'r' && p[1] >= '0' && p[1] <= '9' && p[2] >= '0' && p[2] <= '9' && ((p[3] | 32) == 'k' || (p[3] | 32) == 'm') && qsy_end(p[4])) {
			int v = (p[1] - '0') * 10 + (p[2] - '0');
			q->range_km = (uint16_t)((p[3] | 32) == 'm' ? (v * 1609 + 500) / 1000 : v); p += 4;
		} else break;
	}
	if (!q->said_offset) {					// the band's usual repeater offset (none outside the repeater segments)
		uint32_t f = q->hz;
		if (f >= 145600000u && f < 145800000u) q->offset = -600000;			// 2 m, IARU Region 1
		else if (f >= 146610000u && f < 147000000u) q->offset = -600000;		// 2 m, North America
		else if (f >= 147000000u && f < 147400000u) q->offset = 600000;
		else if (f >= 438600000u && f < 439450000u) q->offset = -7600000;		// 70 cm, Region 1
		else if (f >= 442000000u && f < 445000000u) q->offset = 5000000;		// 70 cm, North America
		else if (f >= 447000000u && f < 450000000u) q->offset = -5000000;
	}
	return 1;
}
