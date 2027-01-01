// SPDX-License-Identifier: GPL-3.0-or-later
// src/wxtext.c:128: the speaker path's 300 Hz high pass is undone with x + wc * the running sum. The comment says the
// sum is x2^8 and wc / fs = 2 pi 300 / 8000 = 0.236, so the term is sum * 236 >> 18. The code shifts 16, four times
// too much: a 300 Hz tone comes out about four times the level it went in, not the level the undone high pass should
// give. This feeds a 300 Hz sine through the first-order high pass the undo is the inverse of
// (y[n] = (x[n] - x[n-1] + y[n-1]) / (1 + wc)), then measures the undo's output against the original.
// Build: gcc -O2 -Isrc -c src/wxtext.c && objcopy --weaken-symbol=wxtext_samples wxtext.o &&
//       gcc -O2 -Isrc tests/wxtext_hp_test.c wxtext.o -lm && ./a.out
#include <stdio.h>
#include <math.h>
#include <stdint.h>
#include "../src/wxtext.h"

static int16_t cap[16000]; static int cap_n;
void wxtext_samples(const int16_t *x, int n) { for (int i = 0; i < n; i++) cap[cap_n++] = x[i]; }

int main(void)
{
	const double wc = 2 * M_PI * 300 / 8000;	// 0.2356
	const double amp = 8000;
	// warm up the leak (a quarter second), then measure a whole number of cycles
	double xp = 0, yp = 0;
	cap_n = 0;
	int n = 8000 + 8000;				// 1 s warm-up, then 1 s
	for (int k = 0; k < n; k++) {
		double x = amp * sin(2 * M_PI * 300 * k / 8000.0);
		double y = (x - xp + yp) / (1 + wc);	// the chip's high pass
		xp = x; yp = y;
		int16_t s = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
		wxtext_samples_hp(&s, 1);
	}
	// the RMS of the last 3 s, against the original's
	double s2 = 0; int m = 0;
	for (int k = 8000; k < n; k++) { double v = cap[k]; s2 += v * v; m++; }
	double rms = sqrt(s2 / m), want = amp / sqrt(2);
	printf("wxtext_hp_test: the undo's output %.0f, the original %.0f (ratio %.2f), %d samples\n", rms, want, rms / want, cap_n);
	if (rms < want * 0.75 || rms > want * 1.35) { printf("wxtext_hp_test: FAILED\n"); return 1; }
	printf("wxtext_hp_test: all passed\n");
	return 0;
}
