// SPDX-License-Identifier: GPL-3.0-or-later
#include "speech.h"
#include "tetra_acelp_constants.h"
#include <stdlib.h>
#include <assert.h>
#include <stdio.h>
#include "mbe_fixed_point.h"

static void silence(tetra_speech *s)
{
    assert(!s->queued && !s->decoder.tables);
    for (int i = 0; i < TETRA_FRAME; i++)
        assert(s->pcm[i] == 0);
}

// Force clipping followed by cancellation. Clamping only the final sum
// would lose the intermediate saturation in both kernels.
static void clipping(void)
{
    int16_t a[TETRA_M + 1], mem[TETRA_M], input = INT16_MAX, output;
    int32_t acc = (int32_t)input * 4096;
    for (int i = 1; i <= TETRA_M; i++) {
        a[i] = i <= 3 ? INT16_MIN : (i <= 5 ? INT16_MAX : 0);
        mem[TETRA_M - i] = INT16_MAX;
        acc = mbe_fx_sat32((int64_t)acc - (int32_t)a[i] * INT16_MAX);
    }
    tetra_syn_filt(a, &input, &output, 1, mem, 0);
    assert(output != INT16_MAX);
    assert(output == mbe_fx_round(mbe_fx_L_shl(acc, 4)));

    for (int sign = -1; sign <= 1; sign += 2) {
        const int16_t *taps = sign > 0 ? tetra_interp_p13 : tetra_interp_m13;
        int16_t history[TETRA_EXC_HIST + TETRA_SUBFRAME] = {0};
        int16_t *cur = history + TETRA_EXC_HIST;
        int16_t *x = cur - 80 - (sign > 0 ? 16 : 15);
        acc = 0;
        for (int k = 0; k < 32; k++) {
            x[k] = ((taps[k] < 0) ^ (k < 20)) ? INT16_MAX : INT16_MIN;
            acc = mbe_fx_sat32((int64_t)acc + (int32_t)x[k] * taps[k]);
        }
        tetra_adaptive_vector(cur, 80, sign);
        assert(*cur == mbe_fx_round(mbe_fx_L_add(acc, acc)));
    }
}

int main(void)
{
    tetra_speech s = {0};
    tetra_tables fake = {0};
    uint8_t bits[TETRA_BITS] = {0};
    uint32_t seed = 17;
    int audible = 0;
    clipping();

    for (int sign = 0; sign < 2; sign++) {
        const int16_t *taps = sign ? tetra_interp_p13 : tetra_interp_m13;
        int sum = 0;
        for (int i = 0; i < 18; i++) sum += abs((int)taps[i]);
        assert((int64_t)sum * 32768 <= INT32_MAX);
    }

    // Arbitrary slopes and gains exercise all four index ranges.
    for (int i = 0; i < 512; i++) {
        for (int j = 0; j < 3; j++) {
            if (i < 256) fake.lsp1[i][j] = 28500 - 5900*j - i;
            fake.lsp2[i][j] = 10800 - 5900*j - i;
        }
        for (int j = 0; j < 4; j++) fake.lsp3[i][j] = -6900 - 5900*j - i;
    }
    for (int i = 0; i < 64; i++) {
        fake.gain[i][0] = 301 + i;
        fake.gain[i][1] = 1790 - i;
    }
    for (int f = 0; f < 512; f++) {
        for (int i = 0; i < TETRA_BITS; i++) {
            seed = seed * 1664525u + 1013904223u;
            bits[i] = f < 2 ? (unsigned)f : seed >> 31;
        }
        tetra_speech_frame(&s, SPEECH_CLEAR, &fake, bits);
        assert(s.queued == 240);
        for (int i = 0; i < TETRA_FRAME; i++) audible |= s.pcm[i] != 0;
    }
    assert(audible);
    tetra_speech_frame(&s, SPEECH_ENCRYPTED, &fake, bits);
    silence(&s);
    tetra_speech_frame(&s, SPEECH_CLEAR, &fake, bits);
    assert(s.queued == 240);
    tetra_speech_frame(&s, SPEECH_UNKNOWN, &fake, bits);
    silence(&s);
    tetra_speech_frame(&s, SPEECH_CLEAR, NULL, bits);
    silence(&s);
    tetra_speech_frame(&s, SPEECH_CLEAR, &fake, NULL);
    silence(&s);
    bits[0] = 255;
    tetra_speech_frame(&s, SPEECH_CLEAR, &fake, bits);
    silence(&s);
    puts("TETRA speech: 512 synthetic frames, encrypted and unknown calls silent");
}
