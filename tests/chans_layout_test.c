// SPDX-License-Identifier: GPL-3.0-or-later
// The 40-byte channel record, pinned both ways against one shared synthetic
// vector: chans_encode of the channel below must equal VECTOR exactly, and
// chans_decode of VECTOR must give the channel back. The same bytes are
// asserted by the shared-vector case in shared/radioarea/radioarea.test.mjs
// through encodeRecord; an S4 record change must update the vector here and
// there together. No radio, no flash: encode and decode never touch either
// (the flash stubs only satisfy the link, as in chans_test.c).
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
    return fails != 0;
}
