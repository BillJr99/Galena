// SPDX-License-Identifier: GPL-3.0-or-later
// Bounds and sanitizer test for the Capacity Plus, Hytera XPT and Connect Plus control decoders
// (src/t3.c with src/capplus.c and src/conplus.c), receive only. Test only: every block below is made
// up from a fixed seed; no real system's traffic and no manufacturer code.
//
// The decoder engine keeps its status assembler in the shared digital voice RAM (dvmem.h), so this
// build takes dvmem with guard bytes before and after it: ASan sees a write past the buffer itself,
// and the guards catch one that stays inside dvmem but outside the engine's part of it. UBSan catches
// a shift or an index the compiler cannot prove.
//
//   gcc -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Isrc \
//       -o build/trunk_fuzz_test tests/trunk_fuzz_test.c src/t3.c src/conplus.c src/capplus.c && ./build/trunk_fuzz_test
#include <stdint.h>
#include <stdio.h>
#include <string.h>

 #define DVMEM_STORAGE				// the real buffer lives here, not in a host receiver's copy
 #include "../src/dvmem.h"			// DVMEM_N, DV_CAPPLUS
#include "../src/t3.h"
#include "../src/capplus.h"

#define GUARD 64
static uint8_t store[GUARD + DVMEM_N + GUARD];
uint8_t dvmem[DVMEM_N] __attribute__((aligned(8)));
uint8_t dvmem_owner;

static int fails, checks, tx_asked;
#define CHECK(c, m) do { checks++; if (!(c)) { printf("FAIL %s\n", m); fails++; } else printf("ok   %s\n", m); } while (0)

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
	for (int i = 0; i < CAP_REP_MAX; i++) if (table_hz[i] && i + 1 == ch) return table_hz[i];
	static const uint16_t sp_hz10[8] = { 500, 625, 1000, 1250, 1500, 2000, 2500, 3000 };
	return plan_base && ch >= plan_first ? plan_base + (ch - plan_first) * sp_hz10[plan_code] * 10u : 0;
}


static void reset_table(void)
{
	memset(table_hz, 0, sizeof table_hz);		// the model of what t3_reps() gave the engine
}

// Everything the engine wrote outside its own struct must leave the guards intact.
static void guards_ok(const char *what)
{
	int ok = 1;
	for (int i = 0; i < GUARD; i++) if (store[i] || store[GUARD + DVMEM_N + i]) ok = 0;
	CHECK(ok, what);
}

static void guards_clear(void)
{
	for (int i = 0; i < GUARD; i++) store[i] = store[GUARD + DVMEM_N + i] = 0;
	memset(dvmem, 0, sizeof dvmem);		// the engine's own RAM starts clean each scenario
	dvmem_owner = DV_NONE;
}

// ---- one feed of the queue ----
static void poll(int ms)
{
	uint32_t hz = 0; int ts = 0;
	t3_poll((uint32_t)ms, 0, 0, &hz, &ts);
}

static void feed(int dt, const uint8_t *b, int ok, int cc)
{
	(t3_rx)(dt, b, ok, 0, cc);
	poll(30);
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
 	if (!hz) return 1;
 	if (hz == start_hz) return 1;			// where an unmapped site stays
	for (uint32_t ch = 1; ch <= CAP_REP_MAX; ch++) if (plan_hz(ch) == hz) return 1;
 	return 0;
 }

static void check_tune(const char *what)
{
	uint32_t hz = t3.hz;
	CHECK(hz_known(hz), what);
}

// ---- the vectors ----

// Every value of each opcode and of each length-bearing field, on both modes.
static void opcode_and_length_sweep(void)
{
	static const uint8_t fids[2] = { CAP_FID, XPT_FID };
	int n = 0;
	for (int mi = 0; mi < 2; mi++) {
		for (unsigned op = 0; op < 64; op++) {
			for (unsigned len = 0; len <= 3; len++) {
				guards_clear();
				reset_table();
				start_cap(451000000u, 3112345, 0, 1, mi ? TRUNK_XPT : TRUNK_CAPPLUS);
				uint8_t b[12];
				memset(b, 0, sizeof b);
				b[0] = (uint8_t)(op & 0x3F);
				b[1] = fids[mi];
				// the fields that read as lengths or indexes: octet 2's rest (5 bits), the site
				// status part (2 bits) and segment (1 bit), the payload's flag octets (len+1 of them)
				b[2] = (uint8_t)((len << 5) | (rng_byte() & 0x1F));
				for (int k = 3; k < 12; k++) b[k] = rng_byte();
				if (len) b[3] = rng_byte();
				feed(3, b, 1, 1);
				n++;
				guards_ok("opcode/length sweep: no write past dvmem");
				CHECK(tx_asked == 0, "opcode/length sweep: no transmit request");
			}
		}
	}
	CHECK(n == 2 * 64 * 4, "opcode/length sweep ran every opcode and length");
}

// 20,000 random control blocks from one seed, through both modes, in all three states.
static void random_blocks(void)
{
 	rng_seed(0x7A1E51F1u);
	int follow_n = 0;
	for (int mi = 0; mi < 2; mi++) {
		for (int phase = 0; phase < 3; phase++) {
			guards_clear();
			reset_table();					// no zone table and no plan: nothing is mapped
			t3_plan(0, 0, 0, 0);
			start_cap(451000000u, 3112345, 0, 1, mi ? TRUNK_XPT : TRUNK_CAPPLUS);
			for (int i = 0; i < 20000 / 6; i++) {
				uint8_t b[12];
				for (int k = 0; k < 12; k++) b[k] = rng_byte();
				if (i & 1) b[1] = (mi ? XPT_FID : CAP_FID);		// half of them a plausible FID
				int ok = (i % 7) != 0;					// some bad CRCs among them
				int dt = (i % 5) == 0 ? 5 : 3;				// CSBK, and some data blocks
				(t3_rx)(dt, b, ok, 0, 1);
				if ((i & 255) == 255) poll(30);
				if (phase == 1 && (i % 97) == 0) poll(3000);		// settle into CAMPED/FOLLOW/HUNT
				if (phase == 2 && (i % 89) == 0) poll(6000);
				if (t3.state == T3_FOLLOW) follow_n++;
				CHECK(tx_asked == 0, "random blocks: no transmit request");
				check_tune("random blocks: tuned to a channel the list holds");
			}
			guards_ok("random blocks: no write past dvmem");
		}
	}
	printf("     (%d blocks through each phase, %d times following)\n", 20000 / 6, follow_n);
}

// A wrong CRC changes nothing: the same block good, then bad, leaves the state where it was.
static void crc_changes_nothing(void)
{
	guards_clear();
	reset_table();
	t3_plan(451000000u, 1, 3, 0);			// without a plan the engine never leaves its start channel
	t3_reps(NULL, NULL, 0, 1);
	start_cap(451000000u, 3112345, 0, 1, TRUNK_CAPPLUS);
	uint8_t ss[12] = { 0x3E, CAP_FID, (uint8_t)(3u << 6 | 1u), 0x20, 0xC1, 0, 0, 0, 0, 0, 0, 0 };
	(t3_rx)(3, ss, 0, 0, 1);			// bad CRC
	poll(30);
	CHECK(t3.cap_calls == 0 && t3.cp_crc_bad == 1 && t3.cp_crc_ok == 0 && t3.cp_seen == 1,
	      "CP: a bad CRC never counts a call or camps a new rest");
	CHECK(t3.state == T3_CAMPED && t3.hz == 451000000u && t3.cap_rest == 0,
	      "CP: a bad CRC leaves the receiver and the rest channel alone");

	guards_clear();
	reset_table();
	t3_plan(451000000u, 1, 3, 0);
	t3_reps(NULL, NULL, 0, 1);
	start_cap(451000000u, 3112345, 0, 1, TRUNK_XPT);
	uint8_t xs[12] = { 0x0A, XPT_FID, (uint8_t)(2u << 4 | 0x0C), 0x00, 42, 0, 0, 0, 0, 0, 0, 0 };
	(t3_rx)(3, xs, 0, 0, 1);
	poll(30);
	CHECK(t3.cap_calls == 0 && t3.cp_crc_bad == 1 && t3.cp_crc_ok == 0 && t3.state == T3_CAMPED &&
	      t3.hz == 451000000u, "XPT: a bad CRC neither follows nor moves the rest");
}

// A channel the learned list does not hold is never tuned to.
static void unknown_channels(void)
{
	guards_clear();
	reset_table();					// no zone table, no plan: nothing is mapped
	t3_reps(NULL, NULL, 0, 1);
	t3_plan(0, 0, 0, 0);
	start_cap(451000000u, 3112345, 0, 1, TRUNK_CAPPLUS);
 	for (unsigned lsn = 0; lsn <= 32; lsn++) {
 		uint8_t nb[12] = { CAP_CSBKO_NEIGHBORS, CAP_FID, (uint8_t)lsn };
 		(t3_rx)(3, nb, 1, 0, 1);
 		poll(60);
 		CHECK(t3.hz == 451000000u && t3.cap_calls == 0, "unknown channels: an unmapped LSN tunes nothing");
 	}
 	guards_ok("unknown channels: no write past dvmem");
 }

// A rest-channel change in the middle of a call: the call goes on, and the next move wins.
static void rest_change_mid_call(void)
{
	guards_clear();
	reset_table();
	t3_plan(451000000u, 1, 3, 0);
	t3_reps(NULL, NULL, 0, 1);
	start_cap(451000000u, 3112345, 0, 1, TRUNK_CAPPLUS);
	uint8_t ss[12] = { 0x3E, CAP_FID, (uint8_t)(3u << 6 | 1u), 0x20, 0xC1, 0, 0, 0, 0, 0, 0, 0 };
	(t3_rx)(3, ss, 1, 0, 1);
	uint32_t hz; int ts;
	CHECK(t3_poll(30, 0, 0, &hz, &ts) && t3.state == T3_FOLLOW, "mid-call rest: the call starts");
	uint8_t rn[12] = { CAP_CSBKO_PREAMBLE, CAP_FID, 0, 0, 0, 0, 0, 7 };	// the rest moves to LSN 7 (repeater 4)
	(t3_rx)(3, rn, 1, 0, 1);
	poll(CAP_SETTLE_MS + 10);				// the block is read only past the settle window
	CHECK(t3.state == T3_FOLLOW && t3.hz == 451012500u && t3.cap_rest == 7,
	      "mid-call rest: a call in progress is not left, and the new rest is noted");
	CHECK(t3_poll(CAP_GAP_MS + 100, 0, 0, &hz, &ts) && hz == 451037500u,
	      "mid-call rest: the new rest channel is tuned after the silence gap");
	CHECK(t3.state == T3_CAMPED, "mid-call rest: back to camping on it");
}

// A site with no channels at all, and one with the maximum (CAP_REP_MAX).
static void zero_and_max_channels(void)
{
	uint32_t hz[CAP_REP_MAX]; uint8_t cc[CAP_REP_MAX];

	// none named, and no plan: nothing is mapped at all, so it hunts on the start channel
	guards_clear();
	reset_table();
	t3_plan(0, 0, 0, 0);
	start_cap(451000000u, 3112345, 0, 1, TRUNK_CAPPLUS);
	CHECK(t3.state == T3_HUNT, "zero channels: with no repeater mapped it hunts rather than camps");
	for (unsigned lsn = 0; lsn <= 32; lsn++) {
		uint8_t nb[12] = { CAP_CSBKO_NEIGHBORS, CAP_FID, (uint8_t)lsn };
		(t3_rx)(3, nb, 1, 0, 1);
		poll(30);
		CHECK(t3.hz == 451000000u && t3.cap_calls == 0,
		      "zero channels: an unnamed repeater is never tuned to");
	}
	for (int i = 0; i < 20; i++) { poll(2600); check_tune("zero channels: still no unknown channel"); }
	guards_ok("zero channels: no write past dvmem");

	// the maximum, and every repeater asked for in turn
	guards_clear();
	reset_table();
	for (int i = 0; i < CAP_REP_MAX; i++) {
		hz[i] = 460000000u + (uint32_t)i * 12500u;
		cc[i] = 1;
		table_hz[i] = hz[i];			// the same list, in this test's model of lookup()
	}
	t3_reps(hz, cc, CAP_REP_MAX, 1);
	t3_plan(0, 0, 0, 0);
	start_cap(hz[0], 3112345, 0, 1, TRUNK_CAPPLUS);
	CHECK(t3.rep_n == CAP_REP_MAX && (t3.state == T3_CAMPED || t3.state == T3_HUNT),
	      "max channels: the table holds the maximum");
	for (int i = 1; i <= CAP_REP_MAX; i++) {
		uint8_t b[12] = { CAP_CSBKO_PREAMBLE, CAP_FID, 0, 0, 0, 0, 0, (uint8_t)(2u * i - 1u) };
		(t3_rx)(3, b, 1, 0, 1);
		poll(CAP_SETTLE_MS + 10);		// past the settle window: the block is then read
		if (i == 1) {				// LSN 1 is the start channel: nothing to tune
			poll(CAP_DWELL_MS);
			continue;
		}
		char m[64]; snprintf(m, sizeof m, "max channels: repeater %d tunes to its own channel", i);
		check_tune(m);				// the tuned frequency is one the repeater list holds
		poll(CAP_DWELL_MS);			// back to hunting, so the next block is a fresh move
	}
	guards_ok("max channels: no write past dvmem");
}

int main(void)
{
	opcode_and_length_sweep();
	random_blocks();
	crc_changes_nothing();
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
