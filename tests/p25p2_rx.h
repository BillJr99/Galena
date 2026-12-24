/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * P25 Phase 2 outbound framing receiver, host test only.
 * Card galena-p25p2-rx, slice 1: offline framing test. Not firmware code.
 *
 * Constants and their sources (no value in this file is guessed):
 * - 6000 symbols/s outbound H-DQPSK symbol rate: TIA-102.BAAA as described
 *   publicly (e.g. op25 docs) and op25's p25p2_tdma symbol-rate assumption.
 * - Frame = 180 dibits = 360 bits (P25P2_BURST_SIZE in op25
 *   gr-op25_repeater/lib/p25p2_framer.h, GPL-3.0-or-later, Max H. Parke KA1RBI).
 * - Frame sync (40 bits) = 0x575D57F7FF: op25
 *   gr-op25_repeater/lib/frame_sync_magics.h (P25P2_FRAME_SYNC_MAGIC),
 *   GPL-3.0-or-later. The same 40-bit word doubles as the S-ISCH codeword
 *   (op25 p25p2_isch.cc maps it to -2).
 * - Sync search allows 4 bit errors: op25 p25p2_framer.cc calls
 *   check_frame_sync(..., 4, 40) on the primary sync.
 * - ISCH decode allows at most 7 bit errors: op25 p25p2_isch.cc
 *   ("(40, 9, 16) which can correct at most 7 bit-errors").
 * - ISCH message bit layout (slot = (msg >> 5) & 3, loc = (msg >> 3) & 3,
 *   frame flag = (msg >> 2) & 1, count = msg & 3): op25 p25p2_sync.cc.
 * - Outbound superframe ISCH sequence {0, 1, -2, -2, 4, 5, -2, -2, 8, 9,
 *   -2, -2} (12 frames): op25 p25p2_sync.cc expected_sync.
 * - S-ISCH value -2: op25 p25p2_isch.cc.
 *
 * Galena changes are copyright their contributors (see the git history) and
 * stay under the same licence as the files they touch (GPL-3.0-or-later).
 */

#ifndef P25P2_RX_H
#define P25P2_RX_H

#include <stdint.h>

#define P25P2_SYM_RATE       6000u   /* symbols/s (one dibit per symbol) */
#define P25P2_FRAME_DIBITS   180u   /* 360 bits per frame */
#define P25P2_ISCH_DIBITS    20u    /* 40-bit ISCH or S-ISCH at frame start */
#define P25P2_FS_MAGIC       UINT64_C(0x575D57F7FF)
#define P25P2_FS_ERRS        4      /* bit errors tolerated in sync search */
#define P25P2_ISCH_ERRS      7      /* bit errors the ISCH code corrects */
#define P25P2_ISCH_SISCH     (-2)   /* S-ISCH message value */

/* One decoded frame handed to the caller. */
typedef struct {
    uint8_t dibits[P25P2_FRAME_DIBITS]; /* dibit[0] is the first frame symbol */
    int isch_msg;                       /* ISCH message, -2 = S-ISCH, -1 = undecodable */
    int slot;                           /* (msg >> 5) & 3 when isch_msg >= 0, else -1 */
    int loc;                            /* (msg >> 3) & 3 when isch_msg >= 0, else -1 */
} p25p2_frame_t;

/* Receiver state. The ISCH codeword table dominates RAM: 129 entries of
 * (uint64_t, int8_t). Everything else is O(1). */
typedef struct {
    uint64_t nid;      /* last 40 received bits (op25 p25p2_framer nid_accum) */
    unsigned in_sync;  /* frames still accepted without seeing the sync (op25: 10) */
    unsigned filled;   /* dibits filled in the current frame */
    p25p2_frame_t frame;
    unsigned long sync_found;    /* sync words detected */
    unsigned long frames_out;    /* completed frames */
    unsigned long frames_nosync; /* frames dropped while out of sync */
} p25p2_rx_t;

void p25p2_rx_init(p25p2_rx_t *rx);

/* Feed one dibit (0..3). Returns 1 when a complete frame is in rx->frame,
 * else 0. Frame dibits[0..19] are the ISCH symbols of that frame. */
int p25p2_rx_sym(p25p2_rx_t *rx, uint8_t dibit);

/* ISCH lookup on the first P25P2_ISCH_DIBITS dibits of a frame: exact match
 * first, else the closest codeword within P25P2_ISCH_ERRS bit errors
 * (op25 p25p2_isch.cc isch_lookup). Returns the message, -2 for S-ISCH,
 * -1 when undecodable. */
int p25p2_isch_lookup(const uint8_t dibits[P25P2_ISCH_DIBITS]);

#endif /* P25P2_RX_H */
