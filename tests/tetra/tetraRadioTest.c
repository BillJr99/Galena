// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests for the TETRA receive path: the optional voice container is re-read before every
// decode, a slow decode counts an overrun and two in a row drop the next frame, trunked speech plays
// only after a clear resource for its usage marker and follows one call, a call that stops sending
// flushes by timeout, and the clean channel decoder round-trips made-up frames through an encoder
// built from the same formulas (no real tables).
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
	CHECK(stop_calls == stops + 1, "%u stops, expected one more", stop_calls - stops);
	frozen = out_samples;
	for (int i = 0; i < 20; i++) {
		fill_slot((unsigned)(100 + i));
		slot(&rxstate, 1, slot_bits, 0);
		voice_step(&rxstate);
	}
	CHECK(out_samples == frozen, "%u samples after loss, expected %u", out_samples, frozen);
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
	CHECK(out_samples == 5 * 2 * TETRA_FRAME, "%u samples, expected %u", out_samples,
	      5 * 2 * TETRA_FRAME);

	for (int i = 0; i < 9; i++) {
		fill_slot((unsigned)(20 + i));
		slot(&rxstate, 1, slot_bits, 0);
		tick_step = TETRA_DECODE_LIMIT + 1;
		voice_step(&rxstate);
	}
	CHECK(rxstate.overruns == 6, "%u overruns, expected 6", rxstate.overruns);
	CHECK(rxstate.dropped == 3, "%u drops, expected 3", rxstate.dropped);
	CHECK(rxstate.view.overruns == 6 && rxstate.view.dropped == 3, "counts reach the screen");
	CHECK(out_samples == 11 * 2 * TETRA_FRAME, "%u samples, expected %u", out_samples,
	      11 * 2 * TETRA_FRAME);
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
	CHECK(rxstate.slot_pending && rxstate.follow_um == 5, "confirmed slot kept and followed");
	voice_step(&rxstate);
	CHECK0(rxstate.speaking, "followed call feeds the decoder");

	// A second call on another timeslot gets a clear grant too, but must not mix in.
	r = res_setup(6, 2000, 0);
	resource(&rxstate, &r);
	fill_slot(2);
	slot(&rxstate, 6, slot_bits, 0);
	CHECK(!rxstate.slot_pending && rxstate.follow_um == 5, "the second call is ignored");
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
	CHECK(rxstate.follow_um == 5 && rxstate.speaking, "call resumes");
	stop_calls = 0;
	tick_now += TETRA_SLOT_TIMEOUT + 1;
	voice_step(&rxstate);
	CHECK0(rxstate.follow_um == 0xFF, "slot timeout releases the call");
	CHECK(stop_calls == 1, "%u stops, expected 1", stop_calls);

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
	CHECK(rxstate.follow_um == 5 && rxstate.speaking, "call up for release");
	memset(&r, 0, sizeof r);
	r.pdu = TETRA_D_RELEASE;
	r.ssi = 1000;
	resource(&rxstate, &r);
	CHECK0(rxstate.follow_um == 0xFF && !rxstate.speaking, "D-RELEASE releases and flushes");
}

// ---- Round trip through an encoder built from the same clause formulas ----

static const uint8_t T_C0[51] = {
	35, 36, 37, 38, 39, 40, 41, 42, 43, 47, 48, 56, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 74, 75,
	83, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 101, 102, 110, 115, 116, 117, 118, 119, 120, 121,
	122, 123, 124, 128, 129, 137};
static const uint8_t T_C1[56] = {
	58, 85, 112, 54, 81, 108, 135, 50, 77, 104, 131, 45, 72, 99, 126, 55, 82, 109, 136, 5, 13, 34, 8,
	16, 17, 22, 23, 24, 25, 26, 6, 14, 7, 15, 60, 87, 114, 46, 73, 100, 127, 44, 71, 98, 125, 33,
	49, 76, 103, 130, 59, 86, 113, 57, 84, 111};
static const uint8_t T_C2[30] = {
	18, 19, 20, 21, 31, 32, 53, 80, 107, 134, 1, 2, 3, 4, 9, 10, 11, 12, 27, 28, 29, 30, 52, 79,
	106, 133, 51, 78, 105, 132};
static const uint8_t T_P12[3] = {1, 2, 4};
static const uint8_t T_P18[9] = {1, 2, 3, 4, 5, 7, 8, 10, 11};
static const uint8_t T_P17[17] = {1, 2, 3, 4, 5, 7, 8, 10, 11, 13, 14, 16, 17, 19, 20, 22, 23};
static const uint8_t T_TAPS[3] = {0x1F, 0x1B, 0x15};

static int t_parity(uint8_t v)
{
	v ^= (uint8_t)(v >> 4);
	v ^= (uint8_t)(v >> 2);
	v ^= (uint8_t)(v >> 1);
	return v & 1;
}

static int t_k(const uint8_t *p, int t, int period, int j)
{
	int block = (j - 1) / t;
	return period * block + p[(j - 1) - t * block];
}

static uint8_t t_crc(const uint8_t *bits, int len, int degree, uint8_t low)
{
	uint8_t top = (uint8_t)(1u << (degree - 1)), mask = (uint8_t)((1u << degree) - 1u), reg = 0;

	for (int i = len - 1; i >= 0; i--) {
		int fb = ((reg & top) != 0) != ((bits[i] & 1u) != 0);

		reg = (uint8_t)((reg << 1) & mask);
		if (fb) reg ^= low;
	}
	return reg;
}

// Gather B-order frames back into class-grouped type-1 order.
static void t_gather(const uint8_t *frames, int nframes, uint8_t *type1)
{
	const uint8_t *tab[3] = {T_C0, T_C1, T_C2};
	int count[3] = {51, 56, 30}, o = 0;

	for (int cls = 0; cls < 3; cls++)
		for (int bit = 0; bit < count[cls]; bit++)
			for (int f = 0; f < nframes; f++)
				type1[o++] = frames[f * 137 + tab[cls][bit] - 1];
}

static void t_encode(const uint8_t *frames, int stolen, uint8_t out[54], int errs)
{
	int class0 = stolen ? 51 : 102, class1 = stolen ? 56 : 112, class2 = stolen ? 30 : 60;
	int parity = stolen ? 4 : 8, coded = stolen ? 216 : 432;
	int nframes = stolen ? 1 : 2, nbits = class1 + class2 + parity + 4;
	uint8_t type1[274], inp[184], mother[552], assembled[432];
	int state = 0, c1_coded = class1 * 3 / 2, c2_coded = coded - class0 - c1_coded;

	t_gather(stolen ? frames + 137 : frames, nframes, type1);
	memcpy(inp, type1 + class0, class1 + class2);
	if (!stolen) {
		uint8_t crc = t_crc(type1 + class0 + class1, 60, 7, 0x09);

		for (int i = 0; i < 7; i++) inp[class1 + 60 + i] = (crc >> i) & 1u;
		inp[class1 + 67] = 0;
		for (int i = 0; i < 67; i++) inp[class1 + 67] ^= inp[class1 + i] & 1u;
	} else {
		uint8_t crc = t_crc(type1 + class0 + class1, 30, 4, 0x03);

		for (int i = 0; i < 4; i++) inp[class1 + 30 + i] = (crc >> i) & 1u;
	}
	for (int i = class1 + class2 + parity; i < nbits; i++) inp[i] = 0;

	for (int n = 1; n <= nbits; n++) {
		int bit = inp[n - 1] & 1u;
		unsigned inv = (unsigned)((bit << 4) | state);

		for (int l = 0; l < 3; l++)
			mother[(n - 1) * 3 + l] = (uint8_t)t_parity((uint8_t)(inv & T_TAPS[l]));
		state = (bit << 3) | (state >> 1);
	}
	memcpy(assembled, type1, class0);
	for (int j = 1; j <= c1_coded; j++)
		assembled[class0 + j - 1] = mother[t_k(T_P12, 3, 6, j) - 1];
	for (int j = 1; j <= c2_coded; j++)
		assembled[class0 + c1_coded + j - 1] = mother[class1 * 3 + t_k(stolen ? T_P17 : T_P18,
					       stolen ? 17 : 9, stolen ? 24 : 12, j) - 1];
	if (errs > 0) {
		rng_state = 0xEED000u + (uint32_t)errs * 977u;
		for (int k = 0; k < errs; k++) {
			int at = class0 + (int)(rng_next() % (unsigned)(coded - class0));

			assembled[at] ^= 1u;
		}
	}

	memset(out, 0, 54);
	if (!stolen) {
		for (int col = 0; col < 18; col++)
			for (int line = 0; line < 24; line++) {
				int bit = assembled[line * 18 + col];

				out[(col * 24 + line) >> 3] |= (uint8_t)(bit << (7 - ((col * 24 + line) & 7)));
			}
	} else {
		for (int i = 0; i < 216; i++) {
			int at = 216 + (101 * (i + 1)) % 216, bit = assembled[i];

			out[at >> 3] |= (uint8_t)(bit << (7 - (at & 7)));
		}
	}
}

static void test_round_trip(void)
{
	tetra_air_work w;
	uint8_t frames[274], packed[54], got[274], bfi[2];
	int good = 0;

	rng_state = 0xABCDEF01u;
	for (int trial = 0; trial < 20; trial++) {
		for (int i = 0; i < 274; i++) frames[i] = (uint8_t)(rng_next() >> 31);
		t_encode(frames, 0, packed, 0);
		memset(&w, 0, sizeof w);
		tetra_air_slot(packed, 0, got, bfi, &w);
		if (!bfi[0] && !bfi[1] && !memcmp(got, frames, 274)) good++;
		else {
			printf("full trial %d: bfi %u %u first diff %d\n", trial, bfi[0], bfi[1],
			       memcmp(got, frames, 274) ? (int)(memcmp(got, frames, 274)) : 0);
			break;
		}
	}
	CHECK(good == 20, "%d of 20 full slots round trip", good);

	// Stolen: frame 1 is signalling, frame 2 carries the speech.
	for (int i = 0; i < 137; i++) frames[i] = 0;
	for (int i = 137; i < 274; i++) frames[i] = (uint8_t)(rng_next() >> 31);
	t_encode(frames, 1, packed, 0);
	memset(&w, 0, sizeof w);
	tetra_air_slot(packed, 1, got, bfi, &w);
	CHECK0(bfi[0] == 1 && bfi[1] == 0, "stolen slot flags frame 1 and decodes frame 2");
	CHECK(memcmp(got, frames, 274) == 0, "stolen frame 2 round trips");

	// One to four bit errors in the coded part are corrected.
	for (int n = 1; n <= 4; n++) {
		t_encode(frames, 0, packed, n);
		memset(&w, 0, sizeof w);
		tetra_air_slot(packed, 0, got, bfi, &w);
		CHECK0(!bfi[0] && !bfi[1], "coded errors corrected");
		CHECK(memcmp(got, frames, 274) == 0, "corrected slot matches the original");
	}

	// A corrupted slot is refused: the CRC and the re-encode check fail.
	t_encode(frames, 0, packed, 80);
	memset(&w, 0, sizeof w);
	tetra_air_slot(packed, 0, got, bfi, &w);
	CHECK0(bfi[0] && bfi[1], "corrupted slot is flagged bad");

	// Stolen with a couple of coded errors still recovers frame 2.
	for (int i = 0; i < 137; i++) frames[i] = 0;
	for (int i = 137; i < 274; i++) frames[i] = (uint8_t)(rng_next() >> 31);
	t_encode(frames, 1, packed, 2);
	memset(&w, 0, sizeof w);
	tetra_air_slot(packed, 1, got, bfi, &w);
	CHECK0(bfi[0] == 1 && bfi[1] == 0, "stolen coded errors corrected");
	CHECK(memcmp(got + 137, frames + 137, 137) == 0, "corrected stolen frame matches");
}

// (4) A clear mark lives only while its evidence does: 1 s after the grant, 200 ms after the
// last slot, cleared all at once on sync loss, and a tick wrap cannot revive one.
static void test_mark_expiry(void)
{
	tetra_res_t r;

	voice_present = 1;
	out_frames = out_samples = stop_calls = 0;
	map_tables();
	trunked_start();
	tick_now = tick_step = 0;

	// A grant with no slot expires after 1 s.
	r = res_setup(7, 3000, 0);
	resource(&rxstate, &r);
	tick_now += TETRA_GRANT_TIMEOUT + 1;
	fill_slot(1);
	slot(&rxstate, 7, slot_bits, 0);
	CHECK0(!rxstate.slot_pending, "grant with no slot for 1 s expires");

	// A slot refreshes its own marker; 200 ms without a slot ends it.
	fill_slot(2);
	slot(&rxstate, 7, slot_bits, 0);      // grant is gone: still silent
	CHECK0(!rxstate.slot_pending, "expired grant does not take a slot");
	r = res_setup(7, 3000, 0);
	resource(&rxstate, &r);
	slot(&rxstate, 7, slot_bits, 0);
	CHECK(rxstate.slot_pending && rxstate.follow_um == 7, "fresh grant takes a slot");
	voice_step(&rxstate);
	tick_now += TETRA_SLOT_TIMEOUT + 1;
	fill_slot(3);
	slot(&rxstate, 7, slot_bits, 0);
	CHECK0(!rxstate.slot_pending, "marker with no slot for 200 ms expires");

	// Sync loss clears every mark, so a stale marker cannot play after re-locking.
	r = res_setup(5, 1000, 0);
	resource(&rxstate, &r);
	CHECK0(rxstate.um_clear[5] == 1, "mark set before sync loss");
	rxstate.view.locked = 0;
	voice_step(&rxstate);
	CHECK0(rxstate.um_clear[5] == 0 && rxstate.follow_um == 0xFF, "sync loss clears all marks");
	rxstate.view.locked = 1;
	fill_slot(4);
	slot(&rxstate, 5, slot_bits, 0);
	CHECK0(!rxstate.slot_pending, "stale mark stays silent after re-lock");

	// Tick wrap: a mark made just before the wrap stays young just after it.
	tick_now = 0xFFFFFFF0u;
	r = res_setup(8, 4000, 0);
	resource(&rxstate, &r);
	tick_now = 0x10u;                     // wrapped, age 0x20 ticks
	fill_slot(5);
	slot(&rxstate, 8, slot_bits, 0);
	CHECK(rxstate.slot_pending, "tick wrap does not expire a fresh mark");
	voice_step(&rxstate);
	tick_now = 0x10u + TETRA_SLOT_TIMEOUT + 1;
	fill_slot(6);
	slot(&rxstate, 8, slot_bits, 0);
	CHECK0(!rxstate.slot_pending, "wrap-safe age still expires after 200 ms");
}

// (5) D-RELEASE ends only the matching call, and another call's encryption does not cut a clear
// followed call.
static void test_release_identity(void)
{
	tetra_res_t r;

	voice_present = 1;
	out_frames = out_samples = stop_calls = 0;
	map_tables();
	trunked_start();
	tick_now = tick_step = 0;

	r = res_setup(5, 1000, 0);
	r.call_id = 111;
	resource(&rxstate, &r);
	fill_slot(1);
	slot(&rxstate, 5, slot_bits, 0);
	voice_step(&rxstate);
	CHECK(rxstate.follow_um == 5 && rxstate.speaking, "followed call 111 on marker 5");

	r = res_setup(6, 2000, 0);
	r.call_id = 222;
	resource(&rxstate, &r);
	memset(&r, 0, sizeof r);
	r.pdu = TETRA_D_RELEASE;
	r.call_id = 222;
	r.ssi = 2000;
	resource(&rxstate, &r);
	CHECK(rxstate.follow_um == 5 && rxstate.um_clear[5] == 1, "another call's release changes nothing");

	// The other call's encrypted grant must not cut the followed clear call (F5).
	r = res_setup(6, 2000, 1);
	resource(&rxstate, &r);
	CHECK0(rxstate.view.encrypted, "screen still shows the network's encryption");
	fill_slot(2);
	slot(&rxstate, 5, slot_bits, 0);
	voice_step(&rxstate);
	CHECK(rxstate.follow_um == 5 && rxstate.um_clear[5] == 1, "followed clear call survives another's encryption");

	// An encrypted re-grant of the followed marker silences it at once.
	stop_calls = 0;
	r = res_setup(5, 1000, 1);
	resource(&rxstate, &r);
	voice_step(&rxstate);
	CHECK0(rxstate.follow_um == 0xFF && !rxstate.speaking, "encrypted re-grant silences the call");
	CHECK(stop_calls == 1, "%u stops, expected 1", stop_calls);

	// Release with no usable identity clears everything (silent side).
	r = res_setup(5, 1000, 0);
	resource(&rxstate, &r);
	fill_slot(3);
	slot(&rxstate, 5, slot_bits, 0);
	voice_step(&rxstate);
	memset(&r, 0, sizeof r);
	r.pdu = TETRA_D_RELEASE;
	resource(&rxstate, &r);
	CHECK0(rxstate.follow_um == 0xFF && !rxstate.um_clear[5], "identity-less release clears all marks");
}

// (6) Lock loss drops a pending slot, and leaving while speaking stops the speaker once.
static void test_lock_and_leave(void)
{
	voice_present = 1;
	out_frames = out_samples = stop_calls = 0;
	direct_start();
	tick_now = tick_step = 0;
	fill_slot(1);
	slot(&rxstate, 1, slot_bits, 0);
	voice_step(&rxstate);
	CHECK0(rxstate.speaking, "direct call playing");

	fill_slot(2);
	slot(&rxstate, 1, slot_bits, 0);
	CHECK0(rxstate.slot_pending, "slot waiting across lock loss");
	unsigned stops = stop_calls;
	rxstate.view.locked = 0;
	voice_step(&rxstate);
	CHECK0(!rxstate.slot_pending && !rxstate.speaking, "lock loss drops the pending slot");
	CHECK(stop_calls == stops + 1, "%u stops on lock loss, expected 1", stop_calls - stops);

	tetra_begin(1, 1, 500);
	rxstate.view.available = 1;
	rxstate.view.rate = 32000;
	rxstate.view.locked = 1;
	rxstate.decoder_rate = 32000;
	tetra_dmo_init(&rxstate.direct.call, NULL, NULL);
	rxstate.direct.call.on_slot = slot;
	rxstate.direct.call.ctx = &rxstate;
	rxstate.direct.call.in_call = 1;
	fill_slot(3);
	slot(&rxstate, 1, slot_bits, 0);
	voice_step(&rxstate);
	stops = stop_calls;
	tetra_end();
	CHECK(stop_calls == stops + 1, "%u stops on leave, expected 1", stop_calls - stops);
	CHECK0(!rxstate.speaking && rxstate.pend_n == 0 && rxstate.slot_pending == 0, "leave flushes the queue");
}

// (7) tetra_end() must not touch shared RAM while another receiver owns it.
static void test_end_foreign_owner(void)
{
	static uint8_t before[DVMEM_N];

	dvmem_owner = DV_M17;
	for (unsigned i = 0; i < DVMEM_N; i++) dvmem[i] = (uint8_t)(i * 7u + 1u);
	memcpy(before, dvmem, sizeof before);
	stop_calls = 0;
	tetra_end();
	CHECK0(dvmem_owner == DV_M17, "tetra_end leaves a foreign owner alone");
	CHECK(memcmp(before, dvmem, sizeof before) == 0, "dvmem bytes unchanged for a foreign owner");
	CHECK0(stop_calls == 0, "a foreign owner is not stopped");
	dvmem_owner = DV_NONE;
}

// (8) A TETRA SSI is 24 bits: a full-width SSI matches, and two SSIs that share the low 16 bits
// are different calls.
static void test_ssi_identity(void)
{
	tetra_res_t r;

	voice_present = 1;
	out_frames = out_samples = stop_calls = 0;
	map_tables();
	trunked_start();
	tick_now = tick_step = 0;

	r = res_setup(5, 0x123456u, 0);
	resource(&rxstate, &r);
	fill_slot(1);
	slot(&rxstate, 5, slot_bits, 0);
	voice_step(&rxstate);
	CHECK(rxstate.follow_um == 5 && rxstate.speaking, "full-width SSI grant follows");
	memset(&r, 0, sizeof r);
	r.pdu = TETRA_D_RELEASE;
	r.ssi = 0x123456u;
	resource(&rxstate, &r);
	CHECK0(rxstate.follow_um == 0xFF, "release by the same full-width SSI matches");

	// Two different calls whose SSI low halves are equal must not be confused.
	voice_present = 1;
	r = res_setup(5, 0x010005u, 0);
	resource(&rxstate, &r);
	r = res_setup(6, 0x020005u, 0);
	resource(&rxstate, &r);
	fill_slot(2);
	slot(&rxstate, 5, slot_bits, 0);
	voice_step(&rxstate);
	memset(&r, 0, sizeof r);
	r.pdu = TETRA_D_RELEASE;
	r.ssi = 0x020005u;
	resource(&rxstate, &r);
	CHECK(rxstate.follow_um == 5 && rxstate.um_clear[5] == 1, "the aliased SSI release leaves the other call");
	CHECK0(rxstate.um_clear[6] == 0, "the matching SSI clears its own mark");
}

int main(void)
{
	test_container_loss();
	test_cycle_bound();
	test_trunked_policy();
	test_mark_expiry();
	test_release_identity();
	test_lock_and_leave();
	test_end_foreign_owner();
	test_ssi_identity();
	test_round_trip();
	printf("tetraRadioTest: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
