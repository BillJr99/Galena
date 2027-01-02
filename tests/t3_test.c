#include <stdio.h>
#include <string.h>
#include "../src/t3.h"
#include "../src/conplus.h"
static int fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } else printf("ok   %s\n", m); } while (0)
// every control burst carries the channel's colour code; the tests use 1. A test of another code
// calls (t3_rx)(...) to reach the function itself.
#define t3_rx(dt, b, ok, slot) (t3_rx)((dt), (b), (ok), (slot), 1)
static void put(uint8_t *b, int from, int n, uint32_t v) { for (int i = 0; i < n; i++) { int p = from + i, bit = (v >> (n - 1 - i)) & 1; if (bit) b[p >> 3] |= (uint8_t)(0x80 >> (p & 7)); else b[p >> 3] &= (uint8_t)~(0x80 >> (p & 7)); } }
static uint16_t crc16(const uint8_t *p, int n) { uint16_t c = 0; for (int i = 0; i < n; i++) { c ^= (uint16_t)(p[i] << 8); for (int k = 0; k < 8; k++) c = c & 0x8000 ? (uint16_t)((c << 1) ^ 0x1021) : (uint16_t)(c << 1); } return (uint16_t)~c; }
static void cblk(uint8_t *b, int part, int rest, const uint8_t *p) { memset(b, 0, 12); b[0] = 0x3E; b[1] = 0x10; b[2] = (uint8_t)(part << 6 | rest); if (p) memcpy(b + 3, p, 7); }
int main(void)
{
	uint32_t hz; int ts;
	t3_plan(451000000u, 1, 3, 0);		// 12.5 kHz from LPCN 1 at 451.000
	t3_start(450500000u, 3112345, 0);
	uint8_t a[12] = { 0x19, 0 }; t3_rx(3, a, 1, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.state == T3_CAMPED, "Aloha: camped");
	uint8_t g[12] = { 0x31, 0 }; put(g, 16, 12, 9); put(g, 28, 1, 1); put(g, 32, 24, 31665); put(g, 56, 24, 3112999);
	t3_rx(3, g, 1, 0);
	CHECK(t3_poll(30, 0, 0, &hz, &ts) && hz == 451100000u && ts == 2 && t3.tg == 31665, "TV grant: LPCN 9 slot 2 -> 451.1 TS2");
	CHECK(!t3_poll(500, 1, 0, &hz, &ts) && t3.state == T3_FOLLOW, "follows while voice is heard");
	CHECK(t3_poll(30, 0, 1, &hz, &ts) && hz == 450500000u && ts == 0, "terminator: back to the TSCC");
	// a private grant to someone else is ignored; to us followed
	uint8_t p[12] = { 0x30, 0 }; put(p, 16, 12, 2); put(p, 32, 24, 111); put(p, 56, 24, 222); t3_rx(3, p, 1, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts), "someone else's private call ignored");
	put(p, 32, 24, 3112345); t3_rx(3, p, 1, 0);
	CHECK(t3_poll(30, 0, 0, &hz, &ts) && hz == 451012500u && ts == 1, "a private call to us followed");
	uint8_t c[12] = { 0x2E, 0 }; t3_rx(3, c, 1, 1);
	CHECK(t3_poll(30, 1, 0, &hz, &ts) && hz == 450500000u, "P_CLEAR: back");
	// absolute grant: MBC header with LPCN 0xFFF, then CdefParms 446.03125 RX
	uint8_t h[12] = { 0x31, 0 }; put(h, 16, 12, 0xFFF); put(h, 32, 24, 91); put(h, 56, 24, 5);
	uint8_t k[12] = { 0xB1, 0 }; put(k, 22, 12, 77); put(k, 34, 10, 441); put(k, 44, 13, 250); put(k, 57, 10, 446); put(k, 67, 13, 250);
	uint16_t cr = crc16(k, 10); k[10] = (uint8_t)(cr >> 8); k[11] = (uint8_t)cr;
	t3_rx(4, h, 1, 0); t3_rx(5, k, 0, 0);
	CHECK(t3_poll(30, 0, 0, &hz, &ts) && hz == 446031250u, "absolute grant (CdefParms) -> 446.03125");
	t3_poll(30, 0, 1, &hz, &ts);
	// an unmapped LPCN with no plan
	t3_plan(0, 0, 0, 0); put(g, 16, 12, 300); t3_rx(3, g, 1, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.unmapped == 300, "unmapped LPCN shown, not followed");
	// a grant and a P_CLEAR in the same batch: the clear cancels the pending grant
	t3_plan(451000000u, 1, 3, 0); put(g, 16, 12, 9); t3_rx(3, g, 1, 0); t3_rx(3, c, 1, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.state == T3_CAMPED, "P_CLEAR cancels a pending grant");

	// ---- Connect Plus (experimental, receive only) ----
	// These synthetic vectors test OUR decoder only. They are not proof of the protocol: the layout
	// is the two-source fact set in src/conplus.h, and a real capture may still disagree.
	uint8_t cap[242];
	CHECK(t3_conplus_capture(cap, sizeof cap) == 242 && !memcmp(cap, "GTC1", 4), "Con+ capture: header and size");
	CHECK(t3_conplus_capture(cap, 100) == 0, "Con+ capture: refuses a buffer that is too small");
	// the parser facts from src/conplus.h
	uint8_t pg[12] = { 0x03, 0x06, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x9F, 0x02, 0, 0 };
	conplus_grant_t gp; conplus_parse_grant(pg, &gp);
	CHECK(gp.src == 0x010203 && gp.grp == 0x040506 && gp.lcn == 9 && gp.ts == 1 && gp.opt == 2, "Con+ grant parse: src, group, LCN, TS, options");
	uint8_t pn[12] = { 0x01, 0x06, 0x3F, 0x01, 0x02, 0x03, 0x04, 0, 0, 0, 0, 0 };
	conplus_neighbour_t np; conplus_parse_neighbour(pn, &np);
	CHECK(np.nb[0] == 0x3F && np.nb[1] == 1 && np.nb[2] == 2 && np.nb[3] == 3 && np.nb[4] == 4, "Con+ neighbour parse: five 6-bit IDs");
	t3_plan(451000000u, 1, 3, 0);
	t3_start_conplus(450500000u, 3112345, 0, 0);	// listen: count, do not follow
	uint8_t nb[12] = { 0x01, 0x06 }; t3_rx(3, nb, 1, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.state == T3_CAMPED && t3.cp_seen == 1 && t3.cp_nb == 1, "Con+ neighbour: camps and counts");
	uint8_t cg[12] = { 0x03, 0x06 };
	put(cg, 16, 24, 3112999); put(cg, 40, 24, 31665); put(cg, 64, 4, 9); put(cg, 68, 1, 1);
	t3_rx(3, cg, 1, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.cp_grants == 1 && t3.cp_lcn == 9 && t3.cp_ts == 1 && t3.cp_grp == 31665 && t3.state == T3_CAMPED, "Con+ listen: grant parsed, not followed");

	t3_start_conplus(450500000u, 3112345, 0, 1);	// follow
	t3_rx(3, cg, 1, 0);
	CHECK(t3_poll(30, 0, 0, &hz, &ts) && hz == 451100000u && ts == 2 && t3.state == T3_FOLLOW, "Con+ follow: mapped grant followed");
	CHECK(t3_poll(30, 0, 1, &hz, &ts) && hz == 450500000u && ts == 0, "Con+ follow: terminator back to the TSCC");

	t3_start_conplus(450500000u, 3112345, 42, 1);
	put(cg, 40, 24, 99); t3_rx(3, cg, 1, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts), "Con+ follow: another group ignored");
	put(cg, 40, 24, 42); t3_rx(3, cg, 1, 0);
	CHECK(t3_poll(30, 0, 0, &hz, &ts) && t3.state == T3_FOLLOW, "Con+ follow: our group followed");

	t3_start_conplus(450500000u, 3112345, 0, 1);
	put(cg, 64, 4, 0); t3_rx(3, cg, 1, 0);	// LCN 0 is below the plan's first, so unmapped
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.unmapped == 0 && t3.unmapped_n == 1, "Con+ follow: unmapped LCN not followed");

	t3_start_conplus(450500000u, 3112345, 0, 0);
	put(cg, 64, 4, 9); t3_rx(3, cg, 0, 0);	// bad CRC
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.cp_crc_bad == 1 && t3.cp_crc_ok == 0 && t3.cp_seen == 1
	      && t3.state == T3_HUNT && t3.cp_grants == 0 && t3.cp_lcn == 0 && t3.cp_ts == 0 && t3.cp_src == 0 && t3.cp_grp == 0,
	      "Con+ CRC: good and bad counted, a bad CRC never camps, fills the LCN plan or follows");
	t3_start_conplus(450500000u, 3112345, 0, 1);
	t3_rx(3, cg, 0, 0);	// bad CRC in follow mode
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.state == T3_HUNT && t3.cp_grants == 0, "Con+ follow: a bad CRC grant is not followed");
	t3_start_conplus(450500000u, 3112345, 0, 1);
	put(cg, 64, 4, 9); cg[9] = 3; t3_rx(3, cg, 1, 0);	// private call
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.state == T3_HUNT, "Con+ follow: a private call is not followed");
	cg[9] = 2; t3_rx(3, cg, 1, 0);					// group call
	CHECK(t3_poll(30, 0, 0, &hz, &ts) && t3.state == T3_FOLLOW, "Con+ follow: a group call is followed");
	uint8_t co[12] = { 0x05, 0x06 }; t3_rx(3, co, 1, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.cp_other == 1 && t3.cp_seen == 3, "Con+ unknown opcode counted, no follow");
	uint8_t cf[12] = { 0x19, 0x00 }; t3_rx(3, cf, 1, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.cp_seen == 3, "Con+ ignores a non-0x06 FID");

	// M1: the counters are 16-bit and saturate; a live control channel runs past 255.
	t3_start_conplus(450500000u, 3112345, 0, 0);
	t3.cp_seen = 0xFFFF; t3.cp_crc_ok = 0xFFFF;
	t3_rx(3, nb, 1, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.cp_seen == 0xFFFF && t3.cp_crc_ok == 0xFFFF,
	      "Con+ counters saturate at 16 bits instead of wrapping");
	// L1: while camped, every good block resets the silence timer, so live traffic never drops to HUNT.
	for (int i = 0; i < 5; i++) { t3_rx(3, nb, 1, 0); t3_poll(1000, 0, 0, &hz, &ts); }
	CHECK(t3.state == T3_CAMPED, "Con+ camped: live traffic keeps resetting the silence timer");

	// ---- Capacity Plus (receive only) ----
	// Synthetic vectors for OUR decoder, from the facts in src/capplus.h. Not proof of the protocol.
	t3_plan(451000000u, 1, 3, 0);			// repeater 1 = 451.000, 12.5 kHz steps
	t3_reps(NULL, NULL, 0, 1);			// no zone table: the plan, colour code 1
	t3_start_capplus(451000000u, 3112345, 0, 1);
	uint8_t cnb[12] = { 0x3B, 0x10, 1 };			// neighbour: the rest channel is LSN 1
	t3_rx(3, cnb, 1, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.state == T3_CAMPED && t3.cap_rest == 1 && t3.cap_free == 1,
	      "CP neighbour: camps on the rest channel");
	// site status: a group call TG 31665 on LSN 3 (repeater 2, slot 1)
	uint8_t ss[12] = { 0x3E, 0x10, (uint8_t)(3u << 6 | 1u), 0x20, 0xC1, 0, 0, 0, 0, 0, 0, 0 };
	t3_rx(3, ss, 1, 0);
	CHECK(t3_poll(30, 0, 0, &hz, &ts) && hz == 451012500u && ts == 1 && t3.state == T3_FOLLOW && t3.tg == 193 && t3.cap_call == 3,
	      "CP site status: follows a listed group call to repeater 2 slot 1");
	CHECK(!t3_poll(30, 0, 1, &hz, &ts) && t3.state == T3_FOLLOW, "CP follow: a terminator alone does not leave yet");
	CHECK(t3_poll(5000, 0, 0, &hz, &ts) && hz == 451000000u && ts == 0 && t3.state == T3_CAMPED,
	      "CP follow: back to the rest channel after the hang time");
	t3_start_capplus(451000000u, 3112345, 42, 1);
	t3_rx(3, ss, 1, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.state == T3_CAMPED, "CP follow: another talk group is not followed");
	ss[4] = 42;
	t3_rx(3, ss, 1, 0);
	CHECK(t3_poll(30, 0, 0, &hz, &ts) && t3.state == T3_FOLLOW && t3.tg == 42, "CP follow: our talk group is followed");
	// a private call to our own 16-bit CP radio ID
	t3_start_capplus(451000000u, 3112345, 0, 1);
	uint8_t ps[12] = { 0x3E, 0x10, (uint8_t)(3u << 6 | 1u), 0, 0, 0x80, 0x80, (uint8_t)((3112345 >> 8) & 0xFF), (uint8_t)(3112345 & 0xFF), 0, 0, 0 };
	t3_rx(3, ps, 1, 0);
	CHECK(t3_poll(30, 0, 0, &hz, &ts) && t3.state == T3_FOLLOW && t3.cap_call == 1 && t3.tg == (3112345 & 0xFFFF),
	      "CP follow: a private call to our own ID is followed");
	// listen mode counts and never retunes
	t3_start_capplus(451000000u, 3112345, 0, 0);
	t3_rx(3, ss, 1, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.state == T3_CAMPED && t3.cap_calls == 1 && t3.cp_seen == 1,
	      "CP listen: counts the call, never retunes");
	// a bad CRC never camps or follows
	t3_start_capplus(451000000u, 3112345, 0, 1);
	t3_rx(3, ss, 0, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.state == T3_CAMPED && t3.cap_calls == 0 && t3.cp_crc_bad == 1,
	      "CP CRC: a bad block is counted, never followed");
	// a repeater not in the zone and not in the plan is not followed
	uint32_t uhz[1] = { 451000000u }; uint8_t ucc[1] = { 4 };
	t3_reps(uhz, ucc, 1, 1);
	t3_plan(0, 0, 0, 0);
	t3_start_capplus(451000000u, 3112345, 0, 1);
	uint8_t rnU[12] = { 0x3B, 0x10, 5 };	// rest LSN 5 -> repeater 3, unmapped
	(t3_rx)(3, rnU, 1, 0, 4);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.cap_calls == 0 && t3.cap_unmapped > 0, "CP: an unmapped repeater is not followed");
	t3_plan(451000000u, 1, 3, 0);
	t3_start_capplus(451000000u, 3112345, 0, 1);
	uint8_t ccap[242];
	CHECK(t3_conplus_capture(ccap, sizeof ccap) == 224 && !memcmp(ccap, "GTC2", 4) && ccap[4] == TRUNK_CAPPLUS,
	      "CP capture: GTC2 header and size");

	// F2: a followed retune carries the target repeater's colour code, not the origin channel's.
	uint32_t fhz[2] = { 451000000u, 452000000u }; uint8_t fcc[2] = { 1, 5 };
	t3_reps(fhz, fcc, 2, 1);
	t3_start_capplus(451000000u, 3112345, 0, 1);
	uint8_t fss[12] = { 0x3E, 0x10, (uint8_t)(3u << 6 | 1u), 0x20, 0xC1, 0, 0, 0, 0, 0, 0, 0 };
	t3_rx(3, fss, 1, 0);
	uint32_t rhz = 0; int rts; uint8_t rcc = 0;
	CHECK(t3_poll(30, 0, 0, &rhz, &rts) && rhz == 452000000u && t3.state == T3_FOLLOW, "F2: follows the listed call");
	CHECK(t3_follow_cc(rhz, &rcc) && rcc == 5, "F2: the target repeater's code is used");
	t3_poll(30, 0, 1, &rhz, &rts);
	CHECK(t3_poll(5000, 0, 0, &rhz, &rts) && rhz == 451000000u, "F2: back to the origin repeater");
	CHECK(t3_follow_cc(rhz, &rcc) && rcc == 1, "F2: the origin's own code on return");
	t3_start(450500000u, 3112345, 0);
	CHECK(!t3_follow_cc(450500000u, &rcc), "F2: Tier III leaves the code to the caller");

	// ---- Hytera XPT (receive only) ----
	t3_reps(NULL, NULL, 0, 1);			// the plan, colour code 1
	t3_start_xpt(451000000u, 3112345, 0, 1);
	// bank 0, free repeater 2, slot 1 a group call TG 42
	uint8_t xs[12] = { 0x0A, 0x68, (uint8_t)(2u << 4 | 0x0C), 0x00, 42, 0, 0, 0, 0, 0, 0, 0 };
	t3_rx(3, xs, 1, 0);
	CHECK(t3_poll(30, 0, 0, &hz, &ts) && hz == 451000000u && ts == 1 && t3.state == T3_FOLLOW && t3.tg == 42 && t3.cap_rest == 3,
	      "XPT status: the free repeater is the rest, a listed group call is followed");
	CHECK(!t3_poll(30, 0, 1, &hz, &ts) && t3.state == T3_FOLLOW, "XPT follow: a terminator alone does not leave yet");
	CHECK(t3_poll(5000, 0, 0, &hz, &ts) && hz == 451012500u && ts == 0 && t3.state == T3_CAMPED,
	      "XPT follow: back to the free repeater after the hang time");
	t3_start_xpt(451000000u, 3112345, 0, 0);
	t3_rx(3, xs, 1, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.state == T3_CAMPED && t3.cap_calls == 1, "XPT listen: counts the call, never retunes");
	uint8_t xo[12] = { 0x05, 0x68 };
	t3_rx(3, xo, 1, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.cp_other == 1, "XPT: another opcode is counted, not decoded");
	t3_start_xpt(451000000u, 3112345, 0, 1);
	t3_rx(3, xs, 0, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.cap_calls == 0 && t3.cp_crc_bad == 1, "XPT CRC: a bad block is counted, never followed");
	uint8_t xcap[242];
	CHECK(t3_conplus_capture(xcap, sizeof xcap) == 224 && !memcmp(xcap, "GTC2", 4) && xcap[4] == TRUNK_XPT, "XPT capture: GTC2 header and mode");

	// ---- the rest-channel rules (each from N2UGS capplus.h) ----
	t3_plan(451000000u, 1, 3, 0);
	t3_reps(NULL, NULL, 0, 1);			// no zone table: the plan, colour code 1
	// colour code: a burst of another code never moves us
	t3_start_capplus(451000000u, 3112345, 0, 1);
	(t3_rx)(3, cnb, 1, 0, 2);			// rest LSN 1, code 2
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.cap_rest == 0, "CP code: another colour code never camps us");
	t3_rx(3, cnb, 1, 0);			// code 1
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.cap_rest == 1 && t3.state == T3_CAMPED, "CP code: our code camps");
	// settle: 60 ms after a retune, what is heard belongs to the old channel
	uint8_t rn3[12] = { 0x3B, 0x10, 3 };	// rest LSN 3 -> repeater 2
	t3_rx(3, rn3, 1, 0);
	CHECK(t3_poll(30, 0, 0, &hz, &ts) && hz == 451012500u, "CP rest: the rest moves to repeater 2");
	t3_rx(3, cnb, 1, 0);			// rest LSN 1, heard at once
	CHECK(!t3_poll(10, 0, 0, &hz, &ts) && t3.cap_rest == 3, "CP settle: a block in the first 60 ms is left out");
	t3_rx(3, cnb, 1, 0);
	CHECK(t3_poll(60, 0, 0, &hz, &ts) && hz == 451000000u && t3.cap_rest == 1, "CP settle: after 60 ms the rest moves");
	// no sign of life: 5000 ms in CAMPED -> HUNT; 2600 ms of dwell -> the next repeater
	CHECK(!t3_poll(5001, 0, 0, &hz, &ts) && t3.state == T3_HUNT, "CP hunt: 5000 ms without a sign of life starts a hunt");
	CHECK(t3_poll(30, 0, 0, &hz, &ts) && hz == 451012500u, "CP hunt: 2600 ms of dwell moves to the next repeater");
	// 2500 ms gap, no terminator: back
	t3_start_capplus(451000000u, 3112345, 0, 1);
	t3_rx(3, ss, 1, 0);
	CHECK(t3_poll(30, 0, 0, &hz, &ts) && t3.state == T3_FOLLOW, "CP gap: the call starts");
	CHECK(!t3_poll(2400, 0, 0, &hz, &ts) && t3.state == T3_FOLLOW, "CP gap: 2400 ms of silence still follows");
	CHECK(t3_poll(200, 0, 0, &hz, &ts) && t3.state == T3_CAMPED && hz == 451000000u, "CP gap: 2500 ms of silence goes back");
	// a call 300 s long is over
	t3_start_capplus(451000000u, 3112345, 0, 1);
	t3_rx(3, ss, 1, 0);
	t3_poll(30, 1, 0, &hz, &ts);
	CHECK(!t3_poll(299000, 1, 0, &hz, &ts) && t3.state == T3_FOLLOW, "CP limit: 299 s still follows");
	CHECK(t3_poll(2000, 1, 0, &hz, &ts) && t3.state == T3_CAMPED, "CP limit: 300 s ends the call");
	// a call just left is not re-joined for 2000 ms
	t3_start_capplus(451000000u, 3112345, 42, 1);
	t3_rx(3, ss, 1, 0);
	CHECK(t3_poll(30, 0, 0, &hz, &ts) && t3.state == T3_FOLLOW && t3.tg == 42, "CP regrant: the call starts");
	t3_poll(30, 0, 1, &hz, &ts);			// a terminator
	t3_poll(5000, 0, 0, &hz, &ts);			// back to rest
	t3_rx(3, ss, 1, 0);				// the status may still list it
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.state == T3_CAMPED, "CP regrant: a call just left is not followed again");
	t3_rx(3, ss, 1, 0);
	CHECK(t3_poll(3000, 0, 0, &hz, &ts) && t3.state == T3_FOLLOW, "CP regrant: after 2000 ms it is followed again");
	// a cut status and an overlong one are both dropped
	t3_start_capplus(451000000u, 3112345, 0, 1);
	uint8_t cut[12]; uint8_t cutp[7] = { 0xFF, 1, 2, 3, 4, 5, 6 };
	cblk(cut, 3, 1, cutp);
	t3_rx(3, cut, 1, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.cap_calls == 0, "CP status: a cut bank is dropped");
	uint8_t zero[7] = { 0, 0, 0, 0, 0, 0, 0 };
	uint8_t okp[7] = { 0x20, 0xC1, 0, 0, 0, 0, 0 };
	// a lost first block: a middle and a last with nothing to join are dropped
	t3_start_capplus(451000000u, 3112345, 0, 1);
	uint8_t m1[12]; cblk(m1, 0, 1, okp);		// a middle, but no first
	uint8_t l1[12]; cblk(l1, 1, 1, zero);		// its last
	t3_rx(3, m1, 1, 0);
	t3_rx(3, l1, 1, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.cap_calls == 0, "CP status: a lost first block drops it");
	t3_start_capplus(451000000u, 3112345, 0, 1);
	for (int i = 0; i < 7; i++) { uint8_t b[12]; cblk(b, i == 0 ? 2 : 0, 1, i == 0 ? okp : zero); t3_rx(3, b, 1, 0); }
	uint8_t lb[12]; cblk(lb, 1, 1, zero); t3_rx(3, lb, 1, 0);
	CHECK(t3_poll(30, 0, 0, &hz, &ts) && t3.state == T3_FOLLOW, "CP status: a whole 56-octet status follows");
	t3_start_capplus(451000000u, 3112345, 0, 1);
	for (int i = 0; i < 8; i++) { uint8_t b[12]; cblk(b, i == 0 ? 2 : 0, 1, i == 0 ? okp : zero); t3_rx(3, b, 1, 0); }
	uint8_t lb2[12]; cblk(lb2, 1, 1, zero); t3_rx(3, lb2, 1, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.cap_calls == 0 && t3.state == T3_CAMPED, "CP status: an overlong one is dropped");
	// the zone channels are the repeater table; the plan is the fallback
	uint32_t zhz[2] = { 451000000u, 452000000u }; uint8_t zcc[2] = { 4, 4 };
	t3_reps(zhz, zcc, 2, 1);
	t3_start_capplus(451000000u, 3112345, 0, 1);
	CHECK(t3.rep_src == 1 && t3.rep_n == 2 && t3.state == T3_CAMPED, "CP reps: the zone table is in use");
	(t3_rx)(3, rn3, 1, 0, 4);			// rest LSN 3 -> repeater 2
	CHECK(t3_poll(30, 0, 0, &hz, &ts) && hz == 452000000u, "CP reps: an uneven zone raster is followed");
	uint8_t rn5[12] = { 0x3B, 0x10, 5 };	// rest LSN 5 -> repeater 3, beyond the zone
	(t3_rx)(3, rn5, 1, 0, 4);
	CHECK(t3_poll(60, 0, 0, &hz, &ts) && hz == 451025000u, "CP reps: a repeater beyond the zone uses the plan");
	t3_reps(NULL, NULL, 0, 1);

	t3_start(450500000u, 3112345, 0);			// Tier III
	t3_rx(3, cg, 1, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.mode == TRUNK_T3 && t3.cp_seen == 0, "Tier III ignores FID 0x06");
	// M1: learned[] belongs to one mode class; switching between them forgets it.
	uint32_t mhz[3] = { 451000000u, 452000000u, 453000000u }; uint8_t mcc[3] = { 4, 4, 4 };
	t3_reps(mhz, mcc, 3, 1);
	t3_start_capplus(451000000u, 3112345, 0, 1);
	CHECK(t3_learned_n() == 3, "CP holds its repeater table");
	t3_start(450500000u, 3112345, 0);
	CHECK(t3_learned_n() == 0, "Tier III starts with no CP repeaters remembered");
	t3_start_conplus(450500000u, 3112345, 0, 0);
	CHECK(t3_learned_n() == 0, "Con+ starts with no CP repeaters remembered");
	printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	return fails;
}
