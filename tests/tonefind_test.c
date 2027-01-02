// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: the CTCSS / DCS finder on the PC (make test): every tone and every code, synthesised as the flat
// discriminator audio at 8 kHz, alone, under noise and under "voice" (louder noise from 300 Hz up).
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "../src/tonefind.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int16_t buf[8000 * 4];
static double voice_state[2];
static double voice(void)		// noise through a rough 300 Hz high pass, as speech over the tone
{
	double x = (rand() % 20001 - 10000) / 10000.0;
	double y = x - voice_state[0] + 0.79 * voice_state[1];
	voice_state[0] = x; voice_state[1] = y;
	return y;
}
static void run(double secs) { tonefind_reset(); int n = (int)(secs * 8000); for (int i = 0; i < n; i += 256) tonefind_samples(buf + i, n - i < 256 ? n - i : 256); }
static void make_ctcss(double hz, double tone_amp, double voice_amp, double noise_amp)
{
	for (int i = 0; i < 8000 * 4; i++)
		buf[i] = (int16_t)(tone_amp * sin(2 * M_PI * hz * i / 8000.0) + voice_amp * voice() + noise_amp * (rand() % 2001 - 1000) / 1000.0);
}
static void make_dcs(int code, int inv, double amp, double voice_amp)
{
	uint32_t w = tonefind_dcs_word((uint16_t)code);
	double lp = 0;
	for (int i = 0; i < 8000 * 4; i++) {
		int bit = (int)(w >> ((int)(i * 134.4 / 8000.0) % 23) & 1) ^ inv;
		lp += ((bit ? amp : -amp) - lp) * 0.2;		// (the transmitter's low pass)
		buf[i] = (int16_t)(lp + voice_amp * voice() + 300);
	}
}

static int same_signal(int code_sent, int inv_sent, int code_got, int inv_got)	// the two names of one bit stream
{
	uint32_t a = tonefind_dcs_word((uint16_t)code_sent) ^ (inv_sent ? 0x7FFFFF : 0), b = tonefind_dcs_word((uint16_t)code_got) ^ (inv_got ? 0x7FFFFF : 0);
	for (int r = 0; r < 23; r++) { if (a == b) return 1; a = (a >> 1 | (a & 1) << 22) & 0x7FFFFF; }
	return 0;
}
int main(void)
{
	srand(3);
	CHECK(tonefind_dcs_word(023) == 0x763813, "the word of DCS 023: %06X", (unsigned)tonefind_dcs_word(023));
	// every CTCSS tone: alone, and at a tenth of the voice's level
	int alone = 0, under = 0, quick = 0;
	for (int t = 1; t <= 50; t++) {
		make_ctcss(tonefind_ctcss[t] / 10.0, 1500, 0, 100); run(1.1);
		if (tonefind.kind == 1 && tonefind.index == t) quick++;		// plain: one window
		else printf("  alone, 1 s: %.1f -> kind %d index %d\n", tonefind_ctcss[t] / 10.0, tonefind.kind, tonefind.index);
		run(2.1);
		if (tonefind.kind == 1 && tonefind.index == t) alone++;
		make_ctcss(tonefind_ctcss[t] / 10.0, 800, 6000, 300); run(3.1);
		if (tonefind.kind == 1 && tonefind.index == t) under++;
		else printf("  under voice: %.1f -> kind %d index %d share %d\n", tonefind_ctcss[t] / 10.0, tonefind.kind, tonefind.index, tonefind.share);
	}
	CHECK(quick == 50, "CTCSS alone in one second: %d of 50", quick);
	CHECK(alone == 50, "CTCSS alone: %d of 50", alone);
	CHECK(under == 50, "CTCSS under voice: %d of 50", under);
	// a tone 1 % off (a radio out of tune) is still the nearest one
	make_ctcss(88.5 * 1.008, 1500, 0, 100); run(2.1);
	CHECK(tonefind.kind == 1 && tonefind.value == 885, "88.5 Hz 0.8 %% high: %d", tonefind.value);
	// nothing: noise, voice alone, silence
	int falses = 0;
	for (int k = 0; k < 20; k++) { make_ctcss(100, 0, 6000, 300); run(4); if (tonefind.kind) falses++; }
	CHECK(falses == 0, "voice with no tone: %d false in 20", falses);
	for (int k = 0; k < 20; k++) { make_ctcss(100, 0, 0, 3000); run(4); if (tonefind.kind) falses++; }
	CHECK(falses == 0, "noise: %d false in 20", falses);
	// 1.8 (#220's tone finder): a tone that slides over bins (a talker's low voice) is not taken
	{ double ph = 0; for (int i = 0; i < 8000 * 4; i++) { double f = 670 + 6 * sin(2 * M_PI * 0.9 * i / 8000.0); ph += 2 * M_PI * f / 8000.0;
	    buf[i] = (int16_t)(1800 * sin(ph) + 300 * (rand() % 2001 - 1000) / 1000.0); }
	  run(4); CHECK(!tonefind.kind, "a wandering tone: kind %d index %d", tonefind.kind, tonefind.index); }
	for (int i = 0; i < 8000 * 4; i++) buf[i] = 0;
	run(4); CHECK(!tonefind.kind, "silence");
	// every DCS code, both ways round, alone and under voice
	int dn = 0, di = 0, dv = 0, alias = 0;
	for (int k = 0; k < 104; k++) {
		make_dcs(tonefind_dcs[k], 0, 1500, 0); run(1.5);
		if (tonefind.kind == 2 && same_signal(tonefind_dcs[k], 0, tonefind.value, tonefind.inverted)) dn++; else printf("  DCS %03o N -> kind %d %03o %d\n", tonefind_dcs[k], tonefind.kind, tonefind.value, tonefind.inverted);
		make_dcs(tonefind_dcs[k], 1, 1500, 0); run(1.5);
		if (tonefind.kind == 2 && same_signal(tonefind_dcs[k], 1, tonefind.value, tonefind.inverted)) { di++; if (!tonefind.inverted) alias++; } else printf("  DCS %03o I -> kind %d %03o %d\n", tonefind_dcs[k], tonefind.kind, tonefind.value, tonefind.inverted);
		make_dcs(tonefind_dcs[k], 0, 1000, 3000); run(3);
		if (tonefind.kind == 2 && same_signal(tonefind_dcs[k], 0, tonefind.value, tonefind.inverted)) dv++;
	}
	CHECK(dn == 104, "DCS normal: %d of 104", dn);
	CHECK(di == 104, "DCS inverted: %d of 104", di);
	printf("  (%d of the 104 inverted codes are another code the right way up)\n", alias);
	CHECK(dv >= 100, "DCS under voice: %d of 104", dv);
	make_dcs(023, 1, 1500, 0); run(1.5);
	CHECK(tonefind.kind == 2 && tonefind.value == 047 && !tonefind.inverted, "023 upside down is 047: %03o", tonefind.value);
	// 1.8: given the other name of the same bits, its right way up
	tonefind.kind = 2; tonefind.value = 047; tonefind.inverted = 0; tonefind_dcs_turn();
	CHECK(tonefind.kind == 2 && tonefind.value == 023 && !tonefind.inverted, "047 turned over is 023: %03o inv %d", tonefind.value, tonefind.inverted);
	tonefind_dcs_swap = 1; make_dcs(023, 1, 1500, 0); run(1.5);		// audio upside down, told so: 023 again
	CHECK(tonefind.kind == 2 && tonefind.value == 023 && !tonefind.inverted, "audio upside down, swap on: %03o", tonefind.value);
	tonefind_dcs_swap = 0;
	printf("%d checks, %d failed\n", checks, fails);
	return fails != 0;
}
