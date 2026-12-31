// SPDX-License-Identifier: GPL-3.0-or-later
// dPMR receive (WaveX 1.7): deterministic host tests for the header resync, a valid superframe and truncated or
// damaged frames. No transmitter, no radio, no RF: the fixtures are built here from src/dpmrfec.c and fed to
// src/dpmr.c's own frame path. Includes dpmr.c so the static header/end handlers can be driven directly.
//
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "../src/dpmr.c"

static int fails, n;
static void check(int ok, const char *what) { n++; printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) fails++; }

// ---- the fsk4 test double: only the 156 symbols before a fresh lock are served, as the receiver sees them ----
static int8_t before[156];
static int have_before, before_len;
uint32_t fsk4_syncs, fsk4_lost;
static int resyncs;
void fsk4_start(const fsk4_cfg_t *c) { (void)c; }
void fsk4_samples(const int16_t *x, int sn) { (void)x; (void)sn; }
int fsk4_locked(void) { return 1; }
void fsk4_resync(void) { resyncs++; }
int fsk4_span(int8_t *out, int from, int len, const int8_t *sync, int ns)
{
    (void)sync; (void)ns;
    if (!have_before || from != -156 || len > before_len) return 0;
    memcpy(out, before, (size_t)len);
    return len;
}
void conceal_reset(conceal_t *c) { (void)c; }
#ifdef VOICE_AMBE	// (without: the stand-ins of digivoice.h, as the radio has them)
int conceal_ambe(conceal_t *c, uint8_t bits[49], int r, int e0) { (void)c; (void)bits; (void)r; (void)e0; return 0; }
int ambe_decode_e0(const uint8_t v[9], uint8_t bits[49], int *e0) { (void)v; (void)bits; *e0 = 0; return 0; }
void codec_decode(const uint8_t bits[49], int16_t pcm[CODEC_FRAME]) { (void)bits; memset(pcm, 0, CODEC_FRAME * sizeof *pcm); }
#endif
static int played, loud;
void voice_out(const int16_t *pcm) { played++; for (int i = 0; i < CODEC_FRAME; i++) loud += pcm[i] != 0; }
int voice_room(void) { return 1; }
void voice_idle_check(void) {}

// ---- synthetic fixture generator: ETSI TS 102 658 symbols, deterministic, no randomness ----
static int8_t lv(int d) { return (int8_t)(d == 1 ? 3 : d == 0 ? 1 : d == 2 ? -1 : -3); }
static void syms_of(const uint8_t *a, int nsym, int8_t *s)
{
    for (int k = 0; k < nsym; k++) s[k] = lv((a[k >> 2] >> (6 - 2 * (k & 3))) & 3);
}
static void cc_syms(int cc, int8_t *s)
{
    uint32_t v = dpmr_cc24(cc);
    for (int k = 0; k < 12; k++) s[k] = lv((int)(v >> (22 - 2 * k)) & 3);
}
// One CCH (6 data bytes, 48 bits): frame number, 12 bits of an ID, format, CRC-7.
static void cch_msg(uint8_t m[6], int fn, uint16_t half, int fmt)
{
    memset(m, 0, 6);
    dpmr_bits(m, 0, 2, (uint32_t)fn);
    dpmr_bits(m, 2, 12, half);
    dpmr_bits(m, 19, 2, (uint32_t)fmt);
    dpmr_bits(m, 41, 7, dpmr_crc7(m, 41));
}
// One 384-symbol superframe: FS2, CCH fn, the channel code where frame fn+1 begins, CCH fn+1, idle elsewhere.
static void block(int8_t *s, int fn, uint32_t id, int cc)
{
    uint8_t air[9], msg[6];
    memset(s, 1, 384);
    memcpy(s, dpmr_fs2, 12);
    cch_msg(msg, fn, (uint16_t)(id >> 12), 1); dpmr_code(msg, 6, 1, air); syms_of(air, 36, s + 12);
    cc_syms(cc, s + 192);
    cch_msg(msg, fn + 1, (uint16_t)(id & 0xFFF), 1); dpmr_code(msg, 6, 1, air); syms_of(air, 36, s + 204);
}
// The 156 symbols before a call's first FS2: FS1, header information, channel code, header information again.
static void header_put(uint32_t to, uint32_t id, int fmt, int cc)
{
    uint8_t m[10] = { 0 }, a[15];
    dpmr_bits(m, 4, 24, to);
    dpmr_bits(m, 28, 24, id);
    dpmr_bits(m, 57, 2, (uint32_t)fmt);
    m[9] = dpmr_crc8(m, 72);
    dpmr_code(m, 10, 1, a);
    memcpy(before, dpmr_fs1, 24);
    syms_of(a, 60, before + 24);
    cc_syms(cc, before + 84);
    syms_of(a, 60, before + 96);
}
// The end frame: FS3 and the (all-zero) end information twice.
static void end_put(int8_t *s)
{
    uint8_t m[3] = { 0 }, a[5];
    dpmr_bits(m, 17, 7, dpmr_crc7(m, 17));
    dpmr_code(m, 3, 0, a);
    memset(s, 1, 384);
    memcpy(s, dpmr_fs3, 12);
    syms_of(a, 18, s + 12);
    syms_of(a, 18, s + 30);
}

int main(void)
{
    static int8_t s[384];
    const uint32_t called = 0x123456, own = 0x0ABCDE;

    // A valid superframe without a header: the IDs from the CCH halves, the colour code, peer-to-peer format.
    dpmr_start(); vf_head = vf_tail = 0; fsk4_syncs++;
    block(s, 0, called, 9); frame(s, 384);
    check(dpmr.to == called && dpmr.cc == 9 && dpmr.fmt == 1 && dpmr.active && dpmr.voice == 8 &&
          dpmr.heads == 0 && dpmr.ends == 0, "valid frames 0/1: called ID, colour code 9, format, eight voice frames");
    block(s, 2, own, 9); frame(s, 384);
    check(dpmr.id == own, "valid frames 2/3: own ID");

    // A block shorter than one superframe is ignored whole.
    dpmr_start(); vf_head = vf_tail = 0; fsk4_syncs++;
    uint32_t f0 = dpmr.frames;
    frame(s, 192);
    check(dpmr.frames == f0, "a truncated 192-symbol block changes nothing");

    // Header resync: both IDs at once, the colour code, from the 156 symbols before the first FS2.
    dpmr_start(); header_put(0x111222, 0x333444, 1, 33); have_before = 1; before_len = 156;
    header();
    check(dpmr.heads == 1 && dpmr.to == 0x111222 && dpmr.id == 0x333444 && dpmr.cc == 33,
          "header: both IDs at once and colour code 33");
    // A damaged first copy still reads from the second.
    dpmr_start(); header_put(0x111222, 0x333444, 1, 33);
    for (int k = 30; k < 50; k++) before[k] = (int8_t)-before[k];
    header();
    check(dpmr.heads == 1 && dpmr.id == 0x333444, "header: damaged first copy falls back to the second");
    // Four sync-symbol errors: not a header.
    dpmr_start(); header_put(0x111222, 0x333444, 1, 33);
    before[0] = (int8_t)-before[0]; before[1] = (int8_t)-before[1];
    before[2] = (int8_t)-before[2]; before[3] = (int8_t)-before[3];
    header();
    check(dpmr.heads == 0 && dpmr.id == 0 && dpmr.to == 0, "header: sync-symbol errors mean no header");
    // A capture that stops inside the header is no header.
    dpmr_start(); header_put(0x111222, 0x333444, 1, 33); before_len = 100;
    header();
    check(dpmr.heads == 0 && dpmr.id == 0, "header: a truncated capture is no header");
    have_before = 0; before_len = 0;

    // A re-lock during a call replaces it at once instead of waiting for the superframes.
    dpmr_start(); vf_head = vf_tail = 0; fsk4_syncs++;
    block(s, 0, called, 9); frame(s, 384);
    check(dpmr.to == called && dpmr.active, "a call is up before the re-lock");
    header_put(0x555666, 0x777888, 1, 11); have_before = 1; before_len = 156; fsk4_syncs++;
    block(s, 0, 0x555666, 11); frame(s, 384);
    check(dpmr.heads == 1 && dpmr.to == 0x555666 && dpmr.id == 0x777888 && dpmr.cc == 11,
          "re-lock: the header replaces the call at once");
    have_before = 0; before_len = 0;

    // The end frame closes the call, clears the IDs and restarts the hunt.
    dpmr_start(); vf_head = vf_tail = 0; fsk4_syncs++;
    block(s, 0, called, 9); frame(s, 384);
    resyncs = 0; uint32_t e0 = dpmr.ends;
    end_put(s); frame(s, 384);
    check(dpmr.ends == e0 + 1 && !dpmr.active && dpmr.id == 0 && dpmr.to == 0 && resyncs == 1,
          "end frame: the call ends, the IDs go, the hunt restarts");

    // FS3 with damaged end information is not an end; a truncated one is not either.
    dpmr_start(); vf_head = vf_tail = 0; fsk4_syncs++;
    block(s, 0, called, 9); frame(s, 384);
    resyncs = 0; e0 = dpmr.ends;
    end_put(s);
    for (int k = 12; k < 30; k += 2) s[k] = (int8_t)-s[k];
    for (int k = 30; k < 48; k += 2) s[k] = (int8_t)-s[k];
    frame(s, 384);
    check(dpmr.ends == e0 && resyncs == 0, "damaged end information is not an end frame");
    int8_t es[48]; uint8_t ea[5], em[3] = { 0 };
    dpmr_bits(em, 17, 7, dpmr_crc7(em, 17) ^ 1);
    dpmr_code(em, 3, 0, ea);
    memset(es, 1, 48); memcpy(es, dpmr_fs3, 12);
    syms_of(ea, 18, es + 12); syms_of(ea, 18, es + 30);
    check(end_frame(es) == 0, "an end frame with a damaged CRC is not an end");
    // Recompute the CRC so a rejected control channel fails on the field under test.
    uint8_t msg[6], encoded[9], decoded[6];
    cch_msg(msg, 0, 123, 1);
    dpmr_bits(msg, 14, 3, 1);
    dpmr_bits(msg, 41, 7, dpmr_crc7(msg, 41));
    dpmr_code(msg, 6, 1, encoded);
    check(cch_get(encoded, decoded), "voice with slow data is accepted");
    dpmr_bits(msg, 17, 2, 1);
    dpmr_bits(msg, 41, 7, dpmr_crc7(msg, 41));
    dpmr_code(msg, 6, 1, encoded);
    check(!cch_get(encoded, decoded), "a different control channel version is refused");
    dpmr_bits(msg, 17, 2, 0);
    dpmr_bits(msg, 14, 3, 2);
    dpmr_bits(msg, 41, 7, dpmr_crc7(msg, 41));
    dpmr_code(msg, 6, 1, encoded);
    check(!cch_get(encoded, decoded), "a nonvoice mode is refused");

    dpmr_start();
    block(s, 0, called, 9);
    frame(s, 383);
    check(!dpmr.frames && !dpmr.active && !dpmr.voice, "one symbol short leaves the receiver idle");
    frame(s, 384);
    syms_of(encoded, 36, s + 12);
    syms_of(encoded, 36, s + 204);
    frame(s, 384);
    check(dpmr.bad == 2 && dpmr.voice == 16, "two bad control channels still pass voice during a call");
    vf_tail = vf_head;  // Leave room so a full queue cannot hide unwanted voice.
    frame(s, 384);
    check(dpmr.bad == 4 && dpmr.voice == 16, "further bad control channels suppress voice");
    block(s, 0, called, 9); frame(s, 384);
    check(dpmr.voice == 24, "a good control channel restores voice");

    dpmr_start();
    cc_syms(9, s); s[0] = -s[0]; cc_take(s);
    check(dpmr.cc == 9, "one wrong channel code symbol is corrected");
    cc_syms(11, s); s[0] = -s[0]; s[1] = -s[1]; cc_take(s);
    check(dpmr.cc == 9, "two wrong symbols leave the previous channel code intact");

    have_before = 1; before_len = 156;
    for (int field = 0; field < 3; field++) {
        dpmr_start();
        uint8_t hi[10] = {0}, air[15];
        header_put(called, own, 1, 9);
        dpmr_bits(hi, 4, 24, called);
        dpmr_bits(hi, 28, 24, own);
        if (field == 0) dpmr_bits(hi, 0, 4, 1);
        if (field == 1) dpmr_bits(hi, 52, 3, 2);
        if (field == 2) dpmr_bits(hi, 55, 2, 1);
        hi[9] = dpmr_crc8(hi, 72);
        dpmr_code(hi, 10, 1, air);
        syms_of(air, 60, before + 24);
        syms_of(air, 60, before + 96);
        header();
        check(!dpmr.heads && !dpmr.to && !dpmr.id, field == 0 ? "reject other header types" :
              field == 1 ? "reject nonvoice headers" : "reject unsupported header versions");
    }
    have_before = 0;
    resyncs = 0; end_put(s); frame(s, 384);
    check(!dpmr.active && dpmr.ends == 1 && resyncs == 1, "end while idle restarts the search");
    fsk4_syncs++; block(s, 0, own, 11); frame(s, 384);
    check(dpmr.active && dpmr.to == own && dpmr.cc == 11, "a new call starts after an end");


    printf("%d checks, %d failed\n", n, fails);
    return fails != 0;
}
