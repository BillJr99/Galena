// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

typedef struct {
	uint32_t rate, drops, good, bad, source, destination;
	uint16_t mcc, mnc, gain, overruns, dropped, redraw_ms;
	int8_t polarity;
	uint8_t direct, locked, encrypted, available;
} tetra_view_t;

tetra_view_t *tetra_view(void);
int16_t *tetra_buffer(void);
void tetra_begin(int direct, int sign, uint16_t gain);
void tetra_end(void);
void tetra_samples(int16_t *samples, unsigned n, uint32_t rate, uint32_t drops);
