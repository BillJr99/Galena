// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 William Mongan
// The P25 control channel (src/p25.c tsbk, p25t_hz, p25t_grant): the channel-identifier opcodes set a base,
// a spacing and the TDMA flag, a grant is queued when its channel is known, a Phase 2 (TDMA) grant counts
// phase2 and queues nothing, an encrypted or out-of-band grant is skipped, and the queue holds at most 8.
// This one drives the real tsbk() with synthetic blocks.
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "../src/p25.c"

// what p25.c needs around it (the same stand-ins tests/p25_air_test.c uses)
uint32_t board_ticks(void) { return 0; }
void voice_out(const int16_t *p) { (void)p; } int voice_room(void) { return 0; } void voice_idle_check(void) {}
void imbe_decode(int16_t *f, int16_t *p) { (void)f; (void)p; } void imbe_init(void) {}
uint32_t rf_rx_max(void) { return 740000000u; }	// as src/rf.c without Wide receive

static int fails, n;
static void check(const char *what, int ok) { n++; if (ok) printf("ok   %s\n", what); else { printf("FAIL %s\n", what); fails++; } }

// One trunking block as the air brings it: the opcode, its 64 argument bits, and the two extra bytes.
static void block(int op, uint64_t arg, int byte1)
{
	uint8_t b[12];
	b[0] = (uint8_t)op; b[1] = (uint8_t)byte1;
	for (int i = 0; i < 8; i++) b[2 + i] = (uint8_t)(arg >> (56 - 8 * i));
	tsbk(b);
}

// A channel identifier (0x33 FDMA, 0x34, 0x3D): base Hz, spacing Hz, and the channel's identifier.
static void ident(int op, int id, uint32_t base_hz, uint32_t spacing_hz, int ctype)
{
	uint64_t arg = 0;
	arg |= (uint64_t)(id & 15) << 60;				// ARG(0,4): the identifier
	arg |= (uint64_t)(ctype & 15) << 56;				// ARG(4,4): the TDMA channel type
	arg |= (uint64_t)((spacing_hz / 125u) & 0x3FF) << 32;		// ARG(22,10): spacing in 125 Hz steps
	arg |= (uint64_t)((base_hz / 5u) & 0xFFFFFFFFu) << 0;		// ARG(32,32): base in 5 Hz steps, the low 32 bits
	block(op, arg, 0);
}

static void reset(void) { memset(&p25t, 0, sizeof p25t); }

int main(void)
{
	// ---- a channel identifier sets the base, the spacing and the TDMA flag
	reset();
	ident(0x33, 3, 146520000u, 12500u, 0);
	check("a 0x33 identifier sets base, spacing and clears the TDMA flag",
	      p25t.idens == 0x0008 && p25t.base[3] == 146520000u && p25t.spacing[3] == 12500u && !(p25t.tdma & 0x0008));
	ident(0x34, 3, 146520000u, 12500u, 0);
	check("a 0x34 identifier is taken the same way", p25t.idens == 0x0008 && !(p25t.tdma & 0x0008));
	ident(0x3D, 4, 450000000u, 12500u, 0);
	check("a 0x3D identifier is taken the same way", (p25t.idens & 0x0018) == 0x0018 && p25t.base[4] == 450000000u);

	// the TDMA form: the channel type 3 or more on a 0x33 marks the identifier Phase 2
	reset();
	ident(0x33, 5, 146520000u, 12500u, 3);
	check("a 0x33 channel type 3 or more sets the TDMA flag", (p25t.tdma & 0x0020) != 0);

	// ---- a grant is queued when its channel is known
	reset();
	ident(0x33, 2, 146520000u, 12500u, 0);
	block(0x00, (uint64_t)2 << 56 | (uint64_t)4000 << 24 | (uint64_t)((2u << 12) | 0) << 40, 0);	// options, group, channel
	// the argument layout of 0x00: options 0-7, channel 8-23, talk group 24-39, source 40-63
		check("a grant with a known channel is queued with its talk group and source",
	      p25t.grants == 1 && p25t.g_head == 1 && p25t.g[0].tg == 4000 && p25t.g[0].hz == 146520000u + (2 << 12 & 0xFFF) * 12500u);
	// channel number 40 on the same identifier, so base + number * spacing is the value checked, not just the base
	reset();
	ident(0x33, 3, 146520000u, 12500u, 0);
	block(0x00, (uint64_t)4005 << 24 | (uint64_t)((3u << 12) | 40) << 40, 0);
	check("a grant on channel 40 is queued at base + 40 * spacing",
	      p25t.grants == 1 && p25t.g[0].tg == 4005 && p25t.g[0].hz == 146520000u + 40 * 12500u);
	// another spacing: the second identifier's spacing is what its grants use
	reset();
	ident(0x3D, 4, 450000000u, 25000u, 0);
	block(0x00, (uint64_t)4006 << 24 | (uint64_t)((4u << 12) | 7) << 40, 0);
	check("a grant uses the identifier's own spacing", p25t.grants == 1 && p25t.g[0].tg == 4006 && p25t.g[0].hz == 450000000u + 7 * 25000u);

	// ---- a Phase 2 grant counts phase2 and queues nothing
	reset();
	ident(0x33, 1, 146520000u, 12500u, 0);
	p25t.tdma |= 0x0002;
	block(0x00, (uint64_t)0 << 56 | (uint64_t)0 << 40 | (uint64_t)4001 << 24 | (uint64_t)((1u << 12) | 0) << 40, 0);
	check("a Phase 2 (TDMA) grant raises phase2 and queues nothing",
	      p25t.phase2 == 1 && p25t.phase2_tg == 4001 && p25t.g_head == 0);

	// ---- an encrypted and an out-of-band grant are skipped
	reset();
	ident(0x33, 2, 146520000u, 12500u, 0);
	block(0x00, (uint64_t)0x40 << 56 | (uint64_t)0 << 40 | (uint64_t)4002 << 24 | (uint64_t)((2u << 12) | 0) << 40, 0);
	check("an encrypted grant is counted, not queued", p25t.enc == 1 && p25t.g_head == 0);
	block(0x00, (uint64_t)0 << 56 | (uint64_t)0 << 40 | (uint64_t)4003 << 24 | (uint64_t)((2u << 12) | 0) << 40, 0);
	check("an in-band grant is still queued after an encrypted one", p25t.g_head == 1);
	ident(0x33, 6, 851000000u, 12500u, 0);
	block(0x00, (uint64_t)4004 << 24 | (uint64_t)((6u << 12) | 0) << 40, 0);
	check("an out-of-band grant is counted with its frequency, not queued",
	      p25t.oob == 1 && p25t.oob_hz == 851000000u && p25t.g_head == 1);

	// ---- the queue holds at most 8
	reset();
	ident(0x33, 2, 146520000u, 12500u, 0);
	for (int i = 0; i < 20; i++) block(0x00, (uint64_t)(5000 + i) << 24 | (uint64_t)((2u << 12) | 0) << 40, 0);
	check("the queue holds at most 8 grants", p25t.g_head - p25t.g_tail <= 8 && p25t.grants == 20);
	check("the queue keeps the first 8 and drops the rest", p25t.g_tail == 0 && p25t.g_head == 8 && p25t.g[0].tg == 5000 && p25t.g[7].tg == 5007);

	if (fails) { printf("p25_trunk_test: %d of %d failed\n", fails, n); return 1; }
	printf("p25_trunk_test: all %d passed\n", n);
	return 0;
}
