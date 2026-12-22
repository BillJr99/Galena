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

void rds_reset(void)
{
	memset(rds_ps, 0, sizeof rds_ps); memset(ps_buf, 0, sizeof ps_buf); memset(ps_last, 0, sizeof ps_last);
	rds_have = ps_changes = ps_dynamic = 0; ps_groups = 0;
	memset(ps_fast, 0, sizeof ps_fast); memset(ps_cand, 0, sizeof ps_cand); ps_seen = ps_ok = fast_changes = 0;
	memset(rds_rt, 0, sizeof rds_rt); memset(rt_cand, 0, sizeof rt_cand); rt_ab = rt_b = 0;
	pi = pi_cand = 0; pi_n = 0; g_have = 0; call[0] = 0; n_groups = n_clean = 0;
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
static char printable(int c) { return c >= 32 && c <= 126 ? (char)c : ' '; }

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
	if ((blk & 0x0003) > 1) return news;	// block B: clean, or one or two bits put right
	// Blocks C and D have no error flags on this chip: each piece counts only when it comes twice alike
	int type = B >> 12, ver_b = (B >> 11) & 1;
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
