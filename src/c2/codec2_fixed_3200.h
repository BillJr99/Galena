// SPDX-License-Identifier: LGPL-2.1-only
// The integer Codec 2 3200 bit/s encoder (codec2_fixed_3200.c, from DM32-nxdn-p25 / Codec 2): its state
#pragma once
#include <stdint.h>
struct CODEC2 { int16_t fixed_sn[320]; int16_t fixed_pitch; };
void codec2_fixed_3200_init(struct CODEC2 *c2);
void codec2_fixed_3200_encode(struct CODEC2 *c2, unsigned char *bits, short speech[]);
