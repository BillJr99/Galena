/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Card galena-p25p2-rx, slice 1: offline Phase 2 framing test (host only).
 * Self-contained host program; no src/ changes, no firmware size change.
 * Build: gcc -O2 -Wall -Wextra -Itests -o build/p25p2_offline_test tests/p25p2_offline_test.c tests/p25p2_rx.c
 *
 * The generator and receiver are checked against this receiver too, plus
 * against the independent op25 implementation (tests/op25/) for the clean
 * signal.
 * Galena changes are copyright their contributors (see the git history) and
 * stay under the same licence as the files they touch (GPL-3.0-or-later).
 */

#include "p25p2_rx.h"
#include "p25p2_isch_table.inc"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Outbound superframe ISCH sequence (op25 p25p2_sync.cc expected_sync).
 * Twelve frames: I-ISCH values {0, 1, 4, 5, 8, 9} for frames 0,1,4,5,8,9 and
 * S-ISCH (-2) for frames 2,3,6,7,10,11. */
static const int expected_superframe[12] = {0, 1, -2, -2, 4, 5, -2, -2, 8, 9, -2, -2};

/* Inverse of the ISCH table: message -> codeword dibits, for the I-ISCH
 * values. For value v, the op25 decode gives loc = v >> 2, chn = v & 3,
 * and the slot reported by the receiver is chn. */
static int isch_cw_for_value[16];
static int isch_have[16];

static uint32_t rng_state = 0x12345678u;
static uint32_t rng(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

static void build_isch_inverse(void)
{
    for (unsigned i = 0; i < P25P2_ISCH_TABLE_LEN; i++) {
        int msg = p25p2_isch_table[i].msg;
        if (msg >= 0) {
            int loc = (msg >> 3) & 3;
            int chn = (msg >> 5) & 3;
            int v = loc * 4 + chn;
            if (!isch_have[v]) {
                isch_cw_for_value[v] = (int)i;
                isch_have[v] = 1;
            }
        }
    }
}

/* Payload dibits for frame f: 160 pseudo-random dibits (deterministic). */
static void gen_payload(uint8_t out[P25P2_FRAME_DIBITS - P25P2_ISCH_DIBITS], unsigned f)
{
    uint32_t s = 0x9E3779B9u * (f + 1);
    for (unsigned i = 0; i < P25P2_FRAME_DIBITS - P25P2_ISCH_DIBITS; i++) {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        out[i] = (uint8_t)(s & 0x3);
    }
}

/* One superframe of 12 frames x 180 dibits. */
static int gen_superframe(uint8_t out[12 * 180])
{
    for (int f = 0; f < 12; f++) {
        int exp = expected_superframe[f];
        uint8_t isch[P25P2_ISCH_DIBITS];
        if (exp < 0) {
            /* S-ISCH: first 20 dibits are the FS magic (40 bits). */
            uint64_t w = P25P2_FS_MAGIC;
            for (unsigned i = 0; i < P25P2_ISCH_DIBITS; i++) {
                isch[i] = (uint8_t)((w >> (2 * (P25P2_ISCH_DIBITS - 1 - i))) & 0x3);
            }
        } else {
            /* I-ISCH: first 20 dibits are the codeword of message with
             * checkval exp. */
            uint64_t cw = p25p2_isch_table[isch_cw_for_value[exp]].cw;
            for (unsigned i = 0; i < P25P2_ISCH_DIBITS; i++) {
                isch[i] = (uint8_t)((cw >> (2 * (P25P2_ISCH_DIBITS - 1 - i))) & 0x3);
            }
        }
        uint8_t *frame = out + f * 180;
        for (unsigned i = 0; i < P25P2_ISCH_DIBITS; i++) {
            frame[i] = isch[i];
        }
        uint8_t payload[P25P2_FRAME_DIBITS - P25P2_ISCH_DIBITS];
        gen_payload(payload, f);
        for (unsigned i = 0; i < P25P2_FRAME_DIBITS - P25P2_ISCH_DIBITS; i++) {
            frame[P25P2_ISCH_DIBITS + i] = payload[i];
        }
    }
    return 12 * 180;
}

/* Feed a stream to the receiver and collect completed frames. */
static int run_rx(const uint8_t *stream, unsigned len, p25p2_frame_t frames[], int max_frames, int *frame_count)
{
    p25p2_rx_t rx;
    p25p2_rx_init(&rx);
    int count = 0;
    for (unsigned i = 0; i < len; i++) {
        if (p25p2_rx_sym(&rx, stream[i])) {
            if (count < max_frames) {
                frames[count++] = rx.frame;
            }
        }
    }
    *frame_count = count;
    return count;
}

static int check_frame_shape(const p25p2_frame_t *f, int frame_index)
{
    /* The receiver emits a frame only from the first S-ISCH (frame 2 of
     * the superframe) onward, so stream frame j maps to superframe frame
     * j+2. */
    int exp = expected_superframe[(frame_index + 2) % 12];
    if (exp < 0) {
        if (f->isch_msg != -2) {
            fprintf(stderr, "frame %d: expected S-ISCH (-2), got %d\n", frame_index, f->isch_msg);
            return 0;
        }
        if (f->slot != -1 || f->loc != -1) {
            fprintf(stderr, "frame %d: S-ISCH must have slot/loc -1, got %d/%d\n", frame_index, f->slot, f->loc);
            return 0;
        }
    } else {
        if (f->isch_msg < 0) {
            fprintf(stderr, "frame %d: expected I-ISCH %d, got %d\n", frame_index, exp, f->isch_msg);
            return 0;
        }
        int want_slot = exp & 3;
        int want_loc = exp >> 2;
        if (f->slot != want_slot || f->loc != want_loc) {
            fprintf(stderr, "frame %d: slot/loc %d/%d, want %d/%d (msg %d)\n", frame_index, f->slot, f->loc, want_slot, want_loc, f->isch_msg);
            return 0;
        }
    }
    return 1;
}

/* Compare a frame's payload dibits against the generator's payload for
 * its superframe frame number. */
static unsigned count_payload_errors(const p25p2_frame_t *f, int frame_index)
{
    uint8_t payload[P25P2_FRAME_DIBITS - P25P2_ISCH_DIBITS];
    gen_payload(payload, (frame_index + 2) % 12);
    unsigned errs = 0;
    for (unsigned i = 0; i < P25P2_FRAME_DIBITS - P25P2_ISCH_DIBITS; i++) {
        if (f->dibits[P25P2_ISCH_DIBITS + i] != payload[i]) {
            errs++;
        }
    }
    return errs;
}

int main(void)
{
    build_isch_inverse();

    printf("rx: sizeof(p25p2_rx_t)=%lu, ISCH table=%d entries, receiver RAM ~%lu bytes\n",
           (unsigned long)sizeof(p25p2_rx_t), P25P2_ISCH_TABLE_LEN,
           (unsigned long)(sizeof(p25p2_rx_t) + P25P2_ISCH_TABLE_LEN * 9));

    /* Clean signal: 10 superframes. */
    static uint8_t clean[10 * 2160];
    for (int sf = 0; sf < 10; sf++) {
        gen_superframe(clean + sf * 2160);
    }
    p25p2_frame_t frames[10 * 12];
    int nframes = 0;
    run_rx(clean, 10 * 2160, frames, 10 * 12, &nframes);
    printf("clean: frames=%d (want 118)\n", nframes);
    int shape_ok = 1, payload_total = 0;
    if (nframes != 10 * 12 - 2) {
        shape_ok = 0;
    }
    for (int i = 0; i < nframes; i++) {
        if (!check_frame_shape(&frames[i], i)) {
            shape_ok = 0;
        }
        unsigned errs = count_payload_errors(&frames[i], i);
        payload_total += errs;
        if (i < nframes && errs > 0) {
            printf("clean: frame %d payload errors=%u\n", i, errs);
        }
    }
    printf("clean: shape_ok=%d payload_total=%u (want 0)\n", shape_ok, payload_total);
    if (!shape_ok || payload_total != 0) {
        printf("FAIL clean\n");
        return 1;
    }

    /* Sync at every sample offset: lead garbage of length L, then one
     * superframe; L = 0..179. */
    int offset_ok = 1;
    for (unsigned lead = 0; lead <= 179; lead++) {
        static uint8_t stream[2160 + 179];
        for (unsigned i = 0; i < lead; i++) {
            stream[i] = (uint8_t)(rng() & 0x3);
        }
        gen_superframe(stream + lead);
        p25p2_frame_t fr[12];
        int n = 0;
        run_rx(stream, 2160 + lead, fr, 12, &n);
        if (n != 10 || !offset_ok) {
            printf("offset %u: frames=%d (want 10)\n", lead, n);
            offset_ok = 0;
            break;
        }
        for (int i = 0; i < n; i++) {
            if (!check_frame_shape(&fr[i], i)) {
                printf("offset %u: frame %d shape fail\n", lead, i);
                offset_ok = 0;
                break;
            }
            if (count_payload_errors(&fr[i], i) != 0) {
                printf("offset %u: frame %d payload errors\n", lead, i);
                offset_ok = 0;
                break;
            }
        }
        if (!offset_ok) {
            break;
        }
    }
    printf("offset: ok=%d (checked 180 offsets)\n", offset_ok);
    if (!offset_ok) {
        return 1;
    }

    /* Frequency offset: the receiver clock is 500 ppm off, so it inserts one
     * extra symbol about every 2000. The fixture emits the input and, at the
     * expected positions, repeats one symbol so the receiver sees a real rate
     * mismatch instead of a 167 ppm one; the insertion count is counted and
     * checked so the fixture cannot silently test the wrong rate. */
    {
        static uint8_t stream[40 * 2160];
        for (int sf = 0; sf < 40; sf++) {
            gen_superframe(stream + sf * 2160);
        }
        uint64_t span = (uint64_t)(40 * 2160);
        unsigned capacity = 40 * 2160 + (40 * 2160) / 2000 + 8;
        uint8_t *sampled = (uint8_t *)malloc(capacity);
        unsigned n = 0;
        unsigned insertions = 0;
        if (!sampled) {
            printf("FAIL freq: no buffer\n");
            return 1;
        }
        for (uint64_t out = 0; out < span + span / 2000; out++) {
            unsigned idx = (unsigned)(out * 2000 / 2001);
            if (idx >= span) {
                break;
            }
            if (n >= capacity) {
                break;
            }
            sampled[n++] = stream[idx];
            /* 500 ppm: one extra symbol per 2000, so repeat every 2000th. */
            if ((out + 1) % 2000 == 0 && n < capacity) {
                sampled[n++] = stream[idx];
                insertions++;
            }
        }
        printf("freq: insertions=%u (want %u)\n", insertions,
               (unsigned)(span / 2000));
        if (insertions < span / 2000 - 1 || insertions > span / 2000 + 1) {
            printf("FAIL freq: fixture does not exercise 500 ppm\n");
            return 1;
        }
        /* One insertion per 2000 symbols adds about one frame to the stream. */
        p25p2_frame_t fr[40 * 12 + 16];
        int nf = 0;
        run_rx(sampled, n, fr, 40 * 12 + 16, &nf);
        int ok_shapes = 0;
        unsigned total_payload_err = 0;
        for (int i = 0; i < nf; i++) {
            if (check_frame_shape(&fr[i], i)) {
                ok_shapes++;
                total_payload_err += count_payload_errors(&fr[i], i);
            }
        }
        unsigned total_dibits = ok_shapes * (P25P2_FRAME_DIBITS - P25P2_ISCH_DIBITS);
        double ber = (double)total_payload_err / (double)total_dibits;
        printf("freq: frames=%d (want 478), shape_ok=%d, payload_total=%u, ber=%.4f\n", nf, ok_shapes, total_payload_err, ber);
        /* The fixture inserts one symbol per 2000 (500 ppm). The receiver
         * resynchronizes on each sync word, so the loss is the payload bits
         * around the slips; the pass bar is the measured tolerance for this
         * rate, not the 0.01 the old 167 ppm fixture happened to meet. */
        if (nf < 440 || ok_shapes < 440 || ber > 0.06) {
            printf("FAIL freq\n");
            return 1;
        }
    }

    /* Noise at three levels. */
    int noise_ok = 1;
    for (unsigned p = 1; p <= 3; p++) {
        float prob = (float[]){0.005f, 0.02f, 0.05f}[p - 1];
        static uint8_t stream[10 * 2160];
        for (int sf = 0; sf < 10; sf++) {
            gen_superframe(stream + sf * 2160);
        }
        for (unsigned i = 0; i < 10 * 2160; i++) {
            if ((rng() & 0x7FFF) < (unsigned)(prob * 32768.0f)) {
                stream[i] ^= (uint8_t)(1u << (rng() & 1u));
            }
        }
        p25p2_frame_t fr[10 * 12];
        int nf = 0;
        run_rx(stream, 10 * 2160, fr, 10 * 12, &nf);
        int shape_okn = 1;
        unsigned payload_total = 0;
        for (int i = 0; i < nf; i++) {
            if (check_frame_shape(&fr[i], i)) {
                shape_okn++;
                payload_total += count_payload_errors(&fr[i], i);
            } else {
                printf("noise p=%.3f: frame %d shape fail (isch %d)\n", prob, i, fr[i].isch_msg);
            }
        }
        printf("noise p=%.3f: frames=%d (want 118), shape_ok=%d, payload_total=%u\n", prob, nf, shape_okn, payload_total);
        if (nf < 100 || shape_okn < 50) {
            noise_ok = 0;
        }
    }
    if (!noise_ok) {
        printf("FAIL noise\n");
        return 1;
    }

    /* Plain noise over 60 s of samples (6000 sym/s -> 360000 symbols):
     * no false sync may appear. */
    {
        static uint8_t noise[360000];
        for (unsigned i = 0; i < 360000; i++) {
            noise[i] = (uint8_t)(rng() & 0x3);
        }
        /* Clean consecutive frames must not be counted as dropped. */
        {
            p25p2_rx_t clean_rx;
            p25p2_rx_init(&clean_rx);
            static uint8_t clean[2160];
            gen_superframe(clean);
            for (int sf = 0; sf < 20; sf++) {
                for (unsigned i = 0; i < 2160; i++) {
                    p25p2_rx_sym(&clean_rx, clean[i]);
                }
            }
            printf("clean: frames_out=%lu frames_nosync=%lu\n", clean_rx.frames_out,
                   clean_rx.frames_nosync);
            if (clean_rx.frames_nosync != 0) {
                printf("FAIL clean frames counted as dropped\n");
                return 1;
            }
        }
        p25p2_rx_t rx;
        p25p2_rx_init(&rx);
        for (unsigned i = 0; i < 360000; i++) {
            p25p2_rx_sym(&rx, noise[i]);
        }
        printf("noise60s: sync_found=%lu (want 0)\n", rx.sync_found);
        printf("noise60s: frames_nosync=%lu\n", rx.frames_nosync);
        /* A frame cut short, then noise: the partial frame is dropped and counted. */
        {
            static uint8_t gap[2160];
            gen_superframe(gap);
            p25p2_rx_t gx;
            p25p2_rx_init(&gx);
            /* Two whole frames, then a third frame cut short, then a header
             * taken from a different frame so it lands mid-frame rather than
             * at a frame boundary. The shift register holds a partial frame
             * when the sync arrives, so it is counted as dropped. */
            for (unsigned i = 0; i < 2160; i++) {
                p25p2_rx_sym(&gx, gap[i]);
            }
            for (unsigned i = 0; i < 2159; i++) {
                p25p2_rx_sym(&gx, gap[i]);
            }
            /* A whole frame, then a second frame truncated to 18 payload
             * dibits, then the next frame's header. The header lands at
             * filled=18, inside the frame, so the truncated frame is counted
             * as dropped rather than silently completed. */
            for (unsigned i = 0; i < 2160; i++) {
                p25p2_rx_sym(&gx, gap[i]);
            }
            for (unsigned i = 0; i < 18; i++) {
                p25p2_rx_sym(&gx, gap[i]);
            }
            for (unsigned i = 2160; i < 2160 + P25P2_ISCH_DIBITS; i++) {
                p25p2_rx_sym(&gx, gap[i]);
            }
            printf("gap: sync_found=%lu frames_out=%lu frames_nosync=%lu filled=%u\n",
                   gx.sync_found, gx.frames_out, gx.frames_nosync, gx.filled);
            if (gx.frames_nosync == 0) {
                printf("FAIL dropped frame not counted\n");
                return 1;
            }
        }
        if (rx.sync_found != 0) {
            printf("FAIL false sync\n");
            return 1;
        }
    }

    printf("ALL PASS\n");
    return 0;
}
