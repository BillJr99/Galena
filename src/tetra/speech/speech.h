// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "tetra_acelp.h"

enum speech_access { SPEECH_UNKNOWN, SPEECH_CLEAR, SPEECH_ENCRYPTED };

typedef struct {
    tetra_acelp_state decoder;
    tetra_frame_params params;
    int16_t pcm[TETRA_FRAME];
    unsigned queued;
} tetra_speech;

// Start with zeroed storage. Consume the pending samples before the next frame.
// Pass UNKNOWN on sync loss or a call change to discard audio and history.
void tetra_speech_frame(tetra_speech *s, enum speech_access access,
                        const tetra_tables *tables, const uint8_t bits[TETRA_BITS]);
