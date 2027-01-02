// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "tetra_acelp.h"

enum speech_access { SPEECH_UNKNOWN, SPEECH_CLEAR, SPEECH_ENCRYPTED, SPEECH_BAD };

// SPEECH_BAD hands the decoder a NULL frame (tetra_acelp_decode conceals it); UNKNOWN and
// ENCRYPTED reset to silence.

typedef struct {
    tetra_acelp_state decoder;
    tetra_frame_params params;
    int16_t pcm[TETRA_FRAME];
    unsigned queued;
} tetra_speech;

// Start with zeroed storage. Consume the pending samples before the next frame.
// Pass UNKNOWN on sync loss or a call change to discard audio and history; pass BAD for a lost
// frame so the decoder conceals it from its own state.
void tetra_speech_frame(tetra_speech *s, enum speech_access access,
                        const tetra_tables *tables, const uint8_t bits[TETRA_BITS]);
