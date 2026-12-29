// SPDX-License-Identifier: GPL-3.0-or-later
// MDC-1200 through the real decoder (src/analog.c): a synthesized PTT ID burst
// (1200/1800 Hz at 1200 baud, built by mdc_tones) decodes through generated
// noise, and silence decodes nothing. No radio, no voice data.
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include "../src/analog.h"

static int fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } else printf("ok   %s\n", m); } while (0)

uint32_t board_ticks(void) { return 0; }

// deterministic noise (LCG), uniform in [-amp, amp]
static uint32_t rng = 0x12345678u;
static int noise(int amp)
{
	unsigned r = (rng = rng * 1103515245u + 12345u) >> 8;
	return (int)(r % (unsigned)(2 * amp + 1)) - amp;
}

#define AMP 12000
#define NAMP 1500
static int16_t buf[4096];
static int16_t quiet[4096];	// silence (zeroes)

// 208 tone bits: 20 samples carry 3 bits (6.667 samples a bit). Phase-continuous
// sine plus noise, flanked by noisy lead-in and flush.
static int synth(const uint8_t tones[26])
{
	int n = 0, s;
	for (s = 0; s < 800; s++) buf[n++] = (int16_t)noise(NAMP);
	double ph = 0.0;
	for (s = 0; s < 1387; s++) {
		int bit = (tones[((s * 3 / 20) >> 3)] >> ((s * 3 / 20) & 7)) & 1;
		ph += 6.283185307179586 * (bit ? 1200.0 : 1800.0) / 8000.0;
		double v = AMP * sin(ph) + noise(NAMP);
		buf[n++] = (int16_t)(v < -32768 ? -32768 : v > 32767 ? 32767 : v);
	}
	for (s = 0; s < 800; s++) buf[n++] = (int16_t)noise(NAMP);
	return n;
}

int main(void)
{
	uint8_t tones[26];
	CHECK(mdc_tones(0x01, 0x80, 0x1234, tones) == 208, "burst is 208 tone bits");
	an_clear();
	an_samples(buf, synth(tones));
	CHECK(an_heard.mdc_count == 1, "noisy burst heard once");
	CHECK(an_heard.mdc_op == 0x01 && an_heard.mdc_arg == 0x80, "op and arg kept");
	CHECK(an_heard.mdc_unit == 0x1234, "unit kept");
	uint32_t first = an_heard.seq;
	CHECK(mdc_tones(0x01, 0x00, 0xfedc, tones) == 208, "PTT end burst length");
	an_samples(buf, synth(tones));
	CHECK(an_heard.mdc_count == 2 && an_heard.mdc_unit == 0xfedc && an_heard.mdc_arg == 0, "PTT end replaces the first ID");
	CHECK(an_heard.seq != first, "second burst updates the display sequence");
	uint32_t before_clear = an_heard.seq;
	an_clear();
	CHECK(an_heard.seq != before_clear && an_heard.mdc_unit == 0, "clear updates the sequence and resets the ID");
	an_samples(quiet, 4096);
	CHECK(an_heard.mdc_count == 0, "silence hears no MDC");
	CHECK(an_heard.dtmf_count == 0, "silence hears no DTMF");
	return fails != 0;
}
