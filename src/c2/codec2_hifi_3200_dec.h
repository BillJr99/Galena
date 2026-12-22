// SPDX-License-Identifier: LGPL-2.1-only
// Copyright (c) 2026 Henri Lavikainen OH6HL
#ifndef CODEC2_HIFI_3200_DEC_H
#define CODEC2_HIFI_3200_DEC_H
#include <stdint.h>

// The high-fidelity integer 3200 bit/s decoder (codec2_hifi_3200_dec.c; CODEC2_HIFI_3200_DEC selects it over the
// decoder in codec2_fixed_3200.c). Its state: RAM copies of the lookup tables the inner loops read (11 KB), then what
// the reference decoder keeps between frames
struct codec2_hifi_tabs {
	int32_t cos_q15[1024];	// cos(2*pi*i/1024), Q15
	int32_t cs_q15[1024];	// cos in the low 16 bits, sin in the high 16, Q15
	uint32_t log2_q16[257];
	uint32_t exp2_q30[257];
	uint32_t atan_q32[257];
};

struct codec2_hifi_dec {
	struct codec2_hifi_tabs tab;
	int32_t tail[79];	// overlap-add tail of the last 10 ms synthesis: tail * 2^tail_exp / 80 samples
	int32_t tail_exp;
	int32_t prev_le;	// last frame's energy, log2, Q16
	int32_t bg;		// postfilter background estimate, log2 of the reference's dB value / 10*log10(2), Q16
	uint32_t ex_phase;	// excitation phase of the fundamental, turns, Q32
	uint32_t rand;		// codec2_rand()'s generator, here per decoder
	uint32_t prev_wo_bits;	// last frame's Wo as the reference's float (IEEE single), for its rounding ties
	int16_t prev_lsp[10];	// last frame's LSPs, units of 12.5 Hz
	int16_t prev_wo;	// last frame's Wo, units of 1/40960 turn
	uint8_t prev_voiced;
};

void codec2_hifi_3200_dec_init(struct codec2_hifi_dec *d);
// 64 bits (one standard 3200 bit/s frame) to 160 samples
void codec2_hifi_3200_decode(struct codec2_hifi_dec *d, short speech[], const unsigned char *bits);
#endif
