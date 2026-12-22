// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: the top LED's patterns (led.h)
#include "led.h"

static uint32_t t;			// ms, for the patterns (wraps every 60 s, a multiple of every period)
static int in_period(uint32_t period, uint32_t from, uint32_t len) { uint32_t p = t % period; return p >= from && p < from + len; }
void led_step(const led_in_t *in, uint32_t dt, int *g, int *r)
{
	t = (t + dt) % 60000;
	*g = *r = 0;
	if (in->mode == LED_OFF) return;
	if (in->tx) { *r = 1; return; }
	if (in->mode != LED_ALL) {
		if (in->rx) *g = 1;
		else if (in->mode == LED_BLINK && !in->lit) *g = in_period(5000, 0, 60);
		return;
	}
	if (in->emerg) { if (in_period(500, 0, 250)) *r = 1; else *g = in->rx; return; }	// (the tracker's alarm: 0.25 s on, 0.25 s off)
	if (in->rx) { *g = 1; return; }
	if (in->blocked) { *g = *r = 1; return; }
	if (in->notice) { *g = *r = in_period(5000, 0, 1000); return; }	// (the tracker's message LED: 1 s every 5 s)
	if (in->scanning) { *g = in_period(1000, 0, 40); return; }
	if (in->lit) return;
	if (in->batt_low) { *r = in_period(5000, 2500, 60); if (*r) return; }
	*g = in_period(5000, 0, 60);
}
