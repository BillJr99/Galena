// SPDX-License-Identifier: GPL-3.0-or-later
// Bounds and sanitizer test for the Capacity Plus, Hytera XPT and Connect Plus control decoders
// (src/t3.c with src/capplus.c and src/conplus.c), receive only. Test only: every block below is made
// up from a fixed seed; no real system's traffic and no manufacturer code.
//
// The engine keeps its two status assemblers in the shared digital voice RAM (dvmem.h). That memory
// is declared weak there, so a host link would keep another receiver's copy beside it: this test
// defines it once, as one struct with a guard array either side of it and dvmem reached by the name
// the firmware uses. ASan sees a write past dvmem itself, the guards see one that lands just outside
// it, and the rest of dvmem (past the engine's part) is left at 0xA5 to catch a write that stays
// inside dvmem but belongs to no decoder. UBSan sees a shift or an index the compiler cannot prove.
//
//   gcc -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Isrc \
//       -o build/trunk_fuzz_test tests/trunk_fuzz_test.c src/t3.c src/conplus.c src/capplus.c && ./build/trunk_fuzz_test
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define DVMEM_STORAGE				// the real buffer lives here, not in a host receiver's copy
#include "../src/dvmem.h"			// DVMEM_N, DV_CAPPLUS, dvmem_owner
#include "../src/t3.h"
#include "../src/capplus.h"

// src/t3.c reaches the assembler as cap_seg = dvmem, a cap_seg_t { uint8_t open, len, rest;
// uint32_t ms; uint8_t d[CAP_SEG_MAX]; }, and indexes cap_seg[0] and cap_seg[1]. Those are the only
// bytes the decoder may touch; everything else in dvmem must stay as it was.
typedef struct {
	uint8_t open, len, rest;
	uint32_t ms;
	uint8_t d[CAP_SEG_MAX];
} seg_t;
#define SEGS (2u * sizeof(seg_t))
#define POISON 0xA5u

// One array holds the whole window: GUARD bytes, then the DVMEM_N the engine sees, then GUARD more.
// The linker places dvmem at the middle of it (--defsym in the Makefile rule), so a write one byte
// past the engine's RAM lands in the tail guard and a write before it in the head guard. ASan still
// sees any read or write outside the array itself.
#define GUARD 64
uint8_t window[2 * GUARD + DVMEM_N] __attribute__((used));
uint8_t dvmem_owner;

static int fails, checks, tx_asked;
static const char *scenario = "";
#define CHECK(c, m) do { checks++; if (!(c)) { printf("FAIL %s: %s\n", scenario, m); fails++; } } while (0)

// A transmit is never a thing this code may ask for: nothing here keys a radio, so any call to a
// transmitter entry point would be the fault the whole card exists to find.
void rf_tx_on(void) { tx_asked++; }
void radio_ptt(int down) { (void)down; tx_asked++; }

// ---- a fixed-seed generator: every input below is reproducible ----
static uint32_t rng_state;
static void rng_seed(uint32_t s) { rng_state = s; }
static uint32_t rng_next(void) { rng_state = rng_state * 1664525u + 1013904223u; return rng_state; }
static uint8_t rng_byte(void) { return (uint8_t)(rng_next() >> 24); }

static void put(uint8_t *b, int from, int n, uint32_t v)
{
	for (int i = 0; i < n; i++) {
		int p = from + i, bit = (v >> (n - 1 - i)) & 1;
		if (bit) b[p >> 3] |= (uint8_t)(0x80 >> (p & 7));
		else b[p >> 3] &= (uint8_t)~(0x80 >> (p & 7));
	}
}

// ---- the site's repeater table ----
static uint32_t table_hz[CAP_REP_MAX];

static uint32_t plan_base, plan_first;
static uint8_t plan_code = 3;				// the PC plan's spacing code (12.5 kHz)
static uint32_t start_hz;				// the frequency the engine was started on

// What src/t3.c's lookup() answers for a repeater number: the zone table it was given by t3_reps,
// else the PC plan's raster (src/t3.c: sp_hz10 code 3 is 12.5 kHz).
static uint32_t plan_hz(uint32_t ch)
{
	static const uint16_t sp_hz10[8] = { 500, 625, 1000, 1250, 1500, 2000, 2500, 3000 };
	uint32_t hz = 0;
	if (ch >= 1 && ch <= CAP_REP_MAX && table_hz[ch - 1]) hz = table_hz[ch - 1];
	else if (plan_base && ch >= plan_first) hz = plan_base + (ch - plan_first) * sp_hz10[plan_code] * 10u;
	return hz;
}

static void reset_table(void)
{
	memset(table_hz, 0, sizeof table_hz);		// the model of what t3_reps() gave the engine
}

// The memory the engine may write: the guards either side of dvmem, and the bytes of dvmem past its
// own status assemblers, all of which hold the poison pattern.
static void mem_clear(void)
{
	memset(window, 0, sizeof window);			// both guards start zeroed
	memset((uint8_t *)dvmem, POISON, DVMEM_N);		// and the engine's RAM holds the poison
	dvmem_owner = DV_NONE;
}

static const char *fault;

// Nothing is where it should be until every byte of dvmem outside the engine's own assemblers is
// back to the poison pattern, and both guards are intact. Returns 1 while it is clean.
static int mem_clean(void)
{
	uint8_t *m = (uint8_t *)dvmem;				// == window + GUARD, by --defsym
	for (int i = 0; i < GUARD; i++) if (window[i]) { fault = "the guard just below dvmem"; return 0; }
	for (int i = 0; i < GUARD; i++) if (window[GUARD + DVMEM_N + i]) { fault = "the guard just above dvmem"; return 0; }
	for (unsigned i = SEGS; i < DVMEM_N; i++) if (m[i] != POISON) { fault = "dvmem past the engine's own assemblers"; return 0; }
	return 1;
}

 static void mem_ok(const char *what)
 {
 	int clean = mem_clean();
 	CHECK(clean, what);
 	if (!clean) printf("       (%s wrote %s)\n", scenario, fault);
 }

 // ---- one feed of the queue ----
 static void poll(int ms)
 {
 	uint32_t hz = 0; int ts = 0;
 	t3_poll((uint32_t)ms, 0, 0, &hz, &ts);
 }
 
// Every scenario sets the PC plan through this helper, so the model and the engine agree on it.
static void set_plan(uint32_t base, uint16_t first, uint8_t code, int32_t off)
{
	plan_base = base;
	plan_first = first;
	plan_code = code;
	t3_plan(base, first, code, off);
}

 static void start_cap(uint32_t hz, uint32_t my_id, uint32_t tg, int follow, int mode)
 {
 	start_hz = hz;
 	if (mode == TRUNK_XPT) t3_start_xpt(hz, my_id, tg, follow);
 	else t3_start_capplus(hz, my_id, tg, follow);
 }
 
 // What the engine could tune to: the repeater table and the PC plan, and nothing else.
static int hz_known(uint32_t hz)
{
	static const uint16_t sp_hz10[8] = { 500, 625, 1000, 1250, 1500, 2000, 2500, 3000 };
	if (!hz) return 1;
	if (hz == start_hz) return 1;			// where a site with nothing mapped stays
	for (int i = 0; i < CAP_REP_MAX; i++) if (table_hz[i] == hz) return 1;
	// Past the table, lookup() falls back to the PC plan: base + (ch - first) * spacing. The plan's
	// base is whatever t3_plan() was given last; this test sets it for every scenario that can tune.
	uint32_t step = sp_hz10[plan_code] * 10u;
	return plan_base && hz >= plan_base && (hz - plan_base) % step == 0;
}
 
 static void check_tune(void)
 {
	uint32_t hz = t3.hz;
	if (hz_known(hz)) return;
	printf("       (%s tuned to %u, which no repeater or plan entry holds)\n", scenario, hz);
	fails++; checks++;
 }

// ---- the vectors ----

// Every value of each opcode and of each length-bearing field, on both modes.
static void opcode_and_length_sweep(void)
{
	static const uint8_t fids[2] = { CAP_FID, XPT_FID };
	scenario = "opcode/length sweep";
	for (int mi = 0; mi < 2; mi++)
		for (unsigned op = 0; op < 64; op++)
			for (unsigned len = 0; len <= 3; len++) {
				mem_clear();
				reset_table();
				start_cap(451000000u, 3112345, 0, 1, mi ? TRUNK_XPT : TRUNK_CAPPLUS);
				uint8_t b[12];
				memset(b, 0, sizeof b);
				b[0] = (uint8_t)(op & 0x3F);
				b[1] = fids[mi];
				// the fields read as lengths or indexes: octet 2's rest (5 bits), the site status
				// part (2 bits) and segment (1 bit), the payload's flag octets (len+1 of them)
				b[2] = (uint8_t)((len << 5) | (rng_byte() & 0x1F));
				for (int k = 3; k < 12; k++) b[k] = rng_byte();
				(t3_rx)(3, b, 1, 0, 1);
				poll(30);
				mem_ok("a write outside the engine's own RAM");
				CHECK(tx_asked == 0, "a transmit request");
				check_tune();
			}
}

// 20,000 random control blocks from one seed, in three repeater-list sizes. The CRC-OK ones are well
// formed a third of the time, so the decoders see real opcodes and rest channels and not only noise.
// It prints how often the engine followed a call and moved its channel, which is what makes the two
// mapped runs mean anything: with no list and no plan there is nothing to follow or move to.
static void random_blocks(int nrep)
{
	uint32_t hz[CAP_REP_MAX];
	uint8_t cc[CAP_REP_MAX];
	int follows = 0, moves = 0;
	char name[48];

	for (int i = 0; i < nrep; i++) { hz[i] = 451000000u + (uint32_t)i * 12500u; cc[i] = 1; }
	reset_table();
	if (nrep) for (int i = 0; i < nrep; i++) table_hz[i] = hz[i];	// this test's model of lookup()
	set_plan(451000000u, 1, 3, 0);			// the plan every run falls back to

	for (int mi = 0; mi < 2; mi++) {
		mem_clear();
		reset_table();					// each mode starts from this run's own list
		for (int i = 0; i < nrep; i++) table_hz[i] = hz[i];
		set_plan(451000000u, 1, 3, 0);			// and its own plan
		if (nrep) t3_reps(hz, cc, nrep, 1); else t3_reps(NULL, NULL, 0, 1);
		start_cap(451000000u, 3112345, 0, 1, mi ? TRUNK_XPT : TRUNK_CAPPLUS);
		snprintf(name, sizeof name, "%s random blocks (%d repeaters)", mi ? "XPT" : "Capacity Plus", nrep);
		scenario = name;
		uint32_t was_hz = t3.hz;
		for (int i = 0; i < 20000; i++) {
			uint8_t b[12];
			int ok = (i % 7) != 0;
			if (ok && i % 3 == 0) {
				// A well-formed block with the right opcode and FID. Every third of those is a whole
				// one-part site status that lists a group call, so a mapped run has something to follow.
				unsigned kind = (i / 3) % 4;
				memset(b, 0, sizeof b);
				b[1] = (mi ? XPT_FID : CAP_FID);
				if (kind == 0) { b[0] = CAP_CSBKO_NEIGHBORS; b[2] = rng_byte() & 0x1Fu; }
				else if (kind == 1) { b[0] = CAP_CSBKO_PREAMBLE; b[7] = rng_byte() & 0x1Fu; }
				else if (kind == 2 && !mi) {		// Capacity Plus one-part site status
					b[0] = CAP_CSBKO_SITE_STATUS;
					b[2] = (uint8_t)(3u << 6 | 1u);	// first+last, segment 1
					b[3] = rng_byte() & 0x1Fu;
					b[4] = 0x20; b[5] = 0xC1;	// LSN 3 in bank 0 carries TG 193
				} else {				// XPT: the free repeater and a listed group call
					b[0] = (uint8_t)(XPT_CSBKO_STATUS | 0u);
					b[2] = (uint8_t)((1u + rng_byte() % 4u) << 4 | 0x0C);
					b[4] = 42;			// slot 1 group call TG 42
				}
			} else for (int k = 0; k < 12; k++) b[k] = rng_byte();
			(t3_rx)(3, b, ok, 0, 1);
			if ((i & 255) == 255) poll(30);
			if ((i % 97) == 0) poll(3000);
			if ((i % 89) == 0) poll(6000);
			if (t3.state == T3_FOLLOW) follows++;
			if (t3.hz != was_hz) { moves++; was_hz = t3.hz; }
			CHECK(tx_asked == 0, "a transmit request");
			check_tune();
		}
		mem_ok("a write outside the engine's own RAM");
	}
	printf("%8d repeater(s): followed %d times, moved %d times\n", nrep, follows, moves);
	if (nrep) {
		CHECK(follows > 0, "the run with a mapped list follows at least one call");
		CHECK(moves > 0, "the run with a mapped list moves its channel at least once");
	}
}

// A wrong CRC changes nothing.
static void crc_changes_nothing(void)
{
	scenario = "wrong CRC";
	mem_clear();
	reset_table();
	set_plan(451000000u, 1, 3, 0);			// without a plan the engine never leaves its start channel
	t3_reps(NULL, NULL, 0, 1);
	start_cap(451000000u, 3112345, 0, 1, TRUNK_CAPPLUS);
	uint8_t ss[12] = { 0x3E, CAP_FID, (uint8_t)(3u << 6 | 1u), 0x20, 0xC1, 0, 0, 0, 0, 0, 0, 0 };
	(t3_rx)(3, ss, 0, 0, 1);			// bad CRC
	poll(30);
	CHECK(t3.cap_calls == 0 && t3.cp_crc_bad == 1 && t3.cp_crc_ok == 0 && t3.cp_seen == 1,
	      "a bad CRC never counts a call or camps a new rest");
	CHECK(t3.state == T3_CAMPED && t3.hz == 451000000u && t3.cap_rest == 0,
	      "a bad CRC leaves the receiver and the rest channel alone");

	mem_clear();
	reset_table();
	set_plan(451000000u, 1, 3, 0);
	t3_reps(NULL, NULL, 0, 1);
	start_cap(451000000u, 3112345, 0, 1, TRUNK_XPT);
	uint8_t xs[12] = { 0x0A, XPT_FID, (uint8_t)(2u << 4 | 0x0C), 0x00, 42, 0, 0, 0, 0, 0, 0, 0 };
	(t3_rx)(3, xs, 0, 0, 1);
	poll(30);
	CHECK(t3.cap_calls == 0 && t3.cp_crc_bad == 1 && t3.cp_crc_ok == 0 && t3.state == T3_CAMPED &&
	      t3.hz == 451000000u, "XPT: a bad CRC neither follows nor moves the rest");
	mem_ok("a write outside the engine's own RAM");
}

// A channel the learned list does not hold is never tuned to: every LSN, with no list and no plan.
static void unknown_channels(void)
{
	scenario = "unknown channels";
	mem_clear();
	reset_table();					// no zone table, no plan: nothing is mapped
	t3_reps(NULL, NULL, 0, 1);
	set_plan(0, 0, 0, 0);
	start_cap(451000000u, 3112345, 0, 1, TRUNK_CAPPLUS);
	for (unsigned lsn = 0; lsn <= 32; lsn++) {
		uint8_t nb[12] = { CAP_CSBKO_NEIGHBORS, CAP_FID, (uint8_t)lsn };
		(t3_rx)(3, nb, 1, 0, 1);
		poll(60);
		CHECK(t3.hz == 451000000u && t3.cap_calls == 0, "an unmapped LSN tunes nothing and calls nothing");
	}
	mem_ok("a write outside the engine's own RAM");
}

// A rest-channel change in the middle of a call: the call goes on, and the next move wins.
static void rest_change_mid_call(void)
{
	uint32_t hz; int ts;

	scenario = "rest channel mid-call";
	mem_clear();
	reset_table();
	set_plan(451000000u, 1, 3, 0);
	t3_reps(NULL, NULL, 0, 1);
	start_cap(451000000u, 3112345, 0, 1, TRUNK_CAPPLUS);
	uint8_t ss[12] = { 0x3E, CAP_FID, (uint8_t)(3u << 6 | 1u), 0x20, 0xC1, 0, 0, 0, 0, 0, 0, 0 };
	(t3_rx)(3, ss, 1, 0, 1);
	CHECK(t3_poll(30, 0, 0, &hz, &ts) && t3.state == T3_FOLLOW, "the call starts");
	uint8_t rn[12] = { CAP_CSBKO_PREAMBLE, CAP_FID, 0, 0, 0, 0, 0, 7 };	// the rest moves to LSN 7
	(t3_rx)(3, rn, 1, 0, 1);
	poll(CAP_SETTLE_MS + 10);				// read only past the settle window
	CHECK(t3.state == T3_FOLLOW && t3.hz == 451012500u && t3.cap_rest == 7,
	      "a call in progress is not left, and the new rest is noted");
	CHECK(t3_poll(CAP_GAP_MS + 100, 0, 0, &hz, &ts) && hz == 451037500u,
	      "the new rest channel is tuned after the silence gap");
	CHECK(t3.state == T3_CAMPED, "back to camping on it");
	mem_ok("a write outside the engine's own RAM");
}

// A site with no channels at all, and one with the maximum (CAP_REP_MAX).
static void zero_and_max_channels(void)
{
	uint32_t hz[CAP_REP_MAX]; uint8_t cc[CAP_REP_MAX];

	scenario = "zero channels";
	mem_clear();
	reset_table();
	set_plan(0, 0, 0, 0);
	start_cap(451000000u, 3112345, 0, 1, TRUNK_CAPPLUS);
	CHECK(t3.state == T3_HUNT, "with no repeater mapped it hunts rather than camps");
	for (int i = 0; i < 20; i++) { poll(2600); check_tune(); }
	mem_ok("a write outside the engine's own RAM");

	scenario = "maximum channels";
	mem_clear();
	reset_table();
	for (int i = 0; i < CAP_REP_MAX; i++) {
		hz[i] = 460000000u + (uint32_t)i * 12500u;
		cc[i] = 1;
		table_hz[i] = hz[i];			// the same list, in this test's model of lookup()
	}
	t3_reps(hz, cc, CAP_REP_MAX, 1);
	set_plan(0, 0, 0, 0);
	start_cap(hz[0], 3112345, 0, 1, TRUNK_CAPPLUS);
	CHECK(t3.rep_n == CAP_REP_MAX && (t3.state == T3_CAMPED || t3.state == T3_HUNT),
	      "the table holds the maximum");
	for (int i = 1; i <= CAP_REP_MAX; i++) {
		uint8_t b[12] = { CAP_CSBKO_PREAMBLE, CAP_FID, 0, 0, 0, 0, 0, (uint8_t)(2u * i - 1u) };
		(t3_rx)(3, b, 1, 0, 1);
		poll(CAP_SETTLE_MS + 10);		// past the settle window: the block is then read
		if (i == 1) {				// LSN 1 is the start channel: nothing to tune
			poll(CAP_DWELL_MS);
			continue;
		}
		check_tune();				// the frequency is one the repeater list holds
		poll(CAP_DWELL_MS);			// back to hunting, so the next block is a fresh move
	}
	mem_ok("a write outside the engine's own RAM");
}

int main(void)
{
	opcode_and_length_sweep();
	random_blocks(0);
	random_blocks(3);
	random_blocks(CAP_REP_MAX);
	crc_changes_nothing();
	unknown_channels();
	rest_change_mid_call();
	zero_and_max_channels();

	if (fails) {
		printf("trunk fuzz: %d of %d checks failed\n", fails, checks);
		return 1;
	}
	printf("trunk fuzz: %d checks passed (Capacity Plus, XPT and Con+ control decoders, "
	       "ASan and UBSan clean)\n", checks);
	return 0;
}
