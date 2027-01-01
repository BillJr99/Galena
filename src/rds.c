// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: RDS groups into the station's name (programme service, 8 characters, group 0), its radio text (group 2,
// 64 characters in 2A, 32 in 2B) and its PI code. Taken out of bcast.c in 1.5 (rds.h).
#include <string.h>
#include "rds.h"

static char rds_ps[9], ps_buf[8], ps_last[8];	// the steady name: two whole passes alike (1.3)
static uint8_t rds_have, ps_changes, ps_dynamic; static uint16_t ps_groups;
static char ps_fast[9], ps_cand[4][2]; static uint8_t ps_seen, ps_ok, fast_changes;	// 1.5: the name piece by piece
static char rds_rt[65]; static uint32_t rt_cand[16]; static uint8_t rt_ab, rt_b;
static uint16_t pi, pi_cand; static uint8_t pi_n;	// the PI code (block A), once seen 3 times alike
static uint16_t g_last[3]; static uint8_t g_have;	// 1.3: the group read last (blocks B, C, D)
static char call[5];
static uint16_t n_groups, n_clean;		// 1.5: groups heard since the tune, and those with a usable block B (the FM app shows them)
// EA7JRS (Copyright (C) 2026 Manuel - EA7JRS): programme type, traffic flags, clock time, alternative frequencies,
// RadioText+ and the other networks (EON). Blocks C and D have no error flags here, so what comes in them counts only
// once the same block has come twice; PTY and the flags (block B) also want two alike
static uint8_t pty, pty_cand, tp, ta, tp_cand, ta_cand;	// pty: the type + 1, 0 not known
static uint32_t ct_prev; static uint8_t ct_new; static uint32_t ct_mjd; static uint8_t ct_h, ct_m; static int8_t ct_off;
static uint8_t af[RDS_NAF], n_af;
// The last few AF blocks C (RDS AF window): a station cycles its pairs rather than repeating one, so an AF
// is admitted once the same pair has come twice anywhere in this window, not only twice running.
#define AF_WINDOW 13	// a full list: a count with one frequency, then 12 pairs
static uint16_t af_seen[AF_WINDOW]; static uint8_t af_seen_n;
static uint8_t rtp_grp; static uint16_t rtp_c, rtp_d; static uint8_t rtp_tag[2][3];	// the RT+ group type; [type, start, length] x2
static uint16_t pi_now;			// the last PI read clean since the last retune (an AF's check)
static rds_on_t on[RDS_NON]; static uint8_t on_ta_i, on_ta_new; static uint16_t eon_c[2];

void rds_reset(void)
{
	memset(rds_ps, 0, sizeof rds_ps); memset(ps_buf, 0, sizeof ps_buf); memset(ps_last, 0, sizeof ps_last);
	rds_have = ps_changes = ps_dynamic = 0; ps_groups = 0;
	memset(ps_fast, 0, sizeof ps_fast); memset(ps_cand, 0, sizeof ps_cand); ps_seen = ps_ok = fast_changes = 0;
	memset(rds_rt, 0, sizeof rds_rt); memset(rt_cand, 0, sizeof rt_cand); rt_ab = rt_b = 0;
	pi = pi_cand = 0; pi_n = 0; g_have = 0; call[0] = 0; n_groups = n_clean = 0;
	pty = 0; pty_cand = 0; tp = ta = tp_cand = ta_cand = 0; ct_prev = 0; ct_new = 0;
	n_af = 0; af_seen_n = 0; memset(af_seen, 0, sizeof af_seen);
	rtp_grp = 0; rtp_c = rtp_d = 0; memset(rtp_tag, 0, sizeof rtp_tag); pi_now = 0;
	memset(on, 0, sizeof on); on_ta_i = 0; on_ta_new = 0; eon_c[0] = eon_c[1] = 0;
}
// An AF tried: the same station, its name and lists kept. The AF window is dropped, so a pair heard on one
// frequency cannot be completed by a single block on another.
void rds_retuned(void) { g_have = 0; pi_now = 0; rds_have = 0; af_seen_n = 0; }
uint16_t rds_pi_now(void) { return pi_now; }
// 0A's two AF codes (method A: a count code 224-249, then the frequencies; 1-204: 87.6-108.0 MHz)
static void af_add(uint8_t c) { if (c < 1 || c > 204) return; for (int i = 0; i < n_af; i++) if (af[i] == c) return; if (n_af < RDS_NAF) af[n_af++] = c; }
static rds_on_t *on_slot(uint16_t opi)
{
	for (int i = 0; i < RDS_NON; i++) if (on[i].pi == opi) return &on[i];
	for (int i = 0; i < RDS_NON; i++) if (!on[i].pi) { memset(&on[i], 0, sizeof on[i]); on[i].pi = opi; memset(on[i].ps, ' ', 8); return &on[i]; }
	return 0;
}
static char printable(int c);
static void eon(int ver_b, uint16_t B, uint16_t C, uint16_t D)
{
	if (!D || D == pi) return;
	rds_on_t *o = on_slot(D);
	if (!o) return;
	if (ver_b) {				// 14B: the other network's TA has just come on (or gone off)
		uint8_t t = (uint8_t)((B >> 3) & 1);
		if (t && !o->ta) { on_ta_i = (uint8_t)(o - on); on_ta_new = 1; }
		o->ta = t; return;
	}
	int v = B & 15;
	if (eon_c[0] != (uint16_t)(v << 12 ^ C) || eon_c[1] != D) { eon_c[0] = (uint16_t)(v << 12 ^ C); eon_c[1] = D; return; }	// twice alike
	if (v <= 3) { o->ps[v * 2] = printable(C >> 8); o->ps[v * 2 + 1] = printable(C & 0xFF); o->have |= (uint8_t)(1 << v); }
	else if (v == 4) { if (!o->af) o->af = (uint8_t)((C >> 8) >= 1 && (C >> 8) <= 204 ? C >> 8 : (C & 0xFF) >= 1 && (C & 0xFF) <= 204 ? C & 0xFF : 0); }
	else if (v >= 5 && v <= 8) { if ((C & 0xFF) >= 1 && (C & 0xFF) <= 204) { o->mapped = (uint8_t)(C & 0xFF); o->tn = (uint8_t)(C >> 8); } }
	else if (v == 13) { o->pty = (uint8_t)(C >> 11); o->ta = (uint8_t)(C & 1); }
}
static void rtplus(uint16_t B, uint16_t C, uint16_t D)
{
	if (C != rtp_c || D != rtp_d) { rtp_c = C; rtp_d = D; return; }	// twice alike
	rtp_tag[0][0] = (uint8_t)((B & 7) << 3 | C >> 13); rtp_tag[0][1] = (uint8_t)(C >> 7 & 63); rtp_tag[0][2] = (uint8_t)(C >> 1 & 63);
	rtp_tag[1][0] = (uint8_t)((C & 1) << 5 | D >> 11); rtp_tag[1][1] = (uint8_t)(D >> 5 & 63); rtp_tag[1][2] = (uint8_t)(D & 31);
}
// US stations (RBDS): the PI code gives the call letters. K: 4096-21671, W: 21672-39247, three base-26 letters
static void pi_call(uint16_t v16)
{
	unsigned v = v16;
	call[0] = 0;
	if (v >= 4096 && v <= 21671) { call[0] = 'K'; v -= 4096; }
	else if (v >= 21672 && v <= 39247) { call[0] = 'W'; v -= 21672; }
	else return;
	call[1] = (char)('A' + v / 676); call[2] = (char)('A' + v / 26 % 26); call[3] = (char)('A' + v % 26); call[4] = 0;
}
// The RDS character set (EN 50067 annex E): codes 0x80 to 0xFF are the accented letters and signs of the
// EBU Latin repertoire, not ASCII's. They were shown as spaces ("ESPA A"); now the same letter without its
// accent ("ESPANA"), which the screen's font has (EA7JRS)
static const char ebu_plain[129] =
	"aaeeiioouuNCSs!Jaaeeiioouuncsgijaac%GenopEL$<^>vo123+Inuu?/    S"
	"AAEEIIOOUURCSZDLAAEEIIOOUUrcszdlAAAOyYOOTNRCSZTdaaaowyootnrcszt ";
static char printable(int c) { c &= 0xFF; return c >= 32 && c <= 126 ? (char)c : c >= 0x80 ? ebu_plain[c - 0x80] : ' '; }

int rds_group(uint16_t blk, uint16_t A, uint16_t B, uint16_t C, uint16_t D)
{
	int news = 0;
	if (blk & 0x0010) return 0;		// 1.5: block E (the US paging that shares some RBDS stations), not a group
	// 1.3: the chip shows a group until the next one is in (87 ms later) and this runs every 10 ms: the same three
	// blocks again are the same group, not another one (GitHub #34: the name's pieces were counted twice)
	if (g_have && B == g_last[0] && C == g_last[1] && D == g_last[2]) return 0;
	g_last[0] = B; g_last[1] = C; g_last[2] = D; g_have = 1;
	if (n_groups < 65535) n_groups++;
	if ((blk & 0x0003) <= 1 && n_clean < 65535) n_clean++;
	if (++ps_groups >= 228) { ps_groups = 0; ps_changes = 0; fast_changes = 0; }	// ~20 s of groups (11.4 a second): the change counts start over
	// Block A, the PI code: clean, or 1.5: one or two bits put right (BLERA 1), as block B; 3 alike to learn it; once
	// known, a different code has to come 12 times running (a bad block once showed another station's letters)
	if (((blk >> 2) & 3) <= 1) {
		int need = pi ? 12 : 3;
		if (A == pi) pi_n = 0;
		else if (A == pi_cand) { if (pi_n < need && ++pi_n == need) { pi = A; pi_call(A); news = 1; } }
		else { pi_cand = A; pi_n = 1; }
	}
	if (((blk >> 2) & 3) <= 1) pi_now = A;
	if ((blk & 0x0003) > 1) return news;	// block B: clean, or one or two bits put right
	// Blocks C and D have no error flags on this chip: each piece counts only when it comes twice alike
	int type = B >> 12, ver_b = (B >> 11) & 1;
	{	// EA7JRS: PTY and TP in every group, TA in 0A / 0B: two alike
		uint8_t pt = (uint8_t)((B >> 5 & 31) + 1), tpv = (uint8_t)(B >> 10 & 1);
		if (pt == pty_cand && pt != pty) { pty = pt; news = 1; }
		pty_cand = pt;
		if (tpv == tp_cand && tpv != tp) { tp = tpv; news = 1; }
		tp_cand = tpv;
		if (type == 0) { uint8_t t = (uint8_t)(B >> 4 & 1); if (t == ta_cand && t != ta) { ta = t; news = 1; } ta_cand = t; }
	}
		if (type == 0 && !ver_b) {			// AF codes: the same pair twice within the window
			for (int k = 0; k < af_seen_n; k++) if (af_seen[k] == C) {
				af_add((uint8_t)(C >> 8)); af_add((uint8_t)C); break;
			}
			if (af_seen_n < AF_WINDOW) af_seen[af_seen_n++] = C;
			else { memmove(af_seen, af_seen + 1, sizeof af_seen[0] * (AF_WINDOW - 1)); af_seen[AF_WINDOW - 1] = C; }
		}
	if (type == 4 && !ver_b) {		// CT: the clock time (UTC and the local offset), taken once the next one, a minute on, agrees
		uint32_t mjd = (uint32_t)(B & 3) << 15 | C >> 1; int h = (C & 1) << 4 | D >> 12, mi = D >> 6 & 63;
		if (mjd > 58000 && mjd < 80000 && h < 24 && mi < 60) {
			uint32_t t = mjd * 1440 + (uint32_t)(h * 60 + mi);
			if (ct_prev && t == ct_prev + 1) { ct_mjd = mjd; ct_h = (uint8_t)h; ct_m = (uint8_t)mi; ct_off = (int8_t)((D & 0x20) ? -(int)(D & 31) : (int)(D & 31)); ct_new = 1; }
			ct_prev = t;
		}
		return news;
	}
	if (type == 3 && !ver_b && D == 0x4BD7) { rtp_grp = (uint8_t)(B & 31); return news; }	// RT+ (its AID): which group carries it
	if (rtp_grp && (uint8_t)(type << 1 | ver_b) == rtp_grp && type != 0 && type != 2) { rtplus(B, C, D); return news; }
	if (type == 14) { eon(ver_b, B, C, D); return news; }
	if (type == 0) {
		int seg = B & 3;
		char c1 = printable(D >> 8), c2 = printable(D & 0xFF);
		// The steady name, from whole passes: pieces 0, 1, 2, 3 in order, and the same 8 letters two passes running.
		// Stations that scroll text through the name ("KAROL G", "BBY WOW"...) change it every second or so:
		// half-old half-new names never pass, and a name that changes 3 times in 20 s counts as scrolling
		if (seg == 0) { rds_have = 1; ps_buf[0] = c1; ps_buf[1] = c2; }
		else if (rds_have == (1u << seg) - 1) { ps_buf[seg * 2] = c1; ps_buf[seg * 2 + 1] = c2; rds_have |= (uint8_t)(1 << seg); }
		else rds_have = 0;			// a piece missed: this pass doesn't count
		if (rds_have == 15) {
			rds_have = 0;
			if (!memcmp(ps_last, ps_buf, 8) && memcmp(rds_ps, ps_buf, 8)) {
				if (rds_ps[0]) { ps_changes++; if (ps_changes >= 3) ps_dynamic = 1; }
				memcpy(rds_ps, ps_buf, 8); rds_ps[8] = 0; news = 1;
			}
			memcpy(ps_last, ps_buf, 8);
		}
		// 1.5: and piece by piece, each once it has come twice alike, whatever came between: a weaker station, where a
		// whole pass with no piece missed hardly ever comes, still shows its name (it showed nothing at all)
		if ((ps_seen >> seg & 1) && ps_cand[seg][0] == c1 && ps_cand[seg][1] == c2) {
			if (!(ps_ok >> seg & 1) || ps_fast[seg * 2] != c1 || ps_fast[seg * 2 + 1] != c2) {
				if (ps_ok == 15 && ++fast_changes >= 6) ps_dynamic = 1;	// (pieces changing all the time: it scrolls)
				ps_fast[seg * 2] = c1; ps_fast[seg * 2 + 1] = c2; ps_ok |= (uint8_t)(1 << seg);
				if (ps_ok == 15) news = 1;
			}
		} else { ps_cand[seg][0] = c1; ps_cand[seg][1] = c2; ps_seen |= (uint8_t)(1 << seg); }
	} else if (type == 2) {
		// The radio text: 2A four characters a piece (blocks C and D, 64), 1.5: 2B two (block D, 32). The A/B flag
		// flips for a new text
		int seg = B & 15, ab = (B >> 4) & 1, w = ver_b ? 2 : 4;
		uint32_t v = ver_b ? D : ((uint32_t)C << 16 | D);
		if (ab != rt_ab || ver_b != rt_b) { rt_ab = (uint8_t)ab; rt_b = (uint8_t)ver_b; memset(rds_rt, 0, sizeof rds_rt); memset(rt_cand, 0, sizeof rt_cand); news = 1; }
		if (rt_cand[seg] != v) { rt_cand[seg] = v; return news; }
		rt_cand[seg] = 0;
		char ch[4] = { (char)(C >> 8), (char)C, (char)(D >> 8), (char)D };
		const char *c = ver_b ? ch + 2 : ch;
		for (int i = 0; i < w; i++) {
			int at = seg * w + i;
			char x = c[i];
			if (x == 13) { x = 0; memset(&rds_rt[at], 0, sizeof rds_rt - 1 - (unsigned)at); }	// the end of the text
			else x = printable((unsigned char)x);
			if (rds_rt[at] != x) { rds_rt[at] = x; news = 1; }
			if (!x) break;
		}
		for (int i = 0; i < seg * w; i++) if (!rds_rt[i]) rds_rt[i] = ' ';	// pieces not here yet: spaces, not the end
	}
	return news;
}
// The name shown: the steady one; else (1.5) the one put together piece by piece, also when it scrolls, unless a radio
// text carries the same song (then only the call letters show, as in 1.3)
const char *rds_name(void)
{
	if (rds_ps[0] && !ps_dynamic) return rds_ps;
	if (ps_ok == 15 && !(ps_dynamic && rds_rt[0])) return ps_fast;
	return "";
}
const char *rds_text(void) { return rds_rt; }
uint16_t rds_pi(void) { return pi; }
const char *rds_call(void) { return call; }
void rds_counts(uint16_t *groups, uint16_t *clean) { *groups = n_groups; *clean = n_clean; }

// ---- EA7JRS: what the FM app reads ----
int rds_pty(void) { return (int)pty - 1; }
int rds_tp(void) { return tp; }
int rds_ta(void) { return tp && ta; }
int rds_af(uint32_t *khz, int max) { int n = 0; for (int i = 0; i < n_af && n < max; i++) khz[n++] = 87500u + af[i] * 100u; return n; }
int rds_ct(int *y, int *mo, int *d, int *h, int *mi, int *off_halfh)	// 1 once for each clock time taken
{
	if (!ct_new) return 0;
	ct_new = 0;
	uint32_t mjd = ct_mjd;			// the date from the MJD (the RDS standard's annex G)
	int yp = (int)((mjd * 100u - 1507820u) / 36525u);
	int mp = (int)((mjd * 10000u - 149561000u - (uint32_t)(yp * 36525 / 100) * 10000u) / 306001u);
	*d = (int)mjd - 14956 - yp * 36525 / 100 - mp * 306001 / 10000;
	int k = mp == 14 || mp == 15;
	*y = 1900 + yp + k; *mo = mp - 1 - k * 12; *h = ct_h; *mi = ct_m; *off_halfh = ct_off;
	return 1;
}
int rds_rtplus(int type, char *out, int max)	// the RT+ item of that type (1 title, 4 artist) out of the radio text
{
	out[0] = 0;
	for (int t = 0; t < 2; t++) {
		if (rtp_tag[t][0] != type) continue;
		int st = rtp_tag[t][1], n = rtp_tag[t][2] + 1;
		if (st + n > 64 || n >= max) return 0;
		for (int i = 0; i < n; i++) { char c = rds_rt[st + i]; if (!c) return 0; out[i] = c; }
		while (n && out[n - 1] == ' ') n--;
		out[n] = 0;
		return n > 0;
	}
	return 0;
}
const rds_on_t *rds_on(int i) { return i >= 0 && i < RDS_NON && on[i].pi && on[i].have == 15 ? &on[i] : 0; }
int rds_on_traffic(void) { if (!on_ta_new) return -1; on_ta_new = 0; return on_ta_i; }	// an other network's traffic just came on: which (-1 none)
