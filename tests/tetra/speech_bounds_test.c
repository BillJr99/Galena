// SPDX-License-Identifier: GPL-3.0-or-later
// Bounds and sanitizer test for the TETRA full-rate ACELP decoder (src/tetra/speech).
// Test only: every table here is made up (formulas or a fixed LCG); no real TETRA tables.
//
// Pitch lag limits: tetra_acelp_dsp.c:258-263 clamps tmin >= TETRA_PIT_MIN (20) and tmax <=
// TETRA_PIT_MAX (143); the first-subframe map at :246-252 gives 19..143 and a later subframe can
// reach tmin-1 or tmin+10, so t0 stays in 19..144. The largest past read in
// tetra_adaptive_vector (:285-297) is t0 + TETRA_INTERP_LEN = 160, inside TETRA_EXC_HIST
// (tetra_acelp.h: TETRA_PIT_MAX + 1 + TETRA_INTERP_LEN + 1 = 161).

#include "speech.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int fails;
static int checks;

static void ck(int ok, const char *what)
{
    checks++;
    if (!ok) {
        fails++;
        printf("FAIL %s\n", what);
    }
}

static void check_zero(const int16_t *pcm, int n, const char *what)
{
    int ok = 1;
    for (int i = 0; i < n; i++)
        if (pcm[i] != 0)
            ok = 0;
    ck(ok, what);
}

static void check_silence(tetra_speech *s, const char *what)
{
    ck(s->queued == 0, what);
    ck(s->decoder.tables == NULL, what);
    check_zero(s->pcm, TETRA_FRAME, what);
}

// Fixed-seed LCG: every input below is synthetic and reproducible.
static uint32_t rng_state = 0x12345678u;
static uint32_t rng_next(void)
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return rng_state;
}
static int16_t rng_i16(void)
{
    return (int16_t)(rng_next() >> 16);
}

static void put_bits(uint8_t bits[TETRA_BITS], int *pos, unsigned value, int n)
{
    for (int i = n - 1; i >= 0; i--)
        bits[(*pos)++] = (uint8_t)((value >> i) & 1u);
}

// Pack a frame: LSP indices, each subframe's pitch (8 bits first, 5 bits later), then 16 made-up
// pulse/sign/shift bits and the 6-bit gain. random_pulse = 0 leaves those 16 bits zero.
static void frame_bits(uint8_t bits[TETRA_BITS], int lsp0, int lsp1, int lsp2,
                       const int pitch[TETRA_SUBFRAMES], const int gain[TETRA_SUBFRAMES],
                       int random_pulse)
{
    int pos = 0;
    memset(bits, 0, TETRA_BITS);
    put_bits(bits, &pos, (unsigned)lsp0 & 0xFFu, 8);
    put_bits(bits, &pos, (unsigned)lsp1 & 0x1FFu, 9);
    put_bits(bits, &pos, (unsigned)lsp2 & 0x1FFu, 9);
    for (int k = 0; k < TETRA_SUBFRAMES; k++) {
        put_bits(bits, &pos, (unsigned)pitch[k] & (k == 0 ? 0xFFu : 0x1Fu), k == 0 ? 8 : 5);
        for (int n = 0; n < 16; n++)
            bits[pos++] = random_pulse ? (uint8_t)(rng_next() >> 31) : 0;
        put_bits(bits, &pos, (unsigned)gain[k] & 0x3Fu, 6);
    }
    if (pos != TETRA_BITS)
        fails++;
}

static void check_lag(int t0, int frac, const char *what)
{
    // 19: first-subframe index 0 / later tmin-1; 144: later tmin+10 at the upper clamp.
    ck(t0 >= TETRA_PIT_MIN - 1 && t0 <= TETRA_PIT_MAX + 1, what);
    ck(frac >= -1 && frac <= 1, what);
    // Largest past read: t0 + 16 (frac > 0) or t0 + 15 (frac < 0).
    ck(t0 + TETRA_INTERP_LEN <= TETRA_EXC_HIST, what);
    ck(TETRA_EXC_HIST >= TETRA_PIT_MAX + 1 + TETRA_INTERP_LEN + 1, what);
}

// (1) Every first-subframe pitch 0..255 and every later-subframe pitch 0..31 in each subframe k.
// A later subframe's lag depends only on t1 (subframe 0), so varying each k separately covers
// every reachable (t0, frac).
static void pitch_sweep(const tetra_tables *t)
{
    static tetra_speech s;
    uint8_t bits[TETRA_BITS];
    int pitch[TETRA_SUBFRAMES] = {0, 0, 0, 0};
    int gain[TETRA_SUBFRAMES] = {0, 0, 0, 0};
    int t0, frac;

    memset(&s, 0, sizeof s);
    for (int p0 = 0; p0 < 256; p0++) {
        tetra_decode_pitch(0, p0, 0, &t0, &frac);
        check_lag(t0, frac, "pitch lag bound (subframe 0)");
        int t1 = t0;
        for (int k = 1; k < TETRA_SUBFRAMES; k++)
            for (int v = 0; v < 32; v++) {
                tetra_decode_pitch(k, v, t1, &t0, &frac);
                check_lag(t0, frac, "pitch lag bound (later subframe)");
            }
        for (int k = 1; k < TETRA_SUBFRAMES; k++) {
            for (int v = 0; v < 32; v++) {
                pitch[0] = p0;
                pitch[1] = pitch[2] = pitch[3] = 0;
                pitch[k] = v;
                frame_bits(bits, 0, 0, 0, pitch, gain, 1);
                tetra_speech_frame(&s, SPEECH_CLEAR, t, bits);
                ck(s.queued == TETRA_FRAME, "pitch sweep frame queued");
            }
        }
    }
}

// (2) 20,000 random frames from a fixed seed.
static void random_frames(const tetra_tables *t)
{
    static tetra_speech s;
    uint8_t bits[TETRA_BITS];
    memset(&s, 0, sizeof s);
    rng_state = 0x5EED1234u;
    for (int f = 0; f < 20000; f++) {
        for (int i = 0; i < TETRA_BITS; i++)
            bits[i] = (uint8_t)(rng_next() >> 31);
        tetra_speech_frame(&s, SPEECH_CLEAR, t, bits);
        ck(s.queued == TETRA_FRAME, "random frame queued");
    }
}

static void fill_gentle(tetra_tables *t)
{
    for (int i = 0; i < 256; i++)
        for (int j = 0; j < 3; j++)
            t->lsp1[i][j] = (int16_t)(28500 - 5900 * j - i);
    for (int i = 0; i < 512; i++) {
        for (int j = 0; j < 3; j++)
            t->lsp2[i][j] = (int16_t)(10800 - 5900 * j - i);
        for (int j = 0; j < 4; j++)
            t->lsp3[i][j] = (int16_t)(-6900 - 5900 * j - i);
    }
    for (int i = 0; i < 64; i++) {
        t->gain[i][0] = (int16_t)(301 + i);
        t->gain[i][1] = (int16_t)(1790 - i);
    }
}

static void fill_extreme(tetra_tables *t)
{
    int16_t *p = (int16_t *)t;
    size_t n = sizeof(*t) / sizeof(p[0]);
    for (size_t i = 0; i < n; i++) {
        switch (i & 3u) {
        case 0: p[i] = INT16_MIN; break;
        case 1: p[i] = INT16_MAX; break;
        case 2: p[i] = 0; break;
        default: p[i] = rng_i16(); break;
        }
    }
    // Deliberately crossed / equal LSPs at index 0: enough to fail tetra_lsp_ordered.
    t->lsp1[0][0] = 10000;
    t->lsp1[0][1] = INT16_MIN;
    t->lsp1[0][2] = INT16_MAX;
    t->lsp2[0][0] = INT16_MIN;
    t->lsp2[0][1] = INT16_MAX;
    t->lsp2[0][2] = 0;
    t->lsp3[0][0] = INT16_MAX;
    t->lsp3[0][1] = INT16_MIN;
    t->lsp3[0][2] = INT16_MAX;
    t->lsp3[0][3] = INT16_MIN;
}

static void fill_random(tetra_tables *t)
{
    int16_t *p = (int16_t *)t;
    size_t n = sizeof(*t) / sizeof(p[0]);
    for (size_t i = 0; i < n; i++)
        p[i] = rng_i16();
}

// (3) Made-up tables with extreme values, zero and random; crossed LSPs.
static void extreme_tables(const tetra_tables *t)
{
    static tetra_speech s;
    uint8_t bits[TETRA_BITS];
    int pitch[TETRA_SUBFRAMES] = {80, 5, 9, 12};
    int gain[TETRA_SUBFRAMES] = {0, 0, 0, 0};
    int16_t lsp[TETRA_M];
    int16_t a[TETRA_M + 1];
    int idx[3] = {0, 0, 0};

    // Directly inspect the crossed index: widening does not make this ordered.
    tetra_lsp_decode(t, idx, lsp);
    ck(!tetra_lsp_ordered(lsp), "extreme table index 0 is crossed");
    tetra_lsp_to_lpc(lsp, a);

    memset(&s, 0, sizeof s);
    for (int i = 0; i < 256; i++) {
        frame_bits(bits, i, i & 511, i & 511, pitch, gain, 1);
        tetra_speech_frame(&s, SPEECH_CLEAR, t, bits);
        ck(s.queued == TETRA_FRAME, "extreme lsp0 frame queued");
    }
    for (int i = 0; i < 512; i++) {
        frame_bits(bits, i & 255, i, 511 - i, pitch, gain, 1);
        tetra_speech_frame(&s, SPEECH_CLEAR, t, bits);
        ck(s.queued == TETRA_FRAME, "extreme lsp1/lsp2 frame queued");
    }
    for (int g = 0; g < 64; g++) {
        gain[0] = gain[1] = gain[2] = gain[3] = g;
        frame_bits(bits, 0, 0, 0, pitch, gain, 1);
        tetra_speech_frame(&s, SPEECH_CLEAR, t, bits);
        ck(s.queued == TETRA_FRAME, "extreme gain frame queued");
    }
}

// (4) Bad frame (fp NULL) as first frame, after one good frame, 50 in a row, then good again.
static void bad_frame_sequences(const tetra_tables *t)
{
    static tetra_acelp_state st;
    uint8_t bits[TETRA_BITS];
    int pitch[TETRA_SUBFRAMES] = {100, 0, 0, 0};
    int gain[TETRA_SUBFRAMES] = {10, 10, 10, 10};
    tetra_frame_params fp;
    int16_t pcm[TETRA_FRAME];

    tetra_acelp_reset(&st, t);
    tetra_acelp_decode(&st, NULL, pcm);
    check_zero(pcm, TETRA_FRAME, "bad frame as first frame is silent");
    ck(st.good_seen == 0, "bad first frame leaves good_seen 0");

    frame_bits(bits, 0, 0, 0, pitch, gain, 1);
    tetra_acelp_unpack(bits, &fp);
    tetra_acelp_decode(&st, &fp, pcm);
    ck(st.good_seen == 1, "good frame sets good_seen");

    tetra_acelp_decode(&st, NULL, pcm);
    ck(st.good_seen == 1, "bad frame after good keeps good_seen");
    for (int i = 0; i < 50; i++)
        tetra_acelp_decode(&st, NULL, pcm);
    ck(st.good_seen == 1, "50 bad frames keep good_seen");
    tetra_acelp_decode(&st, &fp, pcm);
    ck(st.good_seen == 1, "good frame after 50 bad frames decodes");
}

// (5) Tables pointer changed between frames.
static void table_pointer_changes(const tetra_tables *a, const tetra_tables *b, const tetra_tables *c)
{
    static tetra_speech s;
    uint8_t bits[TETRA_BITS];
    int pitch[TETRA_SUBFRAMES] = {70, 1, 2, 3};
    int gain[TETRA_SUBFRAMES] = {5, 6, 7, 8};

    memset(&s, 0, sizeof s);
    frame_bits(bits, 1, 2, 3, pitch, gain, 1);
    tetra_speech_frame(&s, SPEECH_CLEAR, a, bits);
    ck(s.queued == TETRA_FRAME && s.decoder.tables == a, "table A decoded");
    tetra_speech_frame(&s, SPEECH_CLEAR, b, bits);
    ck(s.queued == TETRA_FRAME && s.decoder.tables == b, "table pointer changed to B");
    tetra_speech_frame(&s, SPEECH_CLEAR, c, bits);
    ck(s.queued == TETRA_FRAME && s.decoder.tables == c, "table pointer changed to C");
    tetra_speech_frame(&s, SPEECH_CLEAR, a, bits);
    ck(s.queued == TETRA_FRAME && s.decoder.tables == a, "table pointer changed back to A");
}

// Silence after UNKNOWN and ENCRYPTED, and a good frame after each still works.
static void access_silence(const tetra_tables *t)
{
    static tetra_speech s;
    uint8_t bits[TETRA_BITS];
    int pitch[TETRA_SUBFRAMES] = {90, 0, 0, 0};
    int gain[TETRA_SUBFRAMES] = {0, 0, 0, 0};

    memset(&s, 0, sizeof s);
    frame_bits(bits, 0, 0, 0, pitch, gain, 1);
    tetra_speech_frame(&s, SPEECH_CLEAR, t, bits);
    ck(s.queued == TETRA_FRAME, "clear frame before UNKNOWN queued");
    tetra_speech_frame(&s, SPEECH_UNKNOWN, t, bits);
    check_silence(&s, "UNKNOWN leaves silence");
    tetra_speech_frame(&s, SPEECH_CLEAR, t, bits);
    ck(s.queued == TETRA_FRAME, "clear frame after UNKNOWN queued");
    tetra_speech_frame(&s, SPEECH_ENCRYPTED, t, bits);
    check_silence(&s, "ENCRYPTED leaves silence");
    tetra_speech_frame(&s, SPEECH_CLEAR, t, bits);
    ck(s.queued == TETRA_FRAME, "clear frame after ENCRYPTED queued");
    // NULL tables and NULL bits also silence.
    tetra_speech_frame(&s, SPEECH_CLEAR, NULL, bits);
    check_silence(&s, "NULL tables leave silence");
    tetra_speech_frame(&s, SPEECH_CLEAR, t, NULL);
    check_silence(&s, "NULL bits leave silence");
}

// A lost frame passes fp NULL to the decoder: it conceals from its own state when there is one,
// and stays silent from reset.
static void bad_frame_access(const tetra_tables *t)
{
    static tetra_speech s;
    uint8_t bits[TETRA_BITS];
    int pitch[TETRA_SUBFRAMES] = {100, 5, 9, 12};
    int gain[TETRA_SUBFRAMES] = {10, 10, 10, 10};

    memset(&s, 0, sizeof s);
    frame_bits(bits, 0, 0, 0, pitch, gain, 1);
    tetra_speech_frame(&s, SPEECH_BAD, t, bits);
    check_zero(s.pcm, TETRA_FRAME, "BAD as the first frame stays silent");
    ck(s.queued == TETRA_FRAME, "BAD first frame queues concealment");

    tetra_speech_frame(&s, SPEECH_CLEAR, t, bits);
    ck(s.queued == TETRA_FRAME, "good frame before BAD queued");
    tetra_speech_frame(&s, SPEECH_BAD, t, bits);
    ck(s.queued == TETRA_FRAME, "BAD after a good frame is queued");

    tetra_speech_frame(&s, SPEECH_UNKNOWN, t, bits);
    check_silence(&s, "UNKNOWN resets before a BAD frame");
    tetra_speech_frame(&s, SPEECH_BAD, t, bits);
    check_zero(s.pcm, TETRA_FRAME, "BAD after UNKNOWN stays silent");
}

static tetra_tables t_gentle, t_extreme, t_random;

int main(void)
{
    fill_gentle(&t_gentle);
    rng_state = 0xA51CE5u;
    fill_extreme(&t_extreme);
    rng_state = 0xF00DCAFEu;
    fill_random(&t_random);

    pitch_sweep(&t_gentle);
    rng_state = 0x5EED1234u;
    random_frames(&t_random);
    extreme_tables(&t_extreme);
    bad_frame_sequences(&t_gentle);
    table_pointer_changes(&t_gentle, &t_extreme, &t_random);
    access_silence(&t_gentle);
    bad_frame_access(&t_gentle);

    if (fails) {
        printf("TETRA speech bounds: %d of %d checks failed\n", fails, checks);
        return 1;
    }
    printf("TETRA speech bounds: %d checks passed (pitch lags 19..144, history %d, "
           "limit tetra_acelp_dsp.c:258-263)\n", checks, TETRA_EXC_HIST);
    return 0;
}
