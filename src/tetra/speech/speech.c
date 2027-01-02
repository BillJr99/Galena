// SPDX-License-Identifier: GPL-3.0-or-later
#include "speech.h"
#include <string.h>

void tetra_speech_frame(tetra_speech *s, enum speech_access access,
                        const tetra_tables *tables, const uint8_t bits[TETRA_BITS])
{
    if (access == SPEECH_BAD) {
        tetra_acelp_decode(&s->decoder, NULL, s->pcm);
        s->queued = TETRA_FRAME;
        return;
    }
    if (access != SPEECH_CLEAR || !tables || !bits) {
        memset(s, 0, sizeof(*s));
        return;
    }
    for (int i = 0; i < TETRA_BITS; ++i) {
        if (bits[i] > 1) {
            memset(s, 0, sizeof(*s));
            return;
        }
    }
    if (s->decoder.tables != tables)
        tetra_acelp_reset(&s->decoder, tables);
    tetra_acelp_unpack(bits, &s->params);
    tetra_acelp_decode(&s->decoder, &s->params, s->pcm);
    s->queued = TETRA_FRAME;
}
