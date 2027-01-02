// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: DMR Tier III trunking, receive (ETSI TS 102 361-4): camp on the TSCC (the channel tuned when it is
// turned on), follow voice grants (TV / BTV / PV to us) to their payload channel and slot, back on P_CLEAR, the call's
// terminator or silence. Channels from Chan_Freq broadcasts and absolute grants (learned), else the fixed plan
// (PC page: base, first LPCN, spacing). Capacity Plus and Hytera XPT (src/capplus.h) reuse the same
// plan: their repeater n = (LSN + 1) / 2. Listening only: nothing is sent to the system.
#pragma once
#include <stdint.h>
enum { TRUNK_T3 = 0, TRUNK_CONPLUS_EXP = 1, TRUNK_CAPPLUS = 2, TRUNK_XPT = 3 };
typedef struct {
	uint8_t state, follow_ts, unmapped_n;
	uint16_t lpcn, unmapped;
	uint32_t tg, src, hz, alohas, grants, sys;
	// Connect Plus (experimental, receive only): the layout is known from two public decoders
	// (src/conplus.h), but following is a separate switch until the LCN table is filled.
	uint8_t mode, follow, cp_raw_n, cp_lcn, cp_ts;
	uint16_t cp_seen, cp_nb, cp_grants, cp_other, cp_crc_ok, cp_crc_bad;
	uint32_t cp_src, cp_grp;
	uint16_t cp_op[8];			// messages seen, by opcode low bits
	uint8_t cp_raw[16][12];			// the last 16 raw CSBK payloads, for the bench export
	// Capacity Plus / XPT (receive only): the rest channel as an LSN, the call followed, and counts.
	uint8_t cap_rest, cap_call, cap_slot, cap_free;
	uint16_t cap_calls, cap_unmapped, cap_hunts, cap_returns;
	uint8_t rep_src:2, rep_n:4;		// repeater table: 0 none, 1 zone channels, 2 the PC plan; and its count
} t3_view_t;
enum { T3_OFF, T3_HUNT, T3_CAMPED, T3_FOLLOW };
extern t3_view_t t3;
void t3_start(uint32_t tscc_hz, uint32_t my_id, uint32_t tg_only);
void t3_start_conplus(uint32_t tscc_hz, uint32_t my_id, uint32_t tg_only, int follow);
void t3_start_capplus(uint32_t hz, uint32_t my_id, uint32_t tg_only, int follow);
void t3_start_xpt(uint32_t hz, uint32_t my_id, uint32_t tg_only, int follow);
// The repeater table (place n = repeater n): the current zone's channels. hz[i] is the receive
// frequency of repeater i + 1, cc[i] its colour code. n 0 clears it. A zero hz entry is not used.
void t3_reps(const uint32_t *hz, const uint8_t *cc, int n, uint8_t def_cc);
int t3_conplus_capture(uint8_t *out, int max);	// bench export: magic, counters, then the last 16 raw payloads
void t3_stop(void);
uint32_t t3_filter_now(void);		// the engine's talk-group filter (tests: it must equal the row's before a mode starts)
int t3_learned_n(void);			// how many repeater channels learned[] holds (tests: cleared between the two mode classes)
int t3_cap_tuned_now(void);		// the repeater the CP/XPT listener thinks it is on (tests: listen mode stays put)
int t3_follow_cc(uint32_t hz, uint8_t *cc);	// F2: 1 and *cc = the followed repeater's colour code for a retune
void t3_plan(uint32_t base_hz, uint16_t first, uint8_t spacing_code, int32_t rx_offset_hz);
void t3_rx(int dtype, const volatile uint8_t *b, int crc_ok, int slot, int cc);	// every control burst heard (interrupt time)
int t3_poll(uint32_t ms, int voice_active, int call_ended, uint32_t *hz, int *ts);	// 1: tune hz, slot ts (0 both)
