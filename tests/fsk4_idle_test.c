// SPDX-License-Identifier: GPL-3.0-or-later
// 1.8 (#213): with the channel empty the 4FSK sync hunt must not run on every sample. This feeds a 2400 symbols/s
// signal with dPMR's FS2 every 384 symbols, lets the decoder lose the lock in silence, then checks that
// fsk4_idle(1) keeps it from hunting (no new syncs) and fsk4_idle(0) lets it hunt again.
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "../src/fsk4.h"

static const int8_t sync[12] = { 3, 3, -3, -3, -3, -3, 3, -3, 3, -3, -3, 3 };	// dPMR's FS2
static void frame(const int8_t *s, int n) { (void)s; (void)n; }
static const fsk4_cfg_t cfg = { 10, sync, 12, 384, frame, 0, 0, 0, 0, 0 };

#define FRAMES 40
#define NS (FRAMES * 384)
#define NA (NS * 10 / 3)
static int16_t au[NA * 3 + 24000];
static int8_t syms[NS];

// 2400 symbols/s: one symbol held for its 3.33 samples at 8 kHz
static void make_audio(int off)
{
	static uint32_t rnd = 12345;
	for (int k = 0; k < NS; k++) {
		syms[k] = k % 384 < 12 ? sync[k % 384] : (int8_t)((rnd & 1) ? 3 : -3);
		rnd = rnd * 1103515245u + 12345u;
	}
	for (int n = 0; n < NA; n++) {
		int k = (int)(n * 2400.0 / 8000.0 + 0.5);
		au[off + n] = (int16_t)((k < 0 || k >= NS ? 0 : syms[k]) * 1800);
	}
}

int main(void)
{
	int fails = 0, n = 0;
	fsk4_start(&cfg);
	make_audio(0); fsk4_samples(au, NA);
	n++; printf("%s the signal locks (%u syncs)\n", fsk4_syncs && fsk4_locked() ? "ok  " : "FAIL", fsk4_syncs); fails += !(fsk4_syncs && fsk4_locked());
	memset(au + NA, 0, 9000 * sizeof au[0]);	// silence: three frames missed, the lock is lost
	fsk4_samples(au + NA, 9000);
	n++; printf("%s silence loses the lock\n", !fsk4_locked() ? "ok  " : "FAIL"); fails += !!fsk4_locked();
	uint32_t at = fsk4_syncs;
	fsk4_idle(1);					// the channel is empty: don't hunt
	make_audio(0); fsk4_samples(au, NA);
	n++; printf("%s fsk4_idle(1): no hunt, no new syncs (%u)\n", fsk4_syncs == at && !fsk4_locked() ? "ok  " : "FAIL", fsk4_syncs - at);
	fails += !(fsk4_syncs == at && !fsk4_locked());
	fsk4_idle(0);					// a carrier: hunt again
	make_audio(0); fsk4_samples(au, NA);
	n++; printf("%s fsk4_idle(0): the hunt runs again (%u syncs)\n", fsk4_syncs > at && fsk4_locked() ? "ok  " : "FAIL", fsk4_syncs - at);
	fails += !(fsk4_syncs > at && fsk4_locked());
	printf("fsk4_idle_test: %d checks, %d failed\n", n, fails);
	return fails != 0;
}
