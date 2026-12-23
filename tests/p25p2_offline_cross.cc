// Cross-check of the synthetic Phase 2 stream against the independent
// op25 implementation (gr-op25_repeater/lib, GPLv-3.0-or-later).
// The generator under test comes from p25p2_offline_test.c; the op25
// p25p2_framer assembles frames from the same stream.
// Galena changes are copyright their contributors (see the git history) and
// stay under the same licence as the files they touch (GPL-3.0-or-later).

#define main offline_test_main
#include "p25p2_offline_test.c"
#undef main

#include <vector>
#include <p25p2_framer.h>
#include <p25p2_isch.h>

#include <cstdio>

int main()
{
    build_isch_inverse();

    static uint8_t stream[10 * 2160];
    for (int sf = 0; sf < 10; sf++) {
        gen_superframe(stream + sf * 2160);
    }

    /* op25 independent frame assembler: rx_sym returns true when a frame
     * completes. */
    p25p2_framer framer;
    int op25_frames = 0;
    for (unsigned i = 0; i < sizeof(stream); i++) {
        if (framer.rx_sym(stream[i])) {
            op25_frames++;
        }
    }

    printf("cross: op25 frames=%d (want 118)\n", op25_frames);
    if (op25_frames != 118) {
        printf("FAIL cross frame count\n");
        return 1;
    }

    /* ISCH decode cross-check: op25's p25p2_isch on the first 20 dibits
     * of each frame my receiver decoded. */
    p25p2_frame_t frames[10 * 12];
    int nframes = 0;
    run_rx(stream, sizeof(stream), frames, 10 * 12, &nframes);
    p25p2_isch isch;
    int isch_ok = 0;
    for (int i = 0; i < nframes; i++) {
        uint8_t isch_dibits[P25P2_ISCH_DIBITS];
        for (int j = 0; j < P25P2_ISCH_DIBITS; j++) {
            isch_dibits[j] = frames[i].dibits[j];
        }
        int msg = isch.isch_lookup(isch_dibits);
        if (msg == frames[i].isch_msg) {
            isch_ok++;
        } else {
            printf("cross: frame %d isch mine=%d op25=%d\n", i, frames[i].isch_msg, msg);
        }
    }
    printf("cross: isch matches=%d/%d\n", isch_ok, nframes);
    if (isch_ok != nframes) {
        printf("FAIL cross isch\n");
        return 1;
    }

    /* A correctable S-ISCH (one bit error) must be returned, not refused:
     * the sync detector accepts it, so the lookup must too, and OP25 agrees. */
    {
        uint8_t sisch[P25P2_ISCH_DIBITS];
        uint64_t w = P25P2_FS_MAGIC ^ UINT64_C(1);
        for (unsigned i = 0; i < P25P2_ISCH_DIBITS; i++) {
            sisch[i] = (uint8_t)((w >> (2 * (P25P2_ISCH_DIBITS - 1 - i))) & 0x3);
        }
        int mine = p25p2_isch_lookup(sisch);
        int op25 = isch.isch_lookup(sisch);
        printf("cross: corrupted sisch mine=%d op25=%d (want %d)\n", mine, op25,
               P25P2_ISCH_SISCH);
        if (mine != P25P2_ISCH_SISCH || op25 != P25P2_ISCH_SISCH) {
            printf("FAIL cross corrupted sisch\n");
            return 1;
        }
    }
    printf("CROSS PASS\n");
    return 0;
}
