// SPDX-License-Identifier: GPL-3.0-or-later
// The 40-byte channel record, pinned both ways against one shared synthetic
// vector: chans_encode of the channel below must equal VECTOR exactly, and
// chans_decode of VECTOR must give the channel back. The same bytes are
// asserted by the shared-vector case in shared/radioarea/radioarea.test.mjs
// through encodeRecord; an S4 record change must update the vector here and
// there together. No radio, no flash: encode and decode never touch either
// (the flash stubs only satisfy the link, as in chans_test.c).
//
// The other vectors distinguish digital settings from legacy tones, including
// a digital record whose byte 28 reads FF and an FM record with bit 7 set.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../src/chans.h"
#include "../src/flash.h"

uint8_t port_sect[4096];
int flash_read(uint32_t a, void *b, uint32_t n) { (void)a; (void)b; (void)n; printf("layout test reads no flash\n"); return 0; }
int flash_save(uint32_t a, const void *b, uint32_t n) { (void)a; (void)b; (void)n; printf("layout test writes no flash\n"); return 0; }

_Static_assert(CH_REC == 40, "the shared vector is one 40-byte record");

static const uint8_t VECTOR[40] = {
    0x56, 0x45, 0x43, 0x2d, 0x44, 0x4d, 0x52, 0x2d, 0x30, 0x31,
    0x00, 0x00, 0x00, 0x00, 0xa8, 0xd5, 0x21, 0x1a, 0xd0, 0x3f,
    0xae, 0x19, 0x75, 0x03, 0x27, 0x80, 0x21, 0x01, 0x11, 0x00,
    0x09, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

// A 1.7 DMR record: xt = 11 22 33 44, xb = AA BB CC DD EE, x28 = 5
// (bit 2 set, low bit 0 set), cc 5, slot 2, group call, high power.
static const uint8_t VEC17[40] = {
    0x56, 0x45, 0x43, 0x2d, 0x31, 0x37, 0x2d, 0x44, 0x4d, 0x52,
    0x00, 0x00, 0x00, 0x00, 0xa8, 0xd5, 0x21, 0x1a, 0xd0, 0x3f,
    0xae, 0x19, 0x11, 0x22, 0x33, 0x44, 0x33, 0x01, 0xb5, 0x00,
    0x09, 0x00, 0x00, 0x00, 0x02, 0xaa, 0xbb, 0xcc, 0xdd, 0xee
};

// A pre-1.7 DMR record: analog tones in 22-25, byte 28 bit 7 clear.
static const uint8_t LEGACY[40] = {
    0x4c, 0x45, 0x47, 0x41, 0x43, 0x59, 0x2d, 0x44, 0x4d, 0x52,
    0x00, 0x00, 0x00, 0x00, 0xa8, 0xd5, 0x21, 0x1a, 0xd0, 0x3f,
    0xae, 0x19, 0x75, 0x03, 0x27, 0x80, 0x31, 0x01, 0x15, 0x00,
    0x09, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

// An FM record with byte 28 bit 7 set anyway: still tones, never settings.
static const uint8_t FMGUARD[40] = {
    0x46, 0x4d, 0x2d, 0x47, 0x55, 0x41, 0x52, 0x44, 0x2d, 0x30,
    0x31, 0x00, 0x00, 0x00, 0xa8, 0xd5, 0x21, 0x1a, 0xd0, 0x3f,
    0xae, 0x19, 0x75, 0x03, 0x27, 0x80, 0x31, 0x00, 0x80, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

// A digital record with byte 28 = 0xFF: marker-shaped, but the sentinel wins.
static const uint8_t VEC17FF[40] = {
    0x56, 0x45, 0x43, 0x2d, 0x31, 0x37, 0x2d, 0x44, 0x4d, 0x52,
    0x00, 0x00, 0x00, 0x00, 0xa8, 0xd5, 0x21, 0x1a, 0xd0, 0x3f,
    0xae, 0x19, 0x11, 0x22, 0x33, 0x44, 0x33, 0x01, 0xff, 0x00,
    0x09, 0x00, 0x00, 0x00, 0x02, 0xaa, 0xbb, 0xcc, 0xdd, 0xee
};

static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } else printf("ok   %s\n", m); } while (0)

int main(void) {
    chan_t c;
    memset(&c, 0, sizeof c);
    strcpy(c.name, "VEC-DMR-01");
    c.rx = 438425000; c.tx = 430850000;
    c.rx_tone = 885; c.tx_tone = 0x8000 | 047;  // 88.5 Hz CTCSS; DCS 047 normal
    c.wide = 1; c.group = 0; c.am = 0; c.power = 2; c.skip = 0;
    c.digital = 1; c.cc = 1; c.ts = 2;
    c.sq = 0; c.tg = 9; c.rxg = 0;
    uint8_t r[40];
    chans_encode(&c, r);
    CHECK(sizeof r == sizeof VECTOR && memcmp(r, VECTOR, sizeof VECTOR) == 0, "encode matches the shared vector");
    chan_t back;
    chans_decode(VECTOR, &back);
    CHECK(strcmp(back.name, "VEC-DMR-01") == 0, "name round-trips");
    CHECK(back.rx == 438425000 && back.tx == 430850000, "frequencies round-trip");
    CHECK(back.rx_tone == 885 && back.tx_tone == (0x8000 | 047), "tones round-trip");
    CHECK(back.wide == 1 && back.group == 0 && back.am == 0, "flags round-trip");
    CHECK(back.power == 2 && back.skip == 0, "power and scan round-trip");
    CHECK(back.digital == 1 && back.cc == 1 && back.ts == 2, "digital, color code and slot round-trip");
    CHECK(back.sq == 0 && back.tg == 9 && back.rxg == 0, "squelch, talk group and list round-trip");
    // Unmarked, so no per-mode fields: the shared vector stays byte-identical.
    CHECK(back.x28 == 0, "no settings marker on a pre-1.7 record");
    CHECK(back.xt[0] == 0 && back.xt[1] == 0 && back.xt[2] == 0 && back.xt[3] == 0, "xt empty on a pre-1.7 record");
    CHECK(back.xb[0] == 0 && back.xb[1] == 0 && back.xb[2] == 0 && back.xb[3] == 0 && back.xb[4] == 0, "xb empty on a pre-1.7 record");
    // The 1.7 digital round trip, x28 low bits included.
    chan_t d17;
    memset(&d17, 0, sizeof d17);
    strcpy(d17.name, "VEC-17-DMR");
    d17.rx = 438425000; d17.tx = 430850000;
    d17.wide = 1; d17.group = 1; d17.am = 0; d17.power = 3; d17.skip = 0;
    d17.digital = 1; d17.cc = 5; d17.ts = 2;
    d17.sq = 0; d17.tg = 9; d17.rxg = 2;
    d17.xt[0] = 0x11; d17.xt[1] = 0x22; d17.xt[2] = 0x33; d17.xt[3] = 0x44;
    d17.xb[0] = 0xaa; d17.xb[1] = 0xbb; d17.xb[2] = 0xcc; d17.xb[3] = 0xdd; d17.xb[4] = 0xee;
    d17.x28 = 5; d17.settings_mode = d17.digital;
    uint8_t r17[40];
    chans_encode(&d17, r17);
    CHECK(memcmp(r17, VEC17, sizeof VEC17) == 0, "encode writes the 1.7 settings block and marker");
    CHECK((r17[28] & 0x80) != 0 && (r17[28] >> 5) == 5, "x28 low bits survive in byte 28");
    chan_t b17;
    chans_decode(VEC17, &b17);
    CHECK(b17.digital == 1 && b17.cc == 5 && b17.ts == 2, "1.7 digital, color code and slot round-trip");
    CHECK(b17.rx_tone == 0 && b17.tx_tone == 0, "1.7 record carries no tones");
    CHECK(b17.x28 == 5, "x28 round-trips with its low bits");
    CHECK(b17.xt[0] == 0x11 && b17.xt[1] == 0x22 && b17.xt[2] == 0x33 && b17.xt[3] == 0x44, "xt round-trips");
    CHECK(b17.xb[0] == 0xaa && b17.xb[1] == 0xbb && b17.xb[2] == 0xcc && b17.xb[3] == 0xdd && b17.xb[4] == 0xee, "xb round-trips");
    CHECK(b17.rxg == 2, "receive list round-trips beside the block");
    b17.digital = 3;
    chans_encode(&b17, r17);
    CHECK((r17[28] & 0x80) == 0, "changing to P25 drops the DMR settings marker");
    CHECK(memcmp(r17 + 22, (uint8_t[4]){0}, 4) == 0 && memcmp(r17 + 35, (uint8_t[5]){0}, 5) == 0,
          "changing modes does not copy the old settings");
    b17.digital = 1;
    chans_encode(&b17, r17);
    CHECK(memcmp(r17, VEC17, sizeof VEC17) == 0, "returning to the original mode preserves its settings");
    // A pre-1.7 digital record: tones in 22-25, marker clear, tones preserved.
    chan_t leg;
    chans_decode(LEGACY, &leg);
    CHECK(leg.digital == 1 && leg.cc == 5 && leg.ts == 2, "legacy digital, color code and slot");
    CHECK(leg.rx_tone == 885 && leg.tx_tone == (0x8000 | 047), "legacy digital tones preserved when unmarked");
    CHECK(leg.x28 == 0, "no settings without the marker");
    CHECK(leg.xt[0] == 0 && leg.xt[3] == 0 && leg.xb[0] == 0 && leg.xb[4] == 0, "no fields without the marker");
    uint8_t rleg[40];
    chans_encode(&leg, rleg);
    CHECK(memcmp(rleg, LEGACY, sizeof LEGACY) == 0, "legacy record re-encodes exactly");
    // The 0xFF sentinel: an erased record loads no settings despite bit 7.
    uint8_t erased[40];
    memset(erased, 0xFF, sizeof erased);
    chan_t ers;
    chans_decode(erased, &ers);
    CHECK(ers.digital == 0, "erased record is not digital");
    CHECK(ers.rx_tone == 0 && ers.tx_tone == 0, "erased tones read as 0");
    CHECK(ers.x28 == 0, "erased record loads no settings");
    CHECK(ers.xt[0] == 0 && ers.xt[3] == 0 && ers.xb[0] == 0 && ers.xb[4] == 0, "erased record loads no fields");
    // The analog tone guard: bit 7 on an FM record is ignored, never written.
    chan_t ana;
    chans_decode(FMGUARD, &ana);
    CHECK(ana.digital == 0, "guard record stays FM");
    CHECK(ana.rx_tone == 885 && ana.tx_tone == (0x8000 | 047), "analog tones survive a stray marker");
    CHECK(ana.x28 == 0 && ana.xt[0] == 0 && ana.xb[0] == 0, "FM loads no settings ever");
    uint8_t rana[40];
    chans_encode(&ana, rana);
    CHECK((rana[28] & 0x80) == 0, "encode never sets the marker on FM");
    CHECK(memcmp(rana + 22, FMGUARD + 22, 4) == 0, "analog tones round-trip through encode");
    // The digital 0xFF sentinel: bit 7 is set but the record is erased-shaped,
    // so no settings load and the bytes stay tones. The analog guard cannot
    // catch this: it needs the r[28] != 0xFF guard on a digital record.
    chan_t ff;
    chans_decode(VEC17FF, &ff);
    CHECK(ff.digital == 1 && ff.cc == 15 && ff.ts == 2, "0xFF digital mode bits read raw");
    CHECK(ff.rx_tone == 0x2211 && ff.tx_tone == 0x4433, "0xFF record keeps its bytes as tones");
    CHECK(ff.x28 == 0, "0xFF loads no settings despite bit 7");
    CHECK(ff.xt[0] == 0 && ff.xt[3] == 0 && ff.xb[0] == 0 && ff.xb[4] == 0, "0xFF loads no fields");
    uint8_t rff[40];
    chans_encode(&ff, rff);
    CHECK(rff[28] == 0x1f, "re-encode clears the sentinel to color code and slot");
    CHECK(memcmp(rff + 22, VEC17FF + 22, 4) == 0, "tone bytes survive the sentinel round trip");
    CHECK(memcmp(rff + 35, VEC17FF + 35, 5) != 0, "settings bytes are not written back");
    CHECK(ers.alias == 0, "an erased record has no P25 name switch");
    // flags bit 7: our P25 name in the low speed data, off by default
    chan_t al;
    chans_decode(VECTOR, &al);
    CHECK(al.alias == 0, "the P25 name switch is off by default");
    al.alias = 1;
    uint8_t ral[40];
    chans_encode(&al, ral);
    CHECK((ral[26] & 0x80) != 0, "the P25 name switch sets flags bit 7");
    chan_t bal;
    chans_decode(ral, &bal);
    CHECK(bal.alias == 1 && bal.wide == al.wide && bal.skip == al.skip && bal.power == al.power,
          "the P25 name switch round-trips without changing the other flags");
    return fails != 0;
}
