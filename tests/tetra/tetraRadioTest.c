// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests for the TETRA receive monitor (src/tetra/monitor.c): the optional voice container is
// re-read before every decode, a slow decode counts an overrun and two in a row drop the next frame,
// and the full-rate channel decoder's Viterbi read is bounded. Everything here is made up.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#include "monitor.h"
#include "tetra_air.h"
#include "speech.h"
#include "../../src/tetra/monitor.c"

static int checks, failures;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

// ---- The board and codec stubs the monitor needs ----

static int voice_present = 1;
const char *codec_voice_status(void) { return voice_present ? "present" : "none"; }

static unsigned out_frames, out_samples, stop_calls;
void voice_out(const int16_t *pcm)
{
	(void)pcm;
	out_frames++;
	out_samples += 160;
}
void voice_stop(void) { stop_calls++; }

static uint32_t tick_now, tick_step;
uint32_t board_ticks(void) { return tick_now += tick_step; }

// ---- Helpers ----

static uint32_t rng_state = 0x12345678u;
static uint32_t rng_next(void)
{
	rng_state = rng_state * 1664525u + 1013904223u;
	return rng_state;
}

static uint8_t slot_bits[54];

static void fill_slot(unsigned seed)
{
	rng_state = 0x1000u + seed * 7919u;
	for (unsigned i = 0; i < sizeof slot_bits; i++)
		slot_bits[i] = (uint8_t)rng_next();
}

static void fill_tables(void)
{
	tetra_tables *t = (tetra_tables *)(uintptr_t)(CODEC_SLOT_LIMIT + GTV1_HEADER);
	for (int i = 0; i < 256; i++)
		for (int j = 0; j < 3; j++)
			t->lsp1[i][j] = (int16_t)(28500 - 5900 * j - i);
	for (int i = 0; i < 512; i++) {
		for (int j = 0; j < 3; j++)
			t->lsp2[i][j] = (int16_t)(10800 - 5900 * j - i);
		for (int j = 0; j < 4; j++)
			t->lsp3[i][j] = (int16_t)(-6900 - 5900 * j - i);
	}
	for (int i = 0; i < 64; i++) {
		t->gain[i][0] = (int16_t)(301 + i);
		t->gain[i][1] = (int16_t)(1790 - i);
	}
}

static void map_tables(void)
{
	void *p = mmap((void *)(uintptr_t)CODEC_SLOT_LIMIT, GTV1_SIZE, PROT_READ | PROT_WRITE,
		       MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
	if (p == MAP_FAILED) {
		perror("mmap codec slot");
		exit(1);
	}
	fill_tables();
}

static void receive_start(void)
{
	tetra_begin(1, 1, 500);
	rxstate.view.available = 1;
	rxstate.view.rate = 32000;
	rxstate.view.locked = 1;
	rxstate.decoder_rate = 32000;
	tetra_dmo_init(&rxstate.direct.call, NULL, NULL);
	rxstate.direct.call.on_slot = slot;
	rxstate.direct.call.ctx = &rxstate;
	rxstate.direct.call.in_call = 1;
}

// (1) The container goes away mid call: the next frame sees it, flushes and stays silent.
static void test_container_loss(void)
{
	voice_present = 1;
	map_tables();
	receive_start();
	tick_now = 0;
	tick_step = 0;
	for (int i = 0; i < 12; i++) {
		fill_slot((unsigned)i);
		slot(&rxstate, 1, slot_bits, 0);
		voice_step(&rxstate);
	}
	CHECK(out_samples > 0, "clear frames decode before the loss");
	unsigned frozen = out_samples;
	unsigned stops = stop_calls;

	voice_present = 0;			// Remove: the next frame must notice
	fill_slot(99);
	slot(&rxstate, 1, slot_bits, 0);
	voice_step(&rxstate);
	CHECK(!rxstate.voice_ok && rxstate.tables == 0, "loss clears voice_ok and the table pointer");
	CHECK(stop_calls == stops + 1, "loss flushes the queued audio once");
	frozen = out_samples;
	for (int i = 0; i < 20; i++) {
		fill_slot((unsigned)(100 + i));
		slot(&rxstate, 1, slot_bits, 0);
		voice_step(&rxstate);
	}
	CHECK(out_samples == frozen, "silent from the next frame after the loss");
}

// (2) A decode over the CK803S budget counts an overrun; two in a row drop the next frame, and the
// receiver keeps running.
static void test_cycle_bound(void)
{
	voice_present = 1;
	out_frames = out_samples = stop_calls = 0;
	receive_start();
	tick_now = 0;
	tick_step = 0;
	for (int i = 0; i < 5; i++) {
		fill_slot((unsigned)i);
		slot(&rxstate, 1, slot_bits, 0);
		voice_step(&rxstate);
	}
	CHECK(rxstate.overruns == 0 && rxstate.dropped == 0, "fast decodes count nothing");
	CHECK(out_samples == 5 * 2 * TETRA_FRAME, "every clear slot queued two frames (%u)", out_samples);

	for (int i = 0; i < 9; i++) {
		fill_slot((unsigned)(20 + i));
		slot(&rxstate, 1, slot_bits, 0);
		tick_step = TETRA_DECODE_LIMIT + 1;
		voice_step(&rxstate);
	}
	CHECK(rxstate.overruns == 6, "%u overruns, expected 6", rxstate.overruns);
	CHECK(rxstate.dropped == 3, "%u drops, expected 3", rxstate.dropped);
	CHECK(rxstate.view.overruns == 6 && rxstate.view.dropped == 3, "counts reach the screen");
	CHECK(out_samples == 11 * 2 * TETRA_FRAME, "only the six decoded slots queued audio (%u)", out_samples);
	CHECK(rxstate.consec == 0, "the drop resets the overrun run");
}

// (3) The channel decoder's Viterbi read stays inside its 432-bit buffer for every schedule and
// input: stolen and clear, random and all-zero, under ASan and UBSan.
static void test_air_bounds(void)
{
	tetra_air_work w;
	uint8_t in[54], out[274], bfi[2];

	memset(&w, 0, sizeof w);
	memset(in, 0, sizeof in);
	tetra_air_slot(in, 0, out, bfi, &w);
	CHECK(bfi[0] == bfi[1] && bfi[0] <= 1, "all-zero clear slot flags fit");
	tetra_air_slot(in, 1, out, bfi, &w);
	CHECK(bfi[0] == 1 && bfi[1] <= 1, "stolen slot always flags frame 1");

	rng_state = 0xA1B2C3D4u;
	for (int i = 0; i < 4000; i++) {
		int stolen = i & 1;
		for (unsigned j = 0; j < sizeof in; j++)
			in[j] = (uint8_t)rng_next();
		memset(out, 0xFF, sizeof out);
		memset(&w, 0, sizeof w);
		tetra_air_slot(in, stolen, out, bfi, &w);
		for (unsigned j = 0; j < sizeof out; j++)
			if (out[j] > 1) { CHECK(0, "out[%u] is not a bit", j); break; }
		CHECK(bfi[0] <= 1 && bfi[1] <= 1, "bfi flags fit");
		if (stolen) CHECK(bfi[0] == 1, "stolen slot flags frame 1");
	}
}

int main(void)
{
	test_container_loss();
	test_cycle_bound();
	test_air_bounds();
	printf("tetraRadioTest: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
