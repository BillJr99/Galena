// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: DMR Tier III receive (t3.h). PDU layouts from TS 102 361-4 as RadioFoundry's docs/spec/dmr-trunking.md
// gives them (MIT): grants LPCN 12 | LCN 1 | late entry 1 | emergency 1 | offset 1 | target 24 | source 24; the
// appended CdefParms block chan 12, MS TX MHz 10 + 125 Hz 13, MS RX MHz 10 + 125 Hz 13.
#include <string.h>
#include "t3.h"
#include "conplus.h"

t3_view_t t3;
static uint32_t tscc, me, tg_only, nosig, follow_ms, heard_ms;
static uint32_t p_base; static uint16_t p_first; static uint8_t p_sp; static int32_t p_off;
static struct { uint16_t ch; uint32_t hz; } learned[32]; static int nlearn;
#define EQ 8
static struct { uint8_t dt, ok, slot, b[12]; } eq[EQ];
static volatile uint32_t eq_h, eq_t;
static uint8_t mbc_op; static uint8_t mbc_hdr[12]; static int mbc_wait;
static int pend; static uint32_t pend_hz; static int pend_ts;

void t3_plan(uint32_t base, uint16_t first, uint8_t sp, int32_t off) { p_base = base; p_first = first; p_sp = sp; p_off = off; }
void t3_start(uint32_t hz, uint32_t my_id, uint32_t tg)
{
	memset(&t3, 0, sizeof t3);
	tscc = hz; me = my_id; tg_only = tg; t3.state = T3_HUNT; t3.hz = hz; nosig = 0; pend = 0; mbc_wait = 0;
	eq_t = eq_h;
}
void t3_start_conplus(uint32_t hz, uint32_t my_id, uint32_t tg, int follow)
{
	t3_start(hz, my_id, tg);			// memsets t3, so mode/follow start at 0 (TRUNK_T3)
	t3.mode = TRUNK_CONPLUS_EXP;
	t3.follow = (uint8_t)(follow ? 1 : 0);
}
void t3_stop(void) { t3.state = T3_OFF; }
void t3_rx(int dt, const volatile uint8_t *b, int ok, int slot)
{
	if (t3.state == T3_OFF || eq_h - eq_t >= EQ || !(dt == 3 || dt == 4 || dt == 5)) return;
	int i = eq_h % EQ;
	eq[i].dt = (uint8_t)dt; eq[i].ok = (uint8_t)ok; eq[i].slot = (uint8_t)slot;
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

static void pdu(int dt, const uint8_t *b, int ok)
{
	if (t3.mode == TRUNK_CONPLUS_EXP) { conplus_pdu(dt, b, ok); return; }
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
// Bench export (docs/BENCH-TESTS.md): magic, mode, follow, raw count, eight 16-bit counters,
// eight 16-bit per-opcode counts, the last grant's LCN/TS/src/grp, then the last 16 raw payloads.
int t3_conplus_capture(uint8_t *out, int max)
{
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
	while (eq_t != eq_h) { int i = eq_t % EQ; pdu(eq[i].dt, eq[i].b, eq[i].ok); eq_t++; }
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
