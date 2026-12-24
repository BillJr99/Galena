/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * P25 Phase 2 outbound framing receiver (host test only).
 * Source notes for every constant live in p25p2_rx.h.
 * Galena changes are copyright their contributors (see the git history) and
 * stay under the same licence as the files they touch (GPL-3.0-or-later).
 */

#include "p25p2_rx.h"
#include "p25p2_isch_table.inc"

#include <stddef.h>

void p25p2_rx_init(p25p2_rx_t *rx)
{
    rx->nid = 0;
    rx->in_sync = 0;
    rx->filled = 0;
    rx->sync_found = 0;
    rx->frames_out = 0;
    rx->frames_nosync = 0;
    for (unsigned i = 0; i < P25P2_FRAME_DIBITS; i++) {
        rx->frame.dibits[i] = 0;
    }
    rx->frame.isch_msg = -1;
    rx->frame.slot = -1;
    rx->frame.loc = -1;
}

/* The received bitstream (low 40 bits) must match the FS magic within
 * P25P2_FS_ERRS bit errors; the matched word is the frame sync. */
static int sync_match(uint64_t bits)
{
    uint64_t mask = (UINT64_C(1) << 40) - 1;
    uint64_t x = (bits & mask) ^ P25P2_FS_MAGIC;
    /* bit errors = hamming distance of the low 40 bits to zero */
    unsigned errs = 0;
    for (int i = 0; i < 40; i++) {
        if ((x >> i) & 1ULL) {
            errs++;
        }
    }
    return errs <= P25P2_FS_ERRS;
}

int p25p2_isch_lookup(const uint8_t dibits[P25P2_ISCH_DIBITS])
{
    uint64_t cw = 0;
    for (unsigned i = 0; i < P25P2_ISCH_DIBITS; i++) {
        cw = (cw << 2) | (uint64_t)(dibits[i] & 0x3);
    }
    for (size_t i = 0; i < P25P2_ISCH_TABLE_LEN; i++) {
        if (p25p2_isch_table[i].cw == cw) {
            return p25p2_isch_table[i].msg;
        }
    }
    /* Closest codeword within P25P2_ISCH_ERRS bit errors (40,9,16).
     * The whole table is scanned: stopping at the first codeword inside the
     * tolerance would return that one even when another is closer. */
    int best = -1;
    unsigned best_errs = 41;
    for (size_t i = 0; i < P25P2_ISCH_TABLE_LEN; i++) {
        unsigned errs = 0;
        uint64_t x = cw ^ p25p2_isch_table[i].cw;
        for (int b = 0; b < 40; b++) {
            if ((x >> b) & 1ULL) {
                errs++;
            }
        }
        if (errs < best_errs) {
            best_errs = errs;
            best = p25p2_isch_table[i].msg;
        }
    }
    /* S-ISCH is -2, not a refusal: the sync detector accepts its four-error
     * tolerance, so the lookup must return it rather than -1. */
    if ((best >= 0 || best == P25P2_ISCH_SISCH) && best_errs <= P25P2_ISCH_ERRS) {
        return best;
    }
    return -1;
}

int p25p2_rx_sym(p25p2_rx_t *rx, uint8_t dibit)
{
    rx->nid = (rx->nid << 2) | (uint64_t)(dibit & 0x3);
    if (sync_match(rx->nid)) {
        /* A sync word while a frame is still short means the stream slipped:
         * count the abandoned frame before resynchronizing on this one. The
         * aligned next-frame header is not an abandoned frame: the previous
         * frame finished and its last 19 header dibits are simply already in
         * the shift register, so only a short or overlong partial counts. */
        if (rx->filled > 0 && rx->filled != P25P2_ISCH_DIBITS - 1) {
            rx->frames_nosync++;
        }
        /* Frame sync: the 20 sync dibits are the frame's first 20 dibits. */
        uint64_t w = rx->nid & ((UINT64_C(1) << 40) - 1);
        for (unsigned i = 0; i < P25P2_ISCH_DIBITS; i++) {
            /* sync dibits, MSB first within each 2-bit group */
            rx->frame.dibits[i] = (uint8_t)((w >> (2 * (P25P2_ISCH_DIBITS - 1 - i))) & 0x3);
        }
        rx->filled = P25P2_ISCH_DIBITS;
        rx->in_sync = 10; /* frames still accepted without a new sync */
        rx->sync_found++;
        return 0;
    }
    if (rx->in_sync > 0) {
        rx->frame.dibits[rx->filled++] = (uint8_t)(dibit & 0x3);
        if (rx->filled == P25P2_FRAME_DIBITS) {
            /* Frame complete: extract and decode the ISCH. */
            uint8_t isch[P25P2_ISCH_DIBITS];
            for (unsigned i = 0; i < P25P2_ISCH_DIBITS; i++) {
                isch[i] = rx->frame.dibits[i];
            }
            int msg = p25p2_isch_lookup(isch);
            rx->frame.isch_msg = msg;
            if (msg >= 0) {
                rx->frame.slot = (msg >> 5) & 3;
                rx->frame.loc = (msg >> 3) & 3;
            } else {
                rx->frame.slot = -1;
                rx->frame.loc = -1;
            }
            rx->frames_out++;
            rx->in_sync--;
            rx->filled = 0;
            return 1;
        }
        return 0;
    }
    /* Sync has been lost: count the frame the receiver drops so a run
       through a gap is visible, then wait for the next sync word. */
    if (rx->filled > 0) {
        rx->frames_nosync++;
        rx->filled = 0;
    }
    return 0;
}
