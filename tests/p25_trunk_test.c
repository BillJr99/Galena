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
static void patch_tests(void);	// the patch decode tests, below (the second push)

// ---- the caller's name in the low speed data: helpers (src/p25.c lsd_name_*)
static void name_reset(void) { p25.name[0] = 0; p25.lsd_n = 0; p25.lsd_duid = 0; }
static void name_feed(const uint8_t o[2]) { lsd_name_octet(o[0]); lsd_name_octet(o[1]); }
static void lsd_bits(uint8_t *bits, uint8_t a, uint8_t b)	// the two code words of an LDU
{
	for (int i = 0; i < 1728; i++) bits[i] = 0;
	for (int k = 0; k < 16; k++) {
		bits[info_air((uint16_t)(1504 + k))] = (uint8_t)(fec_lsd(a) >> (15 - k) & 1);
		bits[info_air((uint16_t)(1520 + k))] = (uint8_t)(fec_lsd(b) >> (15 - k) & 1);
	}
}
// A link-control block as the air brings it: LCF 0 (group voice), the talk group and the source.
static void lc_src(uint8_t *bits, uint16_t tg, uint32_t src)
{
	for (int i = 0; i < 1728; i++) bits[i] = 0;
	uint8_t d[12] = { 0x00, 0x00, 0x00, 0x00, (uint8_t)(tg >> 8), (uint8_t)tg,
			  (uint8_t)(src >> 16), (uint8_t)(src >> 8), (uint8_t)src };
	uint8_t hex[24] = { 0 };
	for (int i = 0; i < 12; i++) { uint8_t v = 0; for (int b = 0; b < 6; b++) { int bit = 6 * i + b; v = (uint8_t)(v << 1 | ((d[bit >> 3] >> (7 - (bit & 7))) & 1)); } hex[i] = v; }
	fec_rs(hex, 24, 12);
	for (int w = 0; w < 24; w++) {
		uint16_t v = fec_ham10(hex[w]);
		for (int b = 0; b < 10; b++) bits[lc_pos[10 * w + b]] = (uint8_t)(v >> (9 - b) & 1);
	}
}

int main(void)
{
	patch_tests();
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

	// ---- the caller's name in the low speed data (fec_lsd_name_*, p25.c lsd_name_*)
	{
		uint8_t k[2], m[12];
		fec_lsd_name_check((const uint8_t *)"N0CALL  ", k);
		check("the name check octets: N0CALL", k[0] == 0x63 && k[1] == 0xB7);
		fec_lsd_name_check((const uint8_t *)"        ", k);
		check("the name check octets: eight spaces", k[0] == 0x81 && k[1] == 0xFA);
		fec_lsd_name_message("N0CALL", m);
		check("the name message built", m[0] == 0x02 && m[1] == 0x08 && !memcmp(m + 2, "N0CALL  ", 8) && m[10] == 0x63 && m[11] == 0xB7);
		fec_lsd_name_message("", m);
		check("a blank name message", m[2] == ' ' && m[10] == 0x81 && m[11] == 0xFA);
		fec_lsd_name_message("LONGERTHAN8", m);
		check("a long name is cut at eight", !memcmp(m + 2, "LONGERTH", 8));
		fec_lsd_name_message("q\x01\x7F\xE9~ z", m);
		check("a character outside ASCII becomes '?'", !memcmp(m + 2, "q???~ z ", 8));
	}
	static const uint8_t nm[12] = { 0x02, 0x08, 'N','0','C','A','L','L',' ',' ', 0x63, 0xB7 };
	for (int at = 0; at < 12; at++) {
		name_reset();
		for (int i = 0; i < 24; i += 2) name_feed((const uint8_t[2]){ nm[(at + i) % 12], nm[(at + i + 1) % 12] });
		check("a copy entered at any octet names the caller", !strcmp(p25.name, "N0CALL"));
	}
	name_reset();
	for (int i = 0; i < 12; i += 2) name_feed((const uint8_t[2]){ nm[i], nm[i + 1] });
	check("a whole copy names the caller", !strcmp(p25.name, "N0CALL"));
	for (int i = 0; i < 20; i++) name_feed((const uint8_t[2]){ 0, 0 });
	check("zeros after a copy leave the name", !strcmp(p25.name, "N0CALL"));
	uint8_t bad[12]; memcpy(bad, nm, 12); bad[10] ^= 0x01;
	name_reset();
	for (int i = 0; i < 12; i += 2) name_feed((const uint8_t[2]){ bad[i], bad[i + 1] });
	check("a copy with a wrong check octet gives no name", p25.name[0] == 0);
	for (int i = 0; i < 12; i += 2) name_feed((const uint8_t[2]){ nm[i], nm[i + 1] });
	check("the next right copy names the caller", !strcmp(p25.name, "N0CALL"));
	uint8_t blank[12]; fec_lsd_name_message("", blank);
	name_reset();
	for (int i = 0; i < 12; i += 2) name_feed((const uint8_t[2]){ nm[i], nm[i + 1] });
	for (int i = 0; i < 12; i += 2) name_feed((const uint8_t[2]){ blank[i], blank[i + 1] });
	check("a blank name leaves the name", !strcmp(p25.name, "N0CALL"));
	name_reset();
	for (int i = 0; i < 12; i += 2) name_feed((const uint8_t[2]){ blank[i], blank[i + 1] });
	check("a blank name gives none", p25.name[0] == 0);
	name_reset();
	for (int i = 0; i < 20; i++) name_feed((const uint8_t[2]){ (uint8_t)(0x82 + i % 7), (uint8_t)(0x88 + i % 5) });
	check("the seven-octet message gives no name", p25.name[0] == 0);
	name_reset();
	name_feed((const uint8_t[2]){ nm[0], nm[1] });
	name_feed((const uint8_t[2]){ nm[2], nm[3] });
	name_feed((const uint8_t[2]){ nm[4], nm[5] });
	p25.lsd_n = 0;									// a lost LDU: the copy in hand is dropped
	for (int i = 0; i < 12; i += 2) name_feed((const uint8_t[2]){ nm[i], nm[i + 1] });
	check("a gap and a later whole copy still names the caller", !strcmp(p25.name, "N0CALL"));
	name_reset();
	uint8_t bits[1728];
	for (int i = 0; i < 12; i += 2) { lsd_bits(bits, nm[i], nm[i + 1]); lsd_name((uint8_t)(i % 4 == 0 ? 0x5 : 0xA), bits); }
	check("the two low speed data octets of each LDU name the caller", !strcmp(p25.name, "N0CALL"));
	// a lost terminator and another radio keying up on the same channel: the old name must clear
	name_reset();
	lc_init();
	uint8_t lcbits[1728];
	lc_src(lcbits, 4000, 111);
	link_data(lcbits, 1);
	check("the link control names the source", p25.src == 111);
	for (int i = 0; i < 12; i += 2) name_feed((const uint8_t[2]){ nm[i], nm[i + 1] });
	check("a call names the caller", !strcmp(p25.name, "N0CALL"));
	lc_src(lcbits, 4000, 222);
	link_data(lcbits, 1);
	check("a new caller clears the old name", p25.src == 222 && p25.name[0] == 0);
	// a block with no source (a lost terminator, a header) is not a caller: the owner stays the last
	// nonzero source, so a later new caller still clears the old name
	name_reset();
	lc_src(lcbits, 4000, 111);
	link_data(lcbits, 1);
	for (int i = 0; i < 12; i += 2) name_feed((const uint8_t[2]){ nm[i], nm[i + 1] });
	lc_src(lcbits, 4000, 0);
	link_data(lcbits, 1);
	check("a source 0 block keeps the owner", p25.src == 111);
	lc_src(lcbits, 4000, 222);
	link_data(lcbits, 1);
	check("a new caller after a source 0 block clears the old name", p25.src == 222 && p25.name[0] == 0);
	name_reset();
	lc_src(lcbits, 4000, 111);
	link_data(lcbits, 1);
	for (int i = 0; i < 12; i += 2) name_feed((const uint8_t[2]){ nm[i], nm[i + 1] });
	lc_src(lcbits, 4000, 0);
	link_data(lcbits, 1);
	lc_src(lcbits, 4000, 111);
	link_data(lcbits, 1);
	check("the same caller back after a source 0 block keeps the name", p25.src == 111 && !strcmp(p25.name, "N0CALL"));

	if (fails) { printf("p25_trunk_test: %d of %d failed\n", fails, n); return 1; }
	printf("p25_trunk_test: all %d passed\n", n);
	return 0;
}

// ---- patches (supergroups), receive only (the second push)
static void patch_tests(void)
{
	reset(); p25t.want_tg = 4000;
	block(0x00, (uint64_t)5000 << 48 | (uint64_t)4000 << 32, 0x90);	// Motorola patch add: supergroup 5000, member 4000
	check("a Motorola patch add holds the member we follow", p25t_patch_member(5000) == 4000);
	block(0x00, (uint64_t)5000 << 48 | (uint64_t)4001 << 32, 0x90);
	check("a patch member that is not the channel's talk group is not held", p25t_patch_member(5000) == 4000);
	block(0x01, (uint64_t)5000 << 48 | (uint64_t)4000 << 32, 0x90);	// Motorola patch delete
	check("a Motorola patch delete drops it", p25t_patch_member(5000) == 0);
	block(0x30, (uint64_t)0x60 << 56 | (uint64_t)5000 << 40 | (uint64_t)4000, 0xA4);	// Harris: active, a group's
	check("a Harris regroup command holds the member we follow", p25t_patch_member(5000) == 4000);
	block(0x30, (uint64_t)0x40 << 56 | (uint64_t)5000 << 40 | (uint64_t)4000, 0xA4);	// not active
	check("an inactive Harris regroup drops it", p25t_patch_member(5000) == 0);
	block(0x00, (uint64_t)5000 << 48 | (uint64_t)4000 << 32, 0x90);
	ident(0x33, 2, 146520000u, 12500u, 0);
	block(0x00, (uint64_t)4000 << 24 | (uint64_t)((2u << 12) | 0) << 40, 0);	// a grant to the member itself
	check("a grant to the member itself drops the patch", p25t_patch_member(5000) == 0);
	reset(); p25t.want_tg = 4000;
	ident(0x33, 2, 146520000u, 12500u, 0);
	block(0x00, (uint64_t)5000 << 48 | (uint64_t)4000 << 32, 0x90);
	block(0x02, (uint64_t)((2u << 12) | 0) << 40 | (uint64_t)5000 << 24 | (uint64_t)0x123456, 0x90);	// patch grant
	check("a patch grant is queued with its supergroup", p25t.g_head == 1 && p25t.g[0].tg == 5000 && p25t_patch_member(5000) == 4000);
	block(0x02, (uint64_t)0x40 << 56 | (uint64_t)((2u << 12) | 0) << 40 | (uint64_t)5000 << 24, 0x90);	// encrypted patch grant
	check("an encrypted patch grant is not queued", p25t.g_head == 1 && p25t.enc == 1);
}
