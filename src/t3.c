// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: DMR Tier III receive (t3.h). PDU layouts from TS 102 361-4 as RadioFoundry's docs/spec/dmr-trunking.md
// gives them (MIT): grants LPCN 12 | LCN 1 | late entry 1 | emergency 1 | offset 1 | target 24 | source 24; the
// appended CdefParms block chan 12, MS TX MHz 10 + 125 Hz 13, MS RX MHz 10 + 125 Hz 13.
#include <string.h>
#include "t3.h"
#include "conplus.h"
#include "capplus.h"
#include "dvmem.h"

t3_view_t t3;
static uint32_t tscc, me, tg_only, nosig, follow_ms, heard_ms;
static uint32_t p_base; static uint16_t p_first; static uint8_t p_sp; static int32_t p_off;
static struct { uint16_t ch; uint32_t hz; } learned[32]; static int nlearn;
#define EQ 8
// the colour code rides in the high bits of slot: slot is 0-2, cc 0-15
static struct { uint8_t dt, ok, slot, b[12]; } eq[EQ];
static volatile uint32_t eq_h, eq_t;
static uint8_t mbc_op; static uint8_t mbc_hdr[12]; static int mbc_wait;
static int pend; static uint32_t pend_hz; static int pend_ts;

void t3_plan(uint32_t base, uint16_t first, uint8_t sp, int32_t off) { p_base = base; p_first = first; p_sp = sp; p_off = off; }
// M1: learned[] is shared by every trunking engine. It holds Capacity Plus / XPT repeaters
// for those modes and learned Tier III / Con+ channels for the others; switching between the
// two classes must clear it, or a later Tier III grant maps channels 1..8 onto CP repeaters.
static int trunk_cp_mode(int mode) { return mode == TRUNK_CAPPLUS || mode == TRUNK_XPT; }
static void t3_begin(uint32_t hz, uint32_t my_id, uint32_t tg, int mode)
{
	// Entering a non-CP mode from CP/XPT clears the repeater table. Entering CP/XPT needs no
	// clear: t3_reps() has just loaded its fresh table before this call.
	if (!trunk_cp_mode(mode) && trunk_cp_mode(t3.mode)) nlearn = 0;
	memset(&t3, 0, sizeof t3);
	tscc = hz; me = my_id; tg_only = tg; t3.state = T3_HUNT; t3.hz = hz; nosig = 0; pend = 0; mbc_wait = 0;
	eq_t = eq_h;
	t3.mode = (uint8_t)mode;
}
void t3_start(uint32_t hz, uint32_t my_id, uint32_t tg) { t3_begin(hz, my_id, tg, TRUNK_T3); }
void t3_start_conplus(uint32_t hz, uint32_t my_id, uint32_t tg, int follow)
{
	t3_begin(hz, my_id, tg, TRUNK_CONPLUS_EXP);
	t3.follow = (uint8_t)(follow ? 1 : 0);
}
void t3_stop(void) { t3.state = T3_OFF; }
uint32_t t3_filter_now(void) { return tg_only; }
int t3_learned_n(void) { return nlearn; }
void t3_rx(int dt, const volatile uint8_t *b, int ok, int slot, int cc)
{
	if (t3.state == T3_OFF || eq_h - eq_t >= EQ || !(dt == 3 || dt == 4 || dt == 5)) return;
	int i = eq_h % EQ;
	eq[i].dt = (uint8_t)dt; eq[i].ok = (uint8_t)ok; eq[i].slot = (uint8_t)(slot | (cc << 3));
	for (int k = 0; k < 12; k++) eq[i].b[k] = b[k];
	eq_h++;
}
static uint16_t crc16(const uint8_t *p, int n)
{
	uint16_t c = 0;
	for (int i = 0; i < n; i++) { c ^= (uint16_t)(p[i] << 8); for (int k = 0; k < 8; k++) c = c & 0x8000 ? (uint16_t)((c << 1) ^ 0x1021) : (uint16_t)(c << 1); }
	return (uint16_t)~c;
}
static void learn(uint16_t ch, uint32_t hz)
{
	if (!ch || hz < 30000000u) return;
	for (int i = 0; i < nlearn; i++) if (learned[i].ch == ch) { learned[i].hz = hz; return; }
	if (nlearn == 32) { memmove(learned, learned + 1, sizeof learned[0] * 31); nlearn--; }
	learned[nlearn].ch = ch; learned[nlearn].hz = hz; nlearn++;
}
static uint32_t lookup(uint16_t ch)
{
	for (int i = 0; i < nlearn; i++) if (learned[i].ch == ch) return learned[i].hz;
	static const uint16_t sp_hz10[8] = { 500, 625, 1000, 1250, 1500, 2000, 2500, 3000 };	// 10 Hz
	if (p_base && ch >= p_first) return (uint32_t)((int32_t)(p_base + (uint32_t)(ch - p_first) * sp_hz10[p_sp & 7] * 10u) + p_off);
	return 0;
}
static uint32_t bits(const uint8_t *b, int from, int n) { uint32_t v = 0; for (int i = 0; i < n; i++) v = v << 1 | ((b[(from + i) >> 3] >> (7 - ((from + i) & 7))) & 1); return v; }
static void grant(int op, const uint8_t *b, uint32_t hz_abs)
{
	uint16_t lpcn = (uint16_t)bits(b, 16, 12); int lcn = (int)bits(b, 28, 1);
	uint32_t dst = bits(b, 32, 24), src = bits(b, 56, 24);
	int group = op == 0x31 || op == 0x32;
	t3.grants++;
	if (!(op == 0x30 || group)) return;		// voice grants only
	if (!group && dst != me) return;		// someone else's private call
	if (group && tg_only && dst != tg_only) return;
	uint32_t hz = hz_abs ? hz_abs : lookup(lpcn);
	if (!hz) { t3.unmapped = lpcn; t3.unmapped_n++; return; }
	if (t3.state == T3_FOLLOW) return;
	t3.lpcn = lpcn; t3.tg = dst; t3.src = src; t3.follow_ts = (uint8_t)(lcn + 1);
	pend = 1; pend_hz = hz; pend_ts = lcn + 1;
}
// Connect Plus (experimental, receive only): FID 0x06 control blocks. The layout is the two-source
// fact set in conplus.h. Following stays off unless t3.follow is set (the LCN table must be filled).
static void bump(uint16_t *v) { if (*v < 0xFFFF) (*v)++; }	// saturating: a live control channel runs long
static void conplus_pdu(int dt, const uint8_t *b, int ok)
{
	if (dt != 3) return;					// Con+ control is CSBK (dtype 3); MBC/data are not used
	if (b[1] != CONPLUS_FID) return;
	int op = b[0] & 0x3F;
	if (ok) bump(&t3.cp_crc_ok); else bump(&t3.cp_crc_bad);	// the FID 0x06 mask is unconfirmed: count both
	bump(&t3.cp_seen);
	memcpy(t3.cp_raw[t3.cp_raw_n], b, 12);
	t3.cp_raw_n = (uint8_t)((t3.cp_raw_n + 1) % 16);
	if (!ok) return;					// a bad CRC never camps, counts an opcode or follows
	bump(&t3.cp_op[op & 7]);
	// Camp on the neighbour list (design 4.2); any good block while camped resets the silence timer.
	if (t3.state == T3_HUNT) { if (op == CONPLUS_CSBKO_NEIGHBOUR) { t3.state = T3_CAMPED; nosig = 0; } }
	else if (t3.state == T3_CAMPED) nosig = 0;
	if (op == CONPLUS_CSBKO_NEIGHBOUR) { bump(&t3.cp_nb); conplus_neighbour_t nb; (void)conplus_parse_neighbour(b, &nb); return; }
	if (op != CONPLUS_CSBKO_GRANT) { bump(&t3.cp_other); return; }
	bump(&t3.cp_grants);
	conplus_grant_t g; conplus_parse_grant(b, &g);
	t3.cp_src = g.src; t3.cp_grp = g.grp; t3.cp_lcn = g.lcn; t3.cp_ts = g.ts;
	if (!t3.follow) return;					// listen only: count, never retune
	if (g.opt == 3) return;					// a private call: do not follow, as Tier III does
	uint32_t hz = lookup(g.lcn);					// the user's channel table (learned, then the PC plan)
	if (!hz) { t3.unmapped = g.lcn; t3.unmapped_n++; return; }
	if (tg_only && g.grp != tg_only) return;
	if (t3.state == T3_FOLLOW) return;
	t3.lpcn = g.lcn; t3.tg = g.grp; t3.src = g.src; t3.follow_ts = (uint8_t)(g.ts + 1);
	pend = 1; pend_hz = hz; pend_ts = g.ts + 1;
}

// ---- Capacity Plus / Hytera XPT (receive only) ----
// The layouts are the facts in capplus.h. A site has no control channel: an idle radio waits on a
// rest channel, a call starts there, and the rest moves. The engine reads the control blocks (the
// neighbour / preamble / site status CSBKs and the XPT status), follows the rest channel, follows a
// listed call that passes the talkgroup filter, and goes back to the rest on the call's end. It never
// reads a voice LC, so an embedded LC (5 check bits) can never start a follow. The repeater table is
// the current zone's channels, the PC plan their fallback.
static uint8_t cap_tuned, cap_hunt;
int t3_cap_tuned_now(void) { return cap_tuned; }
static uint32_t cap_now, cap_end_ms, cap_tuned_ms;
// b0 retuned, b1 the followed call's group, b2 the left call's group, b3-7 the left call's LSN
static uint8_t cap_flags;
static int cap_pend_call;
// The status assembler runs in the shared digital voice RAM (dvmem.h): 128 B that DMR trunking does
// not need beside it. The engine's persistent state stays in its own bytes.
typedef struct { uint8_t open, len, rest; uint32_t ms; uint8_t d[CAP_SEG_MAX]; } cap_seg_t;
#define cap_seg ((cap_seg_t *)dvmem)
// The repeater table: the current zone's channels (place n = repeater n) are learned into the
// existing learned[] table, so rep_hz(n) = lookup(n); the PC plan is the fallback. The default
// colour code is the channel trunking started on, for a plan repeater beyond the zone.
static uint8_t rep_cc_tab[CAP_REP_MAX]; static uint8_t rep_def_cc;	// low nibble the code, high nibble the count
static uint32_t cap_left_ms;
#define REP_N_TAB (rep_def_cc >> 4)
#define CAP_RETUNED (cap_flags & 1u)
#define CAP_CALL_GROUP ((cap_flags >> 1) & 1u)
#define CAP_LEFT_GROUP ((cap_flags >> 2) & 1u)
#define CAP_LEFT_LSN ((cap_flags >> 3) & 31u)
static uint8_t lsn_rep(uint8_t lsn) { return (uint8_t)((lsn + 1) / 2); }
static uint8_t lsn_slot(uint8_t lsn) { return (uint8_t)((lsn & 1u) ? 1 : 2); }
static uint8_t rest_lsn(uint8_t rep) { return (uint8_t)(2u * rep - 1u); }
static uint32_t rep_hz(uint8_t rep) { return lookup(rep); }
static uint8_t rep_cc(uint8_t rep) { return (rep >= 1 && rep <= REP_N_TAB) ? rep_cc_tab[rep - 1] : (uint8_t)(rep_def_cc & 0x0F); }
static uint8_t rep_of_hz(uint32_t hz)
{
	for (int i = 0; i < nlearn; i++) if (learned[i].hz == hz) return (uint8_t)learned[i].ch;
	for (uint8_t r = 1; r <= CAP_REP_MAX; r++) if (lookup(r) == hz) return r;
	return 0;
}
int t3_follow_cc(uint32_t hz, uint8_t *cc)
{
	if (t3.mode != TRUNK_CAPPLUS && t3.mode != TRUNK_XPT) return 0;
	uint8_t r = rep_of_hz(hz);
	*cc = rep_cc(r);
	return 1;
}
void t3_reps(const uint32_t *hz, const uint8_t *cc, int n, uint8_t def_cc)
{
	nlearn = 0;					// the repeater table owns learned[] for this mode
	uint8_t cnt = 0;
	if (hz && cc) for (int i = 0; i < n && cnt < CAP_REP_MAX; i++) {
		if (!hz[i]) continue;
		learn((uint16_t)(cnt + 1), hz[i]);
		rep_cc_tab[cnt] = cc[i]; cnt++;
	}
	rep_def_cc = (uint8_t)((def_cc & 0x0F) | (cnt << 4));
	t3.rep_n = cnt;
}
static int cap_wants(uint32_t dst, int group)
{
	if (group) return tg_only == 0 || dst == tg_only;
	return me != 0 && dst == (me & 0xFFFFu);	// a private call to us, as Tier III does (CP IDs are 16 bits)
}
static void cap_raw_add(const uint8_t *b)
{
	memcpy(t3.cp_raw[t3.cp_raw_n], b, 12);
	t3.cp_raw_n = (uint8_t)((t3.cp_raw_n + 1) % 16);
}
// A rest channel announcement: note it, and follow it unless a call is playing or listen mode is on
static void cap_rest_seen(uint8_t lsn)
{
	if (lsn == 0 || lsn > CAP_LSN_MAX) return;
	t3.cap_rest = lsn; t3.cap_free = lsn_rep(lsn);
	nosig = 0;
	uint32_t hz = rep_hz(lsn_rep(lsn));
	if (!hz) { t3.unmapped = lsn_rep(lsn); bump(&t3.cap_unmapped); return; }
	if (!t3.follow || t3.state == T3_FOLLOW) return;
	t3.state = T3_CAMPED;
	cap_tuned = lsn_rep(lsn);
	if (t3.hz != hz) { pend = 1; cap_pend_call = 0; pend_hz = hz; pend_ts = 0; }
}
// Follow a listed call (a group through the talkgroup filter, or a private call to us)
static void cap_follow(uint8_t lsn, uint32_t dst, uint32_t src, int group)
{
	uint8_t rep = lsn_rep(lsn);
	uint32_t hz = rep_hz(rep);
	if (!hz) { t3.unmapped = rep; bump(&t3.cap_unmapped); return; }
	t3.cap_call = lsn; t3.cap_slot = lsn_slot(lsn);
	cap_flags = (uint8_t)((cap_flags & ~2u) | (group ? 2u : 0u));
	t3.tg = dst; t3.src = src; t3.lpcn = rep;
	cap_end_ms = 0;
	bump(&t3.cap_calls);
	if (!t3.follow || t3.state == T3_FOLLOW) return;
	cap_tuned = rep;
	pend = 1; cap_pend_call = 1; pend_hz = hz; pend_ts = lsn_slot(lsn);
}
static void cap_late_entry(const cap_activity_t *a)
{
	if (t3.state == T3_FOLLOW) return;
	for (uint8_t i = 0; i < CAP_LSN_MAX; i++) {
		if (a->voice & (1u << i)) {
			uint32_t dst = a->dst[i];
			if ((uint8_t)(i + 1) == CAP_LEFT_LSN && dst == t3.tg && CAP_LEFT_GROUP == 1 &&
			    cap_now - cap_left_ms < CAP_REGRANT_MS) continue;
			if (cap_wants(dst, 1)) { cap_follow((uint8_t)(i + 1), dst, 0, 1); return; }
		}
		if (a->radio & (1u << i)) {
			uint32_t dst = a->rid[i];
			if ((uint8_t)(i + 1) == CAP_LEFT_LSN && dst == t3.tg && CAP_LEFT_GROUP == 0 &&
			    cap_now - cap_left_ms < CAP_REGRANT_MS) continue;
			if (cap_wants(dst, 0)) { cap_follow((uint8_t)(i + 1), dst, 0, 0); return; }
		}
	}
}
static void cap_site_status(const cap_csbk_t *c)
{
	if (dvmem_owner != DV_CAPPLUS) { dvmem_owner = DV_CAPPLUS; cap_seg[0].open = cap_seg[1].open = 0; }
	uint8_t i = c->seg_index;
	if (c->part & 2u) { cap_seg[i].len = 0; cap_seg[i].rest = c->rest; cap_seg[i].open = 1; cap_seg[i].ms = cap_now; }
	else if (cap_seg[i].open && (cap_seg[i].rest != c->rest || cap_now - cap_seg[i].ms > CAP_STATUS_GAP_MS)) cap_seg[i].open = 0;
	cap_activity_t a; int ready = 0;
	if (cap_seg[i].open && cap_seg[i].len + CAP_SEG_OCTETS <= CAP_SEG_MAX) {
		memcpy(&cap_seg[i].d[cap_seg[i].len], c->data, CAP_SEG_OCTETS);
		cap_seg[i].len = (uint8_t)(cap_seg[i].len + CAP_SEG_OCTETS);
		cap_seg[i].ms = cap_now;
		if (c->part & 1u) { cap_seg[i].open = 0; ready = cap_activity(cap_seg[i].d, cap_seg[i].len, &a); }
	} else cap_seg[i].open = 0;
	cap_rest_seen(c->rest);				// may retune: the status is read before the call
	if (ready) cap_late_entry(&a);
}
static void xpt_status_seen(const xpt_status_t *st)
{
	if (st->free) cap_rest_seen(rest_lsn(st->free));
	else if (t3.state != T3_FOLLOW && cap_tuned) cap_rest_seen(rest_lsn(cap_tuned));
	if (t3.state == T3_FOLLOW) return;
	for (uint8_t i = 0; i < XPT_BANK; i++) {
		uint8_t n = (uint8_t)(st->bank * XPT_BANK + i);
		if (n >= CAP_LSN_MAX) break;
		if (st->state[i] == XPT_SLOT_GROUP && st->id[i] != 0 && cap_wants(st->id[i], 1)) {
			cap_follow((uint8_t)(n + 1), st->id[i], 0, 1);
			return;
		}
	}
}
static void cap_pdu(int dt, const uint8_t *b, int ok, int cc)
{
	if (dt != 3) return;				// CSBK only; MBC and data are not used
	if (!cap_tuned) return;				// no repeater tuned yet: nothing to judge
	if ((uint8_t)cc != rep_cc(cap_tuned)) return;	// a burst of another colour code never moves us
	if (CAP_RETUNED && cap_now - cap_tuned_ms < CAP_SETTLE_MS) return;
	if (t3.mode == TRUNK_XPT) {
		if (b[1] != XPT_FID) return;
		if (ok) bump(&t3.cp_crc_ok); else bump(&t3.cp_crc_bad);
		bump(&t3.cp_seen); cap_raw_add(b);
		if (!ok) return;
		xpt_status_t st;
		if (xpt_status(b, &st)) xpt_status_seen(&st); else bump(&t3.cp_other);
		return;
	}
	cap_csbk_t c;
	if (!cap_csbk_parse(b, &c)) return;
	if (ok) bump(&t3.cp_crc_ok); else bump(&t3.cp_crc_bad);
	bump(&t3.cp_seen); cap_raw_add(b);
	if (!ok) return;				// a bad CRC never camps, counts or follows
	switch (c.op) {
	case CAP_CSBKO_NEIGHBORS: bump(&t3.cp_nb); cap_rest_seen(c.rest); break;
	case CAP_CSBKO_PREAMBLE: cap_rest_seen(c.rest); break;
	case CAP_CSBKO_SITE_STATUS: cap_site_status(&c); break;
	default: bump(&t3.cp_other); break;
	}
}
static void cap_begin(uint32_t hz)
{
	t3.cap_rest = 0; t3.cap_call = 0; t3.cap_slot = 0; t3.cap_free = 0;
	cap_tuned = rep_of_hz(hz); cap_hunt = cap_tuned; cap_now = 0; cap_end_ms = 0; cap_tuned_ms = 0;
	pend = 0; cap_pend_call = 0; pend_hz = 0; pend_ts = 0;
	cap_left_ms = 0; cap_flags = 0;
	if (dvmem_owner != DV_CAPPLUS) dvmem_owner = DV_CAPPLUS;
	cap_seg[0].open = cap_seg[1].open = 0;
	nosig = 0;
	t3.state = cap_tuned ? T3_CAMPED : T3_HUNT;
	t3.rep_n = REP_N_TAB;
	t3.rep_src = REP_N_TAB ? 1 : (p_base ? 2 : 0);
}
void t3_start_capplus(uint32_t hz, uint32_t my_id, uint32_t tg, int follow)
{
	t3_begin(hz, my_id, tg, TRUNK_CAPPLUS);
	t3.follow = (uint8_t)(follow ? 1 : 0);
	cap_begin(hz);
}
void t3_start_xpt(uint32_t hz, uint32_t my_id, uint32_t tg, int follow)
{
	t3_begin(hz, my_id, tg, TRUNK_XPT);
	t3.follow = (uint8_t)(follow ? 1 : 0);
	cap_begin(hz);
}
static int cap_poll(uint32_t ms, int voice, int ended, uint32_t *hz, int *ts)
{
	if (pend) {
		pend = 0; t3.hz = pend_hz; cap_tuned_ms = cap_now; cap_flags |= 1u;
		if (cap_pend_call) {
			t3.state = T3_FOLLOW; follow_ms = 0; heard_ms = 0; cap_end_ms = 0;
		} else { t3.state = T3_CAMPED; nosig = 0; }
		*hz = pend_hz; *ts = pend_ts; return 1;
	}
	if (t3.state == T3_FOLLOW) {
		follow_ms += ms;
		if (voice) { heard_ms = 0; cap_end_ms = 0; } else heard_ms += ms;
		if (ended && cap_end_ms == 0) cap_end_ms = cap_now;
		if ((cap_end_ms && cap_now - cap_end_ms > CAP_HANG_MS) ||
		    (!cap_end_ms && heard_ms > CAP_GAP_MS) || follow_ms > CAP_CALL_MAX_MS) {
			cap_left_ms = cap_now;
			cap_flags = (uint8_t)((cap_flags & 3u) | (CAP_CALL_GROUP ? 4u : 0u) | ((t3.cap_call & 31u) << 3));
			t3.cap_call = 0;
			t3.state = T3_CAMPED; nosig = 0; mbc_wait = 0;
			bump(&t3.cap_returns);
			uint32_t rh = t3.cap_rest ? rep_hz(lsn_rep(t3.cap_rest)) : 0;
			if (rh && rh != t3.hz) { t3.hz = rh; *hz = rh; *ts = 0; return 1; }
			if (rh) return 0;
			t3.state = T3_HUNT; cap_hunt = cap_tuned;
		}
		return 0;
	}
	nosig += ms;
	if (t3.state == T3_CAMPED) {
		if (nosig > (t3.mode == TRUNK_XPT ? CAP_XPT_NOSIG_MS : CAP_NOSIG_MS)) { t3.state = T3_HUNT; cap_hunt = cap_tuned; bump(&t3.cap_hunts); }
	} else if (t3.state == T3_HUNT) {
		if (!t3.follow) {			// M2: listen mode stays on the tuned repeater; hunting would make cap_pdu()
			// judge the colour code of another repeater and drop good blocks. Its code is used.
			cap_tuned = rep_of_hz(t3.hz); cap_hunt = cap_tuned; nosig = 0;
		} else if (cap_tuned == 0 || nosig > CAP_DWELL_MS) {
			uint8_t r = cap_hunt;
			for (uint8_t k = 0; k < CAP_REP_MAX; k++) { r = (uint8_t)(r % CAP_REP_MAX + 1); if (rep_hz(r)) break; }
			cap_hunt = r; cap_tuned = r; nosig = 0; cap_tuned_ms = cap_now; cap_flags |= 1u;
			uint32_t hz2 = rep_hz(r);
			if (t3.follow && hz2 && hz2 != t3.hz) { t3.hz = hz2; *hz = hz2; *ts = 0; return 1; }
		}
	}
	return 0;
}

static void pdu(int dt, const uint8_t *b, int ok, int cc)
{
	if (t3.mode == TRUNK_CONPLUS_EXP) { conplus_pdu(dt, b, ok); return; }
	if (t3.mode == TRUNK_CAPPLUS || t3.mode == TRUNK_XPT) { cap_pdu(dt, b, ok, cc); return; }
	if (dt == 5) {					// MBC continuation: the CdefParms block after a grant or a Chan_Freq
		if (!mbc_wait) return;
		mbc_wait = 0;
		uint16_t c = crc16(b, 10);
		if (b[10] != (uint8_t)(c >> 8) || b[11] != (uint8_t)c) return;
		int o = 16;				// LB, PF, opcode; then 8 bits (C_BCAST) or reserved 4 + the payload CC 4 (grants)
		if (bits(b, o, 4) != 0) return;		// CdefType 0 only
		o += 6;
		uint16_t ch = (uint16_t)bits(b, o, 12); o += 12;
		o += 23;				// the MS transmit frequency
		uint32_t rx = bits(b, o, 10) * 1000000u + bits(b, o + 10, 13) * 125u;
		learn(ch, rx);
		if (mbc_op >= 0x30 && mbc_op <= 0x34) grant(mbc_op, mbc_hdr, rx);
		return;
	}
	if (!ok || b[1] != 0) return;			// standard FID only, good CRC
	int op = b[0] & 0x3F;
	if (dt == 4) {					// MBC header: wait for its block
		mbc_op = (uint8_t)op; memcpy(mbc_hdr, b, 12); mbc_wait = 1;
		return;
	}
	if (op == 0x19) {				// C_ALOHA: this is the TSCC
		t3.alohas++;
		t3.sys = bits(b, 40, 16);		// C_SYScode
		if (t3.state == T3_HUNT) t3.state = T3_CAMPED;
		if (t3.state == T3_CAMPED) nosig = 0;
		return;
	}
	if (op >= 0x30 && op <= 0x34) { if (t3.state == T3_CAMPED) { nosig = 0; grant(op, b, 0); } return; }
	if (op == 0x2E) {			// P_CLEAR: back to the TSCC; a grant queued with it is dropped
		if (t3.state == T3_FOLLOW) { follow_ms = 99999; return; }
		if (t3.state == T3_CAMPED) { pend = 0; return; }
	}
	if (t3.state == T3_CAMPED) nosig = 0;
}
// Bench export (docs/BENCH-TESTS.md). Con+ (GTC1): magic, mode, follow, raw count, six 16-bit
// counters, eight per-opcode counts, the last grant's LCN/TS/src/grp, then 16 raw payloads.
// Capacity Plus / XPT (GTC2): magic, mode, follow, raw count, six counters, the rest/call LSN,
// slot, rest repeater, talkgroup, source, then 16 raw payloads.
int t3_conplus_capture(uint8_t *out, int max)
{
	if (t3.mode == TRUNK_CAPPLUS || t3.mode == TRUNK_XPT) {
		if (max < 32 + 16 * 12) return 0;
		memset(out, 0, 32);
		memcpy(out, "GTC2", 4);
		out[4] = t3.mode; out[5] = t3.follow; out[6] = t3.cp_raw_n;
		uint16_t c[6] = { t3.cp_seen, t3.cap_calls, t3.cap_unmapped, t3.cap_hunts, t3.cap_returns, t3.cp_nb };
		for (int i = 0; i < 6; i++) { out[8 + i * 2] = (uint8_t)c[i]; out[9 + i * 2] = (uint8_t)(c[i] >> 8); }
		out[20] = t3.cap_rest; out[21] = t3.cap_call; out[22] = t3.cap_slot; out[23] = t3.cap_free;
		memcpy(out + 24, &t3.tg, 4); memcpy(out + 28, &t3.src, 4);
		memcpy(out + 32, t3.cp_raw, 16 * 12);
		return 32 + 16 * 12;
	}
	if (max < 50 + 16 * 12) return 0;
	memset(out, 0, 50);
	memcpy(out, "GTC1", 4);
	out[4] = t3.mode; out[5] = t3.follow; out[6] = t3.cp_raw_n;
	uint16_t c[6] = { t3.cp_seen, t3.cp_nb, t3.cp_grants, t3.cp_other, t3.cp_crc_ok, t3.cp_crc_bad };
	for (int i = 0; i < 6; i++) { out[8 + i * 2] = (uint8_t)c[i]; out[9 + i * 2] = (uint8_t)(c[i] >> 8); }
	for (int i = 0; i < 8; i++) { out[20 + i * 2] = (uint8_t)t3.cp_op[i]; out[21 + i * 2] = (uint8_t)(t3.cp_op[i] >> 8); }
	out[36] = t3.cp_lcn; out[37] = t3.cp_ts;
	memcpy(out + 38, &t3.cp_src, 4); memcpy(out + 42, &t3.cp_grp, 4);
	memcpy(out + 50, t3.cp_raw, 16 * 12);
	return 50 + 16 * 12;
}

int t3_poll(uint32_t ms, int voice, int ended, uint32_t *hz, int *ts)
{
	if (t3.state == T3_OFF) return 0;
	int cp = t3.mode == TRUNK_CAPPLUS || t3.mode == TRUNK_XPT;
	if (cp) cap_now += ms;				// the clock the burst times are judged against
	while (eq_t != eq_h) { int i = eq_t % EQ; pdu(eq[i].dt, eq[i].b, eq[i].ok, eq[i].slot >> 3); eq_t++; }
	if (cp) return cap_poll(ms, voice, ended, hz, ts);
	if (t3.state == T3_FOLLOW) {
		follow_ms += ms;
		if (voice) { heard_ms = 0; } else heard_ms += ms;
		if (ended || follow_ms > 99000 || heard_ms > (follow_ms > 1500 ? 1000u : 2500u)) {
			t3.state = T3_CAMPED; nosig = 0; t3.hz = tscc; pend = 0; mbc_wait = 0;
			*hz = tscc; *ts = 0; return 1;
		}
		return 0;
	}
	if (pend) {
		pend = 0; t3.state = T3_FOLLOW; follow_ms = 0; heard_ms = 0; t3.hz = pend_hz;
		*hz = pend_hz; *ts = pend_ts; return 1;
	}
	nosig += ms;
	if (t3.state == T3_CAMPED && nosig > 5000) t3.state = T3_HUNT;	// T_Nosig: the TSCC went quiet
	return 0;
}
