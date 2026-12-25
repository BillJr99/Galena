// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: SAME (same.h), in integers: the mark and space oscillators are tables (same_tab.h), the one-bit
// correlators running sums over 15 samples (520.83 baud is 15.36 samples a bit), the bit clock a DPLL in Q24.
// Three copies of a header are sent a second apart: two that agree give it, else a character-by-character majority
// of three, else (6 s after the first) the first that reads as a header.
#include "same.h"
#include "mini.h"
#include "same_tab.h"

static int sncmp(const char *a, const char *b, int n) { for (int i = 0; i < n; i++) { if (a[i] != b[i]) return 1; if (!a[i]) return 0; } return 0; }

#define NB 15				// samples in a bit (8000 / 520.83 = 15.36)
#define STEP 1092267			// 520.83 / 8000 in Q24
#define HMAX 256			// a header: 5 + 8 + 31 x 7 + 6 + 8 + 9 = 253
static int32_t ring[NB][4], aMI, aMQ, aSI, aSQ;
static int ri, mi, si, prev_pos;
static int32_t phase;
static uint8_t shift, synced, nbits;
static char burst[HMAX + 1]; static int blen;
static char copy[3][HMAX + 1]; static uint32_t copy_t[3]; static int ncopy, emitted;
static uint32_t now;			// samples
static uint32_t busy_until;
static char out_hdr[HMAX + 1]; static int out_new, out_eom;
static char last_emit[HMAX + 1]; static uint32_t last_emit_t;

void same_reset(void)
{
	memset(ring, 0, sizeof ring); aMI = aMQ = aSI = aSQ = 0; ri = mi = si = 0; phase = 0; prev_pos = 0;
	shift = 0; synced = 0; nbits = 0; blen = 0; ncopy = 0; emitted = 0; out_new = out_eom = 0; busy_until = 0; last_emit[0] = 0;
}
static int header_end(const char *s)	// the length of a whole header at the start of s, 0 none
{
	if (sncmp(s, "ZCZC-", 5)) return 0;
	const char *plus = s; while (*plus && *plus != '+') plus++;
	if (!*plus) return 0;
	int p = (int)(plus - s), n = (int)strlen(s);
	for (int i = 1; i <= 4; i++) if (p + i >= n || s[p + i] < '0' || s[p + i] > '9') return 0;
	if (p + 5 >= n || s[p + 5] != '-') return 0;
	for (int i = 6; i <= 12; i++) if (p + i >= n || s[p + i] < '0' || s[p + i] > '9') return 0;
	if (p + 13 >= n || s[p + 13] != '-' || p + 22 >= n || s[p + 22] != '-') return 0;
	return p + 23;
}
static void emit(const char *s)
{
	if (!strcmp(s, last_emit) && now - last_emit_t < 8000u * 120) return;	// the same alert again within 2 minutes
	strcpy(last_emit, s); last_emit_t = now;
	if (!strcmp(s, "NNNN")) { out_eom = 1; return; }
	strcpy(out_hdr, s); out_new = 1;
}
static void add_copy(const char *s)
{
	same_msg_t m;
	if (ncopy && now - copy_t[0] > 8000u * 12) { ncopy = 0; emitted = 0; }	// a new alert
	if (ncopy && emitted && strcmp(copy[0], s)) { ncopy = 0; emitted = 0; }	// a different header: a new alert
	if (emitted) return;
	for (int i = 0; i < ncopy; i++) if (!strcmp(copy[i], s) && same_parse(s, &m)) { emit(s); emitted = 1; return; }
	if (ncopy < 3) { strcpy(copy[ncopy], s); copy_t[ncopy] = now; ncopy++; }
	if (ncopy == 3) {			// a character-by-character majority
		char v[HMAX + 1]; int i = 0;
		for (; i < HMAX; i++) {
			char a = copy[0][i], b = copy[1][i], c = copy[2][i];
			char x = a == b || a == c ? a : b == c ? b : a;
			if (!x) break;
			v[i] = x;
			if (!a || !b || !c) { if (!(a == b || a == c || b == c)) break; }
		}
		v[i] = 0;
		int e = header_end(v);
		if (e) { v[e] = 0; if (same_parse(v, &m)) { emit(v); emitted = 1; } }
	}
}
static void timeouts(void)
{
	same_msg_t m;
	if (emitted || !ncopy || now - copy_t[0] < 8000u * 6) return;
	for (int i = 0; i < ncopy; i++) if (same_parse(copy[i], &m)) { emit(copy[i]); emitted = 1; return; }
	ncopy = 0;
}
static void end_burst(void)
{
	synced = 0;
	burst[blen] = 0;
	if (!sncmp(burst, "NNNN", 4)) emit("NNNN");
	else if (!sncmp(burst, "ZCZC", 4)) { int e = header_end(burst); if (e) burst[e] = 0; add_copy(burst); }
	blen = 0;
}
static void bit(int b)
{
	shift = (uint8_t)((shift >> 1) | (b ? 0x80 : 0));
	if (!synced) { if (shift == 0xAB) { synced = 1; nbits = 0; blen = 0; busy_until = now + 8000u * 8; } return; }
	if (++nbits < 8) return;
	nbits = 0;
	uint8_t c = shift;
	if (c == 0xAB && !blen) return;		// still the preamble
	if (c < 0x20 || c > 0x7E || blen >= HMAX) { end_burst(); return; }
	burst[blen++] = (char)c; burst[blen] = 0;
	busy_until = now + 8000u * 8;
	if ((blen == 4 && !sncmp(burst, "NNNN", 4)) || header_end(burst)) end_burst();
}
void same_samples(const int16_t *x, int n)
{
	for (int k = 0; k < n; k++) {
		now++;
		int32_t v = x[k];
		int32_t a = v * mk_c[mi] >> 8, b = v * mk_s[mi] >> 8, c = v * sp_c[si] >> 8, d = v * sp_s[si] >> 8;
		if (++mi >= 96) mi = 0;
		if (++si >= 128) si = 0;
		aMI += a - ring[ri][0]; aMQ += b - ring[ri][1]; aSI += c - ring[ri][2]; aSQ += d - ring[ri][3];
		ring[ri][0] = a; ring[ri][1] = b; ring[ri][2] = c; ring[ri][3] = d;
		if (++ri >= NB) ri = 0;
		int64_t em = (int64_t)aMI * aMI + (int64_t)aMQ * aMQ, es = (int64_t)aSI * aSI + (int64_t)aSQ * aSQ;
		int pos = em > es;
		if (pos != prev_pos) phase -= (int32_t)((int64_t)(phase - (1 << 23)) * 3 / 10);	// a transition: the clock pulled to mid-bit
		prev_pos = pos;
		phase += STEP;
		if (phase >= (1 << 24)) { phase -= 1 << 24; bit(pos); }
	}
	timeouts();
}
int same_busy(void) { return synced || (int32_t)(busy_until - now) > 0; }
int same_poll(same_msg_t *m) { timeouts(); if (!out_new) return 0; out_new = 0; return same_parse(out_hdr, m); }
int same_eom(void) { int e = out_eom; out_eom = 0; return e; }

static int dig(const char *s, int n) { int v = 0; for (int i = 0; i < n; i++) { if (s[i] < '0' || s[i] > '9') return -1; v = v * 10 + s[i] - '0'; } return v; }
int same_parse(const char *h, same_msg_t *m)
{
	int e = header_end(h);
	if (!e || e < 20 || h[8] != '-' || h[12] != '-') return 0;
	memset(m, 0, sizeof *m);
	for (int i = 0; i < 3; i++) {
		m->org[i] = h[5 + i]; m->ev[i] = h[9 + i];
		if (m->org[i] < 'A' || m->org[i] > 'Z' || m->ev[i] < 'A' || m->ev[i] > 'Z') return 0;
	}
	const char *p = h + 13;
	while (*p != '+') {			// PSSCCC-PSSCCC...
		int v = dig(p, 6);
		if (v < 0 || (p[6] != '-' && p[6] != '+')) return 0;
		if (m->nloc < SAME_LOCS) m->loc[m->nloc++] = (uint32_t)v;
		if (++m->nloc_sent > 31) return 0;
		p += 6; if (*p == '-') p++;
	}
	int hh = dig(p + 1, 2), mm = dig(p + 3, 2), jd = dig(p + 6, 3), ih = dig(p + 9, 2), im = dig(p + 11, 2);
	if (!m->nloc_sent || hh < 0 || mm < 0 || jd < 1 || jd > 366 || ih > 23 || im > 59) return 0;
	m->dur_min = (uint16_t)(hh * 60 + mm); m->jd = (uint16_t)jd; m->hh = (uint8_t)ih; m->mm = (uint8_t)im;
	int n = 0; for (int i = 0; i < 8; i++) if (p[14 + i] != ' ') n = i + 1;
	memcpy(m->sender, p + 14, (size_t)n); m->sender[n] = 0;
	return 1;
}
static const struct { char ev[4]; uint8_t lv; const char *name; } events[] = {
	{ "EAN", 3, "Emergency Action Notification" }, { "EAT", 0, "Emergency Action Termination" }, { "NIC", 0, "National Information Center" },
	{ "NPT", 0, "National Periodic Test" }, { "RMT", 0, "Required Monthly Test" }, { "RWT", 0, "Required Weekly Test" },
	{ "ADR", 0, "Administrative Message" }, { "DMO", 0, "Practice/Demo Warning" }, { "NMN", 0, "Network Message Notification" },
	{ "AVW", 3, "Avalanche Warning" }, { "AVA", 1, "Avalanche Watch" }, { "BZW", 3, "Blizzard Warning" }, { "BLU", 1, "Blue Alert" },
	{ "CAE", 2, "Child Abduction Emergency" }, { "CDW", 3, "Civil Danger Warning" }, { "CEM", 3, "Civil Emergency Message" },
	{ "CFW", 2, "Coastal Flood Warning" }, { "CFA", 1, "Coastal Flood Watch" }, { "DSW", 2, "Dust Storm Warning" },
	{ "EQW", 3, "Earthquake Warning" }, { "EVI", 3, "Evacuation Immediate" }, { "EWW", 3, "Extreme Wind Warning" },
	{ "FRW", 3, "Fire Warning" }, { "FFW", 3, "Flash Flood Warning" }, { "FFA", 1, "Flash Flood Watch" }, { "FFS", 1, "Flash Flood Statement" },
	{ "FLW", 2, "Flood Warning" }, { "FLA", 1, "Flood Watch" }, { "FLS", 1, "Flood Statement" }, { "HMW", 3, "Hazardous Materials Warning" },
	{ "HWW", 2, "High Wind Warning" }, { "HWA", 1, "High Wind Watch" }, { "HUW", 3, "Hurricane Warning" }, { "HUA", 2, "Hurricane Watch" },
	{ "HLS", 1, "Hurricane Statement" }, { "LEW", 2, "Law Enforcement Warning" }, { "LAE", 2, "Local Area Emergency" },
	{ "MEP", 1, "Missing and Endangered Persons" }, { "TOE", 2, "911 Telephone Outage Emergency" }, { "NUW", 3, "Nuclear Power Plant Warning" },
	{ "RHW", 3, "Radiological Hazard Warning" }, { "SVR", 2, "Severe Thunderstorm Warning" }, { "SVA", 1, "Severe Thunderstorm Watch" },
	{ "SVS", 1, "Severe Weather Statement" }, { "SPW", 3, "Shelter in Place Warning" }, { "SMW", 2, "Special Marine Warning" },
	{ "SPS", 1, "Special Weather Statement" }, { "SSA", 2, "Storm Surge Watch" }, { "SSW", 3, "Storm Surge Warning" },
	{ "TOR", 3, "Tornado Warning" }, { "TOA", 2, "Tornado Watch" }, { "TRW", 2, "Tropical Storm Warning" }, { "TRA", 1, "Tropical Storm Watch" },
	{ "TSW", 3, "Tsunami Warning" }, { "TSA", 2, "Tsunami Watch" }, { "VOW", 3, "Volcano Warning" }, { "WSW", 2, "Winter Storm Warning" },
	{ "WSA", 1, "Winter Storm Watch" }, { "EWA", 1, "Extreme Wind Watch" }, { "FSW", 2, "Flash Freeze Warning" }, { "FZW", 1, "Freeze Warning" },
	{ "SQW", 2, "Snow Squall Warning" }, { "WFW", 3, "Wildfire Warning" }, { "WFA", 1, "Wildfire Watch" },
};
static int ev_i(const char *ev) { for (unsigned i = 0; i < sizeof events / sizeof events[0]; i++) if (!sncmp(events[i].ev, ev, 3)) return (int)i; return -1; }
const char *same_event_name(const char *ev) { int i = ev_i(ev); return i < 0 ? 0 : events[i].name; }
int same_event_level(const char *ev)
{
	int i = ev_i(ev);
	if (i >= 0) return events[i].lv;
	return ev[2] == 'W' || ev[2] == 'E' ? 2 : ev[2] == 'A' || ev[2] == 'S' ? 1 : 0;
}
const char *same_org_name(const char *o)
{
	return !sncmp(o, "WXR", 3) ? "National Weather Service" : !sncmp(o, "CIV", 3) ? "Civil authorities" :
		!sncmp(o, "EAS", 3) ? "Broadcast station" : !sncmp(o, "PEP", 3) ? "Primary Entry Point" : "";
}
int same_matches(const same_msg_t *m, const uint32_t *mine, int n)
{
	int any = 0;
	for (int k = 0; k < n; k++) {
		if (!mine[k]) continue;
		any = 1;
		uint32_t up = mine[k] / 100000, us = mine[k] / 1000 % 100, uc = mine[k] % 1000;
		for (int i = 0; i < m->nloc; i++) {
			uint32_t p = m->loc[i] / 100000, s = m->loc[i] / 1000 % 100, c = m->loc[i] % 1000;
			if (s == us && (c == 0 || c == uc) && (p == 0 || up == 0 || p == up)) return 1;
		}
	}
	return !any || m->nloc < m->nloc_sent;	// (more codes were sent than kept: it may be yours)
}
int same_modulate(const char *text, int16_t a, int16_t *out, int max)
{
	uint8_t buf[16 + HMAX]; int nb = 0;
	for (int i = 0; i < 16; i++) buf[nb++] = 0xAB;
	for (const char *p = text; *p && nb < (int)sizeof buf; p++) buf[nb++] = (uint8_t)*p;
	int n = 0; uint32_t ph = 0; int32_t clk = 0;	// phase: a 32-bit accumulator; clk: the bit clock, Q24
	for (int i = 0; i < nb; i++)
		for (int k = 0; k < 8; k++) {
			int b = buf[i] >> k & 1;
			uint32_t inc = b ? 1118481067u : 838860800u;	// 2^32 f / 8000
			do {
				if (n >= max) return n;
				int idx = (int)(ph >> 25);	// 128 steps a turn
				static const int16_t sn[32] = { 0, 3196, 6270, 9102, 11585, 13623, 15137, 16069, 16384, 16069, 15137, 13623, 11585, 9102, 6270, 3196,
					0, -3196, -6270, -9102, -11585, -13623, -15137, -16069, -16384, -16069, -15137, -13623, -11585, -9102, -6270, -3196 };
				out[n++] = (int16_t)(a * sn[idx >> 2] / 16384);
				ph += inc; clk += STEP;
			} while (clk < (1 << 24));
			clk -= 1 << 24;
		}
	return n;
}
