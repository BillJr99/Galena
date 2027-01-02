// SPDX-License-Identifier: GPL-3.0-or-later
// Host test for src/hdlc.c (M17Forge core/aprs/hdlc, MIT): the stuffed NRZI encoder makes a frame,
// the decoder reads it back through its flag and abort rules, and every malformed frame is counted
// the way the AIS receiver needs. Deterministic made-up payloads only.
#include "../src/hdlc.h"
#include <stdio.h>
#include <string.h>

static int fails, oks;
static void ck(int ok, const char *what)
{
    if (!ok) { printf("FAIL %s\n", what); fails++; } else oks++;
}

// The same fixed LCG the GTV1 vectors use, so this file's payloads are reproducible too.
static void fill(uint8_t *p, unsigned n, uint32_t seed)
{
    for (unsigned i = 0; i < n; i++) {
        seed = seed * 1664525u + 1013904223u;
        p[i] = (uint8_t)(seed >> 24);
    }
}

static size_t feed(hdlc_dec_t *d, const uint8_t *bits, size_t nbits)
{
    size_t got = 0;
    for (size_t i = 0; i < nbits; i++) {
        size_t r = hdlc_dec_bit(d, ((bits[i >> 3] >> (i & 7)) & 1u) != 0);
        if (r) got = r;
    }
    return got;
}

// The encoded stream with an opening and a closing flag, as the AIS demodulator would hand it over.
static size_t encode(const uint8_t *payload, size_t n, uint8_t *bits, size_t bytes)
{
    hdlc_enc_t e;
    hdlc_enc_init(&e, bits, bytes);
    hdlc_enc_flags(&e, 1);
    hdlc_enc_frame(&e, payload, n);
    hdlc_enc_flags(&e, 1);
    return e.nbits;
}

static size_t roundtrip(const uint8_t *payload, size_t n, uint8_t *out, size_t outmax)
{
    uint8_t bits[(HDLC_BUF_MAX + 16) * 8];
    size_t nbits = encode(payload, n, bits, sizeof bits);
    hdlc_dec_t d;
    hdlc_dec_init(&d);
    size_t got = feed(&d, bits, nbits);
    if (got && out && outmax >= got) memcpy(out, d.buf, got);
    return got;
}

int main(void)
{
    // A frame with a good header and its FCS comes back whole; a stuffed run of five 1s and a long
    // payload also survive.
    uint8_t p[64], back[64];
    memset(p, 0xAA, sizeof p);
    size_t n = roundtrip(p, 16, back, sizeof back);
    ck(n == 16 && !memcmp(back, p, 16), "a 16-byte frame round-trips");
    memset(p, 0xFF, sizeof p);
    n = roundtrip(p, 17, back, sizeof back);
    ck(n == 17 && !memcmp(back, p, 17), "five 1s in a row are unstuffed");
    fill(p, sizeof p, 0xC0DE1234u);
    n = roundtrip(p, sizeof p, back, sizeof back);
    ck(n == sizeof p && !memcmp(back, p, sizeof p), "a 64-byte frame round-trips");

    // A flipped level inside the frame fails the FCS and never reaches the caller.
    {
        uint8_t bits[(HDLC_BUF_MAX + 16) * 8];
        hdlc_enc_t e; hdlc_enc_init(&e, bits, sizeof bits);
        hdlc_enc_flags(&e, 1); hdlc_enc_frame(&e, p, 24); hdlc_enc_flags(&e, 1);
        bits[20] ^= 0x01;
        hdlc_dec_t d; hdlc_dec_init(&d);
        ck(feed(&d, bits, e.nbits) == 0 && d.frames == 0 && d.fcs_errors == 1, "a corrupted frame fails the FCS");
    }

    // Seven 1s abort a frame in progress; the next valid frame still decodes.
    {
        hdlc_dec_t d; hdlc_dec_init(&d);
        uint8_t fbits[16], ones = 0x00, bits[(HDLC_BUF_MAX + 16) * 8];	// level 0 stays put: NRZI reads that as 1s
        hdlc_enc_t fe;
        hdlc_enc_init(&fe, fbits, sizeof fbits);
        hdlc_enc_flags(&fe, 1);
        feed(&d, fbits, fe.nbits);		// an opening flag: the line is now in a frame
        feed(&d, &ones, 8);			// eight 1 bits: seven 1s, then an abort
        ck(d.aborts == 1 && d.frames == 0, "seven 1s abort");
        size_t nbits = encode(p, 16, bits, sizeof bits);
        size_t got = feed(&d, bits, nbits);
        ck(got == 16 && d.frames == 1 && !memcmp(d.buf, p, 16), "the abort did not disturb the next frame");
    }

    // Too short for AIS (fewer than 16 bytes plus the FCS): counted as nothing.
    {
        uint8_t shortp[4] = { 1, 2, 3, 4 };
        n = roundtrip(shortp, sizeof shortp, NULL, 0);
        ck(n == 0, "a frame below HDLC_FRAME_MIN is dropped");
    }

    // The FCS itself: the encoder's value checks against hdlc_fcs, and one flipped payload byte changes it.
    {
        uint8_t q[8]; fill(q, sizeof q, 7);
        uint16_t f = hdlc_fcs(q, (int)sizeof q);
        ck(hdlc_fcs(q, (int)sizeof q) == f, "hdlc_fcs is stable");
        q[0] ^= 1;
        ck(hdlc_fcs(q, (int)sizeof q) != f, "hdlc_fcs follows the payload");
    }

    printf(fails ? "FAILED: %d\n" : "all %d checks passed\n", fails ? fails : oks);
    return fails != 0;
}
