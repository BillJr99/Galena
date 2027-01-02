// SPDX-License-Identifier: GPL-3.0-or-later
// TETRA full-rate speech channel decode: one 432-bit descrambled TCH/S slot gives two 137-bit ACELP
// frames and their bad-frame flags. Deinterleave (24x18 block, or (216,101) on the second half when the
// slot is stolen), full Viterbi of the 16-state rate 1/3 mother code punctured to 2/3 and 8/18, CRC,
// then reorder into the codec bit order.
#pragma once
#include <stdint.h>

typedef struct {
	uint8_t in[432];	// the slot's 432 bits unpacked to 0/1 (first 216 when stolen)
	uint8_t c[432];		// deinterleaved coded bits
	uint8_t dec[184];	// decoded class 1 + class 2 + parity + tail bits
	uint16_t surv[184];	// Viterbi survivors
	uint8_t type1[286];	// class 0 then decoded classes, parity and tail, before the reorder
	uint8_t enc[552];	// re-encode of the decoded bits, for the mismatch check
} tetra_air_work;

// in[54] holds the slot's 432 bits most significant first. stolen: the first half was signaling,
// only frame 2 decodes. out gets 274 bits (frame 1 then frame 2), each byte 0/1; bfi marks a bad
// frame (CRC failure, too many coded mismatches, or stolen).
void tetra_air_slot(const uint8_t in[54], int stolen, uint8_t out[274], uint8_t bfi[2],
		    tetra_air_work *w);
