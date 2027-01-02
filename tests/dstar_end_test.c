// SPDX-License-Identifier: GPL-3.0-or-later
// 1.6 (owner's test, two DM-32s): D-STAR after PTT up. dstartx sends a few seconds of voice and its end pattern
// (32 bits of 1010, then 0001 0011 0101 1110), then the receiver hears two seconds of no carrier: an FM receiver's noise.
// Before, the receiver kept its lock through four missed superframes (1.7 s) and played that noise through the voice
// decoder: a burble after every transmission. Now the end pattern ends the call at once; cut off without one, six frames
// in a row that only noise decodes to stop the voice until a sync turns up again. Both polarities, heard flipped, and
// cut off all over the superframe.
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "../src/dstar.h"
#include "../src/fsk4.h"
static int fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } else printf("ok   %s\n", m); } while (0)
int voice_room(void) { return 1; }
static int loud;
void voice_out(const int16_t *p) { for (int i = 0; i < 160; i++) loud += p[i] != 0; }
void voice_idle_check(void) {}
static uint32_t tk; uint32_t board_ticks(void) { return tk; }
static int16_t au[400000];
static uint8_t sym[200000];
int main(void)
{
	static int16_t pcm[160];
#ifdef VOICE_AMBE
	const int runs = 12;
#else
	// telling noise from voice takes the codec's error correction: without it a call cut off with no end pattern is
	// shown until the lock goes (four superframes, 1.7 s), in silence
	const int runs = 4;
	printf("     cut off with no end pattern (8 runs): not run, they need the voice source (make VOICE_DIR=... test)\n");
#endif
	for (int run = 0; run < runs; run++) {	// 4 on: cut off with no end pattern (a fade, or a radio that sends none), all over the superframe
		int inv = run & 1, neg = (run >> 1) & 1, cut = run >= 4 ? 100 + 270 * (run - 4) : 0;
		dstar_start(); tk += 840000u * 100;
		dstartx_start("N7WAV WX", "CQCQCQ", "WaveX DM-32");
		int ns = 0, nf = 150;			// 3 s of voice
		for (int f = 0; f < nf; f++) {
			for (int i = 0; i < 160; i++) pcm[i] = (int16_t)(7000 * sin(2 * M_PI * (300 + (f * 37) % 700) * (f * 160 + i) / 8000.0));
			dstartx_pcm(pcm, 160);
			if (f == nf - 4) dstartx_stop();
			for (int k = 0; k < 4; k++) dstartx_poll();
			uint8_t c[36]; int r;
			while ((r = dstartx_chunk(c))) { for (int i = 0; i < 36; i++) for (int j = 0; j < 4; j++) sym[ns++] = (c[i] >> (6 - 2 * j)) & 3; if (r == 2) break; }
		}
		for (int k = 0; k < 20; k++) { dstartx_poll(); uint8_t c[36]; while (dstartx_chunk(c)) for (int i = 0; i < 36; i++) for (int j = 0; j < 4; j++) sym[ns++] = (c[i] >> (6 - 2 * j)) & 3; }
		if (cut) ns -= cut;			// the last frames and the end pattern never heard
		int na = (int)((double)ns * 8000 / 4800), nn = 16000; double y = 0; unsigned rnd = 7 + run;
		for (int n = 0; n < na + nn; n++) {
			double v;
			rnd = rnd * 1103515245u + 12345u;
			if (n < na) { int d = sym[(int)(n * 4800.0 / 8000)]; v = d == 1 ? 3 : d == 0 ? 1 : d == 2 ? -1 : -3; if (inv) v = -v; }
			else v = ((int)(rnd >> 16) % 7001 - 3500) / 1000.0;	// no carrier: an FM receiver's noise, as loud as the signal
			y += 0.6 * (v - y);
			rnd = rnd * 1103515245u + 12345u;
			au[n] = (int16_t)(y * 2500 + ((int)(rnd >> 16) % 600) - 300);
			if (neg) au[n] = (int16_t)-au[n];
		}
		// the receiver works a chunk (7 frames, 140 ms) once the next one begins: what was cut off is decoded up to
		// 150 ms late, part voice, part noise. After that, eight frames at most (160 ms) before the noise is caught: it
		// takes six in a row, and about one noise frame in fifty decodes clean and starts the count again
		uint32_t v_end = 0, v_late = 0, active_after = 0; int heard = 0, late = cut ? 1200 : 0;
		for (int n = 0; n < na + nn; n += 80) {
			dstar_samples(au + n, na + nn - n < 80 ? na + nn - n : 80); tk += 840000; dstar_poll();
			if (dstar.active) heard = 1;
			if (n < na + late) v_end = dstar.voice;		// the voice played while the transmission was on
			if (n < na) v_late = dstar.voice;
			if (n >= na + (cut ? 8000 : 1600) && dstar.active) active_after++;	// still a call 200 ms after it ended (1 s with no end pattern)
		}
		uint32_t after = dstar.voice - v_end;
		char m[200], how[48] = "";
		if (cut) snprintf(how, sizeof how, ", cut off %d bits early, no end pattern", cut);
		snprintf(m, sizeof m, "%s%s%s: %u voice frames in the call, %u played from the noise%s after it (at most %d), call shown %s after",
			inv ? "inverted" : "normal", neg ? ", heard flipped" : "", how, (unsigned)v_late, (unsigned)after, cut ? " 150 ms or more" : "", cut ? 8 : 3,
			active_after ? "still" : "no more");
		CHECK(heard && v_late >= 120 && after <= (cut ? 8u : 3u) && !active_after, m);
	}
#ifndef VOICE_AMBE
	CHECK(!loud, "no AMBE voice in this build: every frame plays as silence");
#endif
	printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	return fails;
}
