// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// D-STAR: the receiver keeps its lock through a long transmission. dstartx sends about 15 superframes of voice
// (tones and silence) with its header and text in the slow data, through 8 kHz audio (filtered, a little noise) into
// dstar.c, both polarities. The sync comes once a superframe, every third fsk4 frame of 672 symbols; between, the
// polarity used to be read from the slow data before the frame, so with some headers (JA1XYZ, IK0XYZ here) the sync
// was looked for upside down and the lock went every superframe or two. It may go only at the end now.
// 1.6: the same heard the other way up. The sync checks between went by a polarity that only frames beginning with a
// sync set, which D-STAR's never do: so +1, or another mode's, and a signal arriving flipped never found its second
// sync, so no voice played (two DM-32s). fsk4 now takes the polarity of the sync it locked on.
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
int main(void)
{
	static int16_t pcm[160]; static uint8_t sym[400000]; static int16_t au[700000];
	static const char *my[3] = { "N7WAV WX", "JA1XYZ WX", "IK0XYZ ID51" };
	for (int run = 0; run < 12; run++) {	// 1.6: runs 6-11 again with the audio the other way up (heard flipped)
		int neg = run >= 6, r6 = run % 6;
		int inv = r6 & 1; const char *txt = r6 < 4 ? "WaveX DM-32 hello" : "CQ CQ";
		dstar_tx_invert = inv;
		dstar_start(); uint32_t lost0 = fsk4_lost, sy0 = fsk4_syncs;
		dstartx_start(my[r6 / 2], "CQCQCQ", txt);
		int ns = 0, nf = 320;
		for (int f = 0; f < nf; f++) {
			for (int i = 0; i < 160; i++) pcm[i] = (f / 30) & 1 ? 0 : (int16_t)(7000 * sin(2 * M_PI * (220 + (f * 37 + run * 11) % 900) * (f * 160 + i) / 8000.0));
			dstartx_pcm(pcm, 160);
			if (f == nf - 4) dstartx_stop();
			for (int k = 0; k < 4; k++) dstartx_poll();
			uint8_t c[36]; int r;
			while ((r = dstartx_chunk(c))) { for (int i = 0; i < 36; i++) for (int j = 0; j < 4; j++) sym[ns++] = (c[i] >> (6 - 2 * j)) & 3; if (r == 2) break; }
		}
		for (int k = 0; k < 20; k++) { dstartx_poll(); uint8_t c[36]; while (dstartx_chunk(c)) for (int i = 0; i < 36; i++) for (int j = 0; j < 4; j++) sym[ns++] = (c[i] >> (6 - 2 * j)) & 3; }
		int na = (int)((double)ns * 8000 / 4800); double y = 0; unsigned rnd = 1 + run;
		for (int n = 0; n < na; n++) {
			int d = sym[(int)(n * 4800.0 / 8000)];
			double v = d == 1 ? 3 : d == 0 ? 1 : d == 2 ? -1 : -3;
			if (inv) v = -v;
			y += 0.6 * (v - y);
			rnd = rnd * 1103515245u + 12345u;
			au[n] = (int16_t)(y * 2500 + ((int)(rnd >> 16) % 600) - 300);
		}
		if (neg) for (int n = 0; n < na; n++) au[n] = (int16_t)-au[n];
		for (int n = 0; n < na; n += 80) { dstar_samples(au + n, na - n < 80 ? na - n : 80); tk += 840000; dstar_poll(); }
		char m[120];
		snprintf(m, sizeof m, "%s, %s, '%s': lock found %u times, lost %u", my[r6 / 2], inv ? (neg ? "inverted, heard flipped" : "inverted") : (neg ? "normal, heard flipped" : "normal"), txt,
			(unsigned)(fsk4_syncs - sy0), (unsigned)(fsk4_lost - lost0));
		CHECK(fsk4_lost - lost0 <= 1 && fsk4_syncs - sy0 == 1 && dstar.voice >= 300, m);
	}
#ifdef VOICE_AMBE
	CHECK(loud, "the voice is heard");
#else
	CHECK(!loud, "no AMBE voice in this build: every frame plays as silence");
#endif
	printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	return fails;
}
