// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: DMR Tier III trunking, receive (ETSI TS 102 361-4): camp on the TSCC (the channel tuned when it is
// turned on), follow voice grants (TV / BTV / PV to us) to their payload channel and slot, back on P_CLEAR, the call's
// terminator or silence. Channels from Chan_Freq broadcasts and absolute grants (learned), else the fixed plan
// (PC page: base, first LPCN, spacing). Listening only: nothing is sent to the system.
#pragma once
#include <stdint.h>
typedef struct { uint8_t state, follow_ts, unmapped_n; uint16_t lpcn, unmapped; uint32_t tg, src, hz, alohas, grants, sys; } t3_view_t;
enum { T3_OFF, T3_HUNT, T3_CAMPED, T3_FOLLOW };
extern t3_view_t t3;
void t3_start(uint32_t tscc_hz, uint32_t my_id, uint32_t tg_only);
void t3_stop(void);
void t3_plan(uint32_t base_hz, uint16_t first, uint8_t spacing_code, int32_t rx_offset_hz);
void t3_rx(int dtype, const volatile uint8_t *b, int crc_ok, int slot);	// every control burst heard (interrupt time)
int t3_poll(uint32_t ms, int voice_active, int call_ended, uint32_t *hz, int *ts);	// 1: tune hz, slot ts (0 both)
