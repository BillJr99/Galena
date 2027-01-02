// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests for the TETRA receive monitor (src/tetra/monitor.c): the optional voice container is
// re-read before every decode, a slow decode counts an overrun and two in a row drop the next frame,
// trunked speech plays only after a clear resource for its usage marker and follows one call, and a
// call that stops sending flushes by timeout. The channel decoder is the no-tables stub, so every
// decoded frame is bad and nothing audible comes out.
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
#define CHECK0(c, what) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, what); } } while (0)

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

static void direct_start(void)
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

static void trunked_start(void)
{
	tetra_begin(0, 1, 500);
	rxstate.view.available = 1;
	rxstate.view.rate = 32000;
	rxstate.view.locked = 1;
	rxstate.decoder_rate = 32000;
	tetra_dl_init(&rxstate.trunk.dl, resource, &rxstate);
	rxstate.trunk.dl.on_slot = slot;
	rxstate.trunk.dl.res_ctx = &rxstate;
	CHECK(rxstate.trunk.dl.res_ctx == &rxstate && rxstate.trunk.dl.on_slot != NULL,
	      "both downlink callbacks get receiver_t, not the view");
}

static tetra_res_t res_setup(uint8_t um, uint32_t ssi, uint8_t enc)
{
	tetra_res_t r;

	memset(&r, 0, sizeof r);
	r.alloc = true;
	r.addr_type = 6;
	r.usage_marker = um;
	r.ssi = ssi;
	r.party = 7654321u;
	r.enc = enc;
	r.pdu = TETRA_D_SETUP;
	return r;
}

// (1) The container goes away mid call: the next frame sees it, flushes and stays silent.
static void test_container_loss(void)
{
	voice_present = 1;
	map_tables();
	direct_start();
	tick_now = tick_step = 0;
	for (int i = 0; i < 12; i++) {
		fill_slot((unsigned)i);
		slot(&rxstate, 1, slot_bits, 0);
		voice_step(&rxstate);
	}
	CHECK0(out_samples > 0, "clear frames decode before the loss");
	unsigned frozen = out_samples;
	unsigned stops = stop_calls;

	voice_present = 0;			// Remove: the next frame must notice
	fill_slot(99);
	slot(&rxstate, 1, slot_bits, 0);
	voice_step(&rxstate);
	CHECK0(!rxstate.voice_ok && rxstate.tables == 0, "loss clears voice_ok and the table pointer");
	CHECK0(stop_calls == stops + 1, "loss flushes the queued audio once");
	frozen = out_samples;
	for (int i = 0; i < 20; i++) {
		fill_slot((unsigned)(100 + i));
		slot(&rxstate, 1, slot_bits, 0);
		voice_step(&rxstate);
	}
	CHECK0(out_samples == frozen, "silent from the next frame after the loss");
}

// (2) A decode over the CK803S budget counts an overrun; two in a row drop the next frame, and the
// receiver keeps running.
static void test_cycle_bound(void)
{
	voice_present = 1;
	out_frames = out_samples = stop_calls = 0;
	direct_start();
	tick_now = tick_step = 0;
	for (int i = 0; i < 5; i++) {
		fill_slot((unsigned)i);
		slot(&rxstate, 1, slot_bits, 0);
		voice_step(&rxstate);
	}
	CHECK0(rxstate.overruns == 0 && rxstate.dropped == 0, "fast decodes count nothing");
	CHECK(out_samples == 5 * 2 * TETRA_FRAME, "every clear slot queued two frames (%u)", out_samples);

	for (int i = 0; i < 9; i++) {
		fill_slot((unsigned)(20 + i));
		slot(&rxstate, 1, slot_bits, 0);
		tick_step = TETRA_DECODE_LIMIT + 1;
		voice_step(&rxstate);
	}
	CHECK(rxstate.overruns == 6, "%u overruns, expected 6", rxstate.overruns);
	CHECK(rxstate.dropped == 3, "%u drops, expected 3", rxstate.dropped);
	CHECK0(rxstate.view.overruns == 6 && rxstate.view.dropped == 3, "counts reach the screen");
	CHECK(out_samples == 11 * 2 * TETRA_FRAME, "only the six decoded slots queued audio (%u)", out_samples);
	CHECK0(rxstate.consec == 0, "the drop resets the overrun run");
}

// (3) Trunked: unknown usage markers stay silent, the first clear resource opens one call, other
// timeslots never mix into its decoder, D-RELEASE and a slot timeout close it.
static void test_trunked_policy(void)
{
	tetra_res_t r;

	voice_present = 1;
	out_frames = out_samples = stop_calls = 0;
	map_tables();
	trunked_start();
	tick_now = tick_step = 0;

	fill_slot(1);
	slot(&rxstate, 5, slot_bits, 0);
	CHECK0(!rxstate.slot_pending, "trunked slot before any resource stays unknown and silent");

	r = res_setup(5, 1000, 0);
	resource(&rxstate, &r);
	CHECK0(rxstate.um_clear[5] == 1, "a clear resource confirms usage marker 5");
	slot(&rxstate, 5, slot_bits, 0);
	CHECK0(rxstate.slot_pending && rxstate.follow_um == 5, "confirmed slot is kept and followed");
	voice_step(&rxstate);
	CHECK0(rxstate.speaking, "followed call feeds the decoder");

	// A second call on another timeslot gets a clear grant too, but must not mix in.
	r = res_setup(6, 2000, 0);
	resource(&rxstate, &r);
	fill_slot(2);
	slot(&rxstate, 6, slot_bits, 0);
	CHECK0(!rxstate.slot_pending && rxstate.follow_um == 5, "the second call is ignored");
	voice_step(&rxstate);
	CHECK0(rxstate.follow_um == 5, "still following the first call");

	// An encrypted resource for the followed marker closes it.
	r = res_setup(5, 1000, 1);
	resource(&rxstate, &r);
	CHECK0(!rxstate.um_clear[5], "an encrypted resource withdraws the clear grant");
	voice_step(&rxstate);
	CHECK0(!rxstate.slot_pending && !rxstate.speaking, "encrypted call flushes");

	// Clear again, then the call ends: no slot for the followed marker within the timeout.
	r = res_setup(5, 1000, 0);
	resource(&rxstate, &r);
	fill_slot(3);
	slot(&rxstate, 5, slot_bits, 0);
	voice_step(&rxstate);
	CHECK0(rxstate.follow_um == 5 && rxstate.speaking, "call resumes");
	stop_calls = 0;
	tick_now += TETRA_SLOT_TIMEOUT + 1;
	voice_step(&rxstate);
	CHECK0(rxstate.follow_um == 0xFF, "slot timeout releases the call");
	CHECK0(stop_calls == 1, "slot timeout flushes the speaker");

	// After the timeout the same usage marker is unknown again until a fresh clear resource.
	fill_slot(4);
	slot(&rxstate, 5, slot_bits, 0);
	CHECK0(!rxstate.slot_pending, "a stale usage marker does not play after the timeout");

	// D-RELEASE closes a live call even with the cell still locked.
	r = res_setup(5, 1000, 0);
	resource(&rxstate, &r);
	fill_slot(5);
	slot(&rxstate, 5, slot_bits, 0);
	voice_step(&rxstate);
	CHECK0(rxstate.follow_um == 5 && rxstate.speaking, "call up for release");
	memset(&r, 0, sizeof r);
	r.pdu = TETRA_D_RELEASE;
	r.ssi = 1000;
	resource(&rxstate, &r);
	CHECK0(rxstate.follow_um == 0xFF && !rxstate.speaking, "D-RELEASE releases and flushes");
}

// (4) With no channel tables shipped, the stub flags every frame bad and the speech path stays at
// zero: signalling keeps working, no voice ever plays.
static void test_stub_silence(void)
{
	tetra_air_work w;
	tetra_speech sp;
	uint8_t in[54], out[274], bfi[2];

	memset(in, 0xA5, sizeof in);
	memset(out, 0xFF, sizeof out);
	memset(&w, 0, sizeof w);
	tetra_air_slot(in, 0, out, bfi, &w);
	CHECK0(bfi[0] == 1 && bfi[1] == 1, "stub flags both frames bad");
	for (unsigned i = 0; i < sizeof out; i++)
		CHECK0(out[i] == 0, "stub emits no bits");
	memset(&sp, 0, sizeof sp);
	for (int i = 0; i < 8; i++)
		tetra_speech_frame(&sp, SPEECH_BAD, NULL, NULL);
	for (int i = 0; i < TETRA_FRAME; i++)
		CHECK0(sp.pcm[i] == 0, "bad frames without tables stay silent");
}

int main(void)
{
	test_container_loss();
	test_cycle_bound();
	test_trunked_policy();
	test_stub_silence();
	printf("tetraRadioTest: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
