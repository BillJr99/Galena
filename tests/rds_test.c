// SPDX-License-Identifier: GPL-3.0-or-later
// RDS groups into the name, text and PI code (src/rds.c): a strong steady station, a weaker one that misses pieces and
// only corrects its PI blocks, a name that scrolls (with and without a radio text), 2B text, block E ignored, and the
// WaveX 1.7 extras: PTY, TP/TA, the alternative frequencies, the clock time, RT+ and the other networks (EA7JRS).
//   cc -Isrc -o t tests/rds_test.c src/rds.c && ./t
#include <stdio.h>
#include <string.h>
#include "rds.h"
#include "gps.h"
static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint16_t af = 0xE0CD;	// block C of 0A: alternative frequencies (anything; it changes so groups differ)
static void g0(uint16_t blk, uint16_t pi, int seg, const char *ps)	// a 0A group: piece seg of the name
{
	af ^= 0x0101;
	rds_group(blk, pi, (uint16_t)(0x0000 | 10 << 5 | seg), af, (uint16_t)((unsigned char)ps[seg * 2] << 8 | (unsigned char)ps[seg * 2 + 1]));
}
static void g2a(uint16_t pi, int seg, int ab, const char *rt)	// a 2A group: four characters of the text
{
	const char *c = rt + seg * 4;
	rds_group(0, pi, (uint16_t)(0x2000 | ab << 4 | seg), (uint16_t)((unsigned char)c[0] << 8 | (unsigned char)c[1]), (uint16_t)((unsigned char)c[2] << 8 | (unsigned char)c[3]));
}
static void g2b(uint16_t pi, int seg, int ab, const char *rt)	// a 2B group: two characters (block C repeats the PI)
{
	const char *c = rt + seg * 2;
	rds_group(0, pi, (uint16_t)(0x2800 | ab << 4 | seg), pi, (uint16_t)((unsigned char)c[0] << 8 | (unsigned char)c[1]));
}
static void other(uint16_t blk, uint16_t pi)	// a group of another kind (4A clock time): only its PI counts
{
	static uint16_t t; t++;
	rds_group(blk, pi, 0x4000, t, (uint16_t)(t * 7));
}
int main(void)
{
	// 1. a strong station with a steady name: whole passes, PI clean
	rds_reset();
	uint16_t pi1 = 0x1000 + 0x0000 + 676 * 10 + 26 * 23 + 24;	// K + "KXY"
	for (int pass = 0; pass < 3; pass++) for (int s = 0; s < 4; s++) g0(0, pi1, s, "KXYZ FM ");
	CHECK(!strcmp(rds_name(), "KXYZ FM "), "strong station: the name, got '%s'", rds_name());
	CHECK(rds_pi() == pi1 && !strcmp(rds_call(), "KKXY"), "strong station: PI %04X, call '%s'", rds_pi(), rds_call());

	// 1b. accented letters (EBU 0xC1 = Á): shown as the same letter without its accent, not a space
	rds_reset();
	for (int pass = 0; pass < 3; pass++) for (int s = 0; s < 4; s++) g0(0, pi1, s, "\xC1" "BCD    ");
	CHECK(!strcmp(rds_name(), "ABCD    "), "accented letter shown plain, got '%s'", rds_name());

	// 2. a weaker station: every pass misses a piece, its PI blocks only come corrected (BLERA 1): it showed nothing
	rds_reset();
	uint16_t pi2 = 21672 + 676 * 3 + 26 * 4 + 5;		// W + "DEF"
	for (int pass = 0; pass < 8; pass++) for (int s = 0; s < 4; s++) { if (s == pass % 4) { other(0x0004, pi2); continue; } g0(0x0004, pi2, s, "WEAK 925"); }
	CHECK(!strcmp(rds_name(), "WEAK 925"), "weaker station: the name piece by piece, got '%s'", rds_name());
	CHECK(rds_pi() == pi2 && !strcmp(rds_call(), "WDEF"), "weaker station: PI from corrected blocks, %04X '%s'", rds_pi(), rds_call());

	// 3. block A never good enough (BLERA 2): no PI, the name still comes from good B blocks
	rds_reset();
	for (int pass = 0; pass < 3; pass++) for (int s = 0; s < 4; s++) g0(0x0008, 0x1234 + (uint16_t)(pass * 4 + s), s, "NOPI    ");
	CHECK(rds_pi() == 0, "BLERA 2: no PI");
	CHECK(!strcmp(rds_name(), "NOPI    "), "BLERA 2: the name all the same, got '%s'", rds_name());

	// 4. a bad block B (BLERB 2 or 3): its piece doesn't count
	rds_reset();
	for (int s = 0; s < 4; s++) g0(0x0003, pi1, s, "GARBAGE!");
	for (int s = 0; s < 4; s++) g0(0x0002, pi1, s, "GARBAGE!");
	CHECK(!rds_name()[0], "bad B blocks: no name, got '%s'", rds_name());
	{ uint16_t g, c; rds_counts(&g, &c); CHECK(g == 8 && c == 0, "the counts the FM app shows: %u heard, %u usable", g, c); }
	for (int s = 0; s < 4; s++) g0(0x0001, pi1, s, "COUNTED!");
	{ uint16_t g, c; rds_counts(&g, &c); CHECK(g == 12 && c == 4, "then 4 usable: %u heard, %u usable", g, c); }

	// 5. a name that scrolls, with no radio text: shown as it goes (it was hidden, and nothing showed)
	rds_reset();
	static const char *const scroll[5] = { "ARTIST  ", "NAME OF ", "THE SONG", "ON 93.3 ", "ARTIST  " };
	for (int k = 0; k < 5; k++) for (int pass = 0; pass < 3; pass++) for (int s = 0; s < 4; s++) g0(0, pi1, s, scroll[k]);
	CHECK(!strcmp(rds_name(), "ARTIST  "), "scrolling name, no text: shown, got '%s'", rds_name());

	// 6. the same with a radio text: the name is left to the text line (as in 1.3), the call letters still show
	rds_reset();
	const char *rt = "NOW PLAYING: A SONG BY AN ARTIST\r";
	for (int k = 0; k < 5; k++) for (int pass = 0; pass < 3; pass++) {
		for (int s = 0; s < 4; s++) g0(0, pi1, s, scroll[k]);
		for (int s = 0; s < 9; s++) g2a(pi1, s, 0, rt);
	}
	CHECK(!rds_name()[0], "scrolling name with a text: the name hidden, got '%s'", rds_name());
	CHECK(!strcmp(rds_text(), "NOW PLAYING: A SONG BY AN ARTIST"), "2A text: got '%s'", rds_text());
	CHECK(!strcmp(rds_call(), "KKXY"), "call letters still there");

	// 7. 2B text (two characters a piece), and a new text when A/B flips
	rds_reset();
	const char *rb = "HELLO FROM 2B\r";
	for (int pass = 0; pass < 2; pass++) for (int s = 0; s < 7; s++) g2b(pi1, s, 1, rb);
	CHECK(!strcmp(rds_text(), "HELLO FROM 2B"), "2B text: got '%s'", rds_text());
	g2b(pi1, 0, 0, "XY");
	CHECK(!rds_text()[0], "A/B flipped: the old text gone, got '%s'", rds_text());

	// 8. block E (bit 4 of the chip's register 0x0B) changes nothing
	rds_reset();
	for (int s = 0; s < 4; s++) for (int pass = 0; pass < 3; pass++) rds_group(0x0010, pi1, (uint16_t)s, 0x4142, 0x4344);
	CHECK(!rds_name()[0] && !rds_pi(), "block E ignored");

	// 9. a steady name: a stray different PI once does not change the letters; reset clears everything
	rds_reset();
	for (int pass = 0; pass < 3; pass++) for (int s = 0; s < 4; s++) g0(0, pi1, s, "KXYZ FM ");
	for (int i = 0; i < 5; i++) other(0, 0x5555);
	CHECK(rds_pi() == pi1, "a few other PI codes: kept");
	rds_reset();
	CHECK(!rds_name()[0] && !rds_text()[0] && !rds_pi() && !rds_call()[0], "reset: nothing left");

	// EA7JRS (WaveX 1.7): 10. PTY and TP in block B, TA in 0A: two alike; PTY 10 (pop) from g0
	rds_reset();
	for (int s = 0; s < 4; s++) g0(0, pi1, s, "SER     ");
	CHECK(rds_pty() == 10 && !rds_tp() && !rds_ta(), "PTY 10, no TP: %d %d %d", rds_pty(), rds_tp(), rds_ta());
	for (int i = 0; i < 3; i++) rds_group(0, pi1, (uint16_t)(1 << 10 | 1 << 4 | 1 << 5 | i), 0x0102 + (uint16_t)i, 0x4141);
	CHECK(rds_pty() == 1 && rds_tp() && rds_ta(), "PTY 1 (news), TP and TA: %d %d %d", rds_pty(), rds_tp(), rds_ta());

	// 11. AF: method A pairs, each pair taken when its block C comes twice; a stray C once is not
	rds_reset();
	uint16_t afc[3] = { (uint16_t)(227 << 8 | 41), (uint16_t)(56 << 8 | 79), (uint16_t)(130 << 8 | 205) };	// 3 AFs + 91.6 (41), 93.1 (56), 95.4 (79), 100.5 (130)
	for (int pass = 0; pass < 2; pass++) for (int i = 0; i < 3; i++) for (int r = 0; r < 2; r++) rds_group(0, pi1, (uint16_t)(0x0000 | i | r << 2), afc[i], 0x4141);
	rds_group(0, pi1, 0x0003, (uint16_t)(150 << 8 | 151), 0x4141);
	{ uint32_t k[8]; int n = rds_af(k, 8);
	  CHECK(n == 4 && k[0] == 91600 && k[1] == 93100 && k[2] == 95400 && k[3] == 100500, "AF list: %d, %u %u %u %u", n, k[0], k[1], k[2], k[3]); }

	// 12. CT: 2026-12-13 17:05 UTC, +1 h (MJD 61387): taken when the next one comes a minute later
	rds_reset();
	{ uint32_t mjd = 61387; int y, mo, d, h, mi, off;
	  rds_group(0, pi1, (uint16_t)(0x4000 | mjd >> 15), (uint16_t)((mjd & 0x7FFF) << 1 | 17 >> 4), (uint16_t)((17 & 15) << 12 | 5 << 6 | 2));
	  CHECK(!rds_ct(&y, &mo, &d, &h, &mi, &off), "CT: one alone not taken");
	  rds_group(0, pi1, (uint16_t)(0x4000 | mjd >> 15), (uint16_t)((mjd & 0x7FFF) << 1 | 17 >> 4), (uint16_t)((17 & 15) << 12 | 6 << 6 | 2));
	  CHECK(rds_ct(&y, &mo, &d, &h, &mi, &off) && y == 2026 && mo == 12 && d == 13 && h == 17 && mi == 6 && off == 2, "CT: %d-%d-%d %d:%d %+d", y, mo, d, h, mi, off);
	  CHECK(!rds_ct(&y, &mo, &d, &h, &mi, &off), "CT: given once");
	  rds_group(0, pi1, (uint16_t)(0x4000 | mjd >> 15), (uint16_t)((mjd & 0x7FFF) << 1 | 17 >> 4), (uint16_t)((17 & 15) << 12 | 30 << 6 | 2));
	  CHECK(!rds_ct(&y, &mo, &d, &h, &mi, &off), "CT: a jump of 24 min not taken"); }

	// 13. RT+ (AID 4BD7 in 3A, carried in 11A): title at 0 (5 long), artist at 9 (6 long), out of the text
	rds_reset();
	const char *rtx = "HELLO by ADELE    \r";
	for (int pass = 0; pass < 2; pass++) for (int s = 0; s < 5; s++) g2a(pi1, s, 0, rtx);
	rds_group(0, pi1, (uint16_t)(0x3000 | 22), 0x0000, 0x4BD7);
	{ uint16_t B = 0xB000 | 1 << 4 | 1 << 3 | (1 >> 3);	// toggle, running, type 1 high bits
	  uint16_t C = (uint16_t)((1 & 7) << 13 | 0 << 7 | 4 << 1 | (4 >> 5)), D = (uint16_t)((4 & 31) << 11 | 9 << 5 | 4);
	  rds_group(0, pi1, B, C, D); other(0, pi1); rds_group(0, pi1, B, C, D); }	// (the same group twice running is one: something between)
	{ char t[40], a2[40]; int okt = rds_rtplus(1, t, sizeof t), oka = rds_rtplus(4, a2, sizeof a2);
	  CHECK(okt && oka && !strcmp(t, "HELLO") && !strcmp(a2, "ADELE"), "RT+: '%s' '%s'", okt ? t : "-", oka ? a2 : "-"); }

	// 14. EON (14A): another network's name and its mapped frequency; 14B: its traffic comes on
	rds_reset();
	for (int s = 0; s < 4; s++) g0(0, pi1, s, "SER     ");
	for (int pass = 0; pass < 2; pass++) {
		for (int v = 0; v < 4; v++) { const char *n = "RNE 5   "; for (int r = 0; r < 2; r++) rds_group(0, pi1, (uint16_t)(0xE000 | v | r << 4), (uint16_t)((unsigned char)n[v * 2] << 8 | (unsigned char)n[v * 2 + 1]), 0xE215); }
		for (int r = 0; r < 2; r++) rds_group(0, pi1, (uint16_t)(0xE000 | 5 | r << 4), (uint16_t)(41 << 8 | 79), 0xE215);
	}
	{ const rds_on_t *o = rds_on(0); CHECK(o && o->pi == 0xE215 && !memcmp(o->ps, "RNE 5   ", 8) && o->mapped == 79, "EON: other network RNE 5, mapped 95.4"); }
	CHECK(rds_on_traffic() == -1, "EON: no traffic yet");
	rds_group(0, pi1, (uint16_t)(0xE800 | 1 << 3), pi1, 0xE215);
	CHECK(rds_on_traffic() == 0, "EON: 14B, RNE 5's traffic on");

	// 15. AF: a station that cycles its pairs still lists every one (the twice-alike rule must not need
	// two ADJACENT identical block C; an encoder commonly interleaves them). Four distinct pairs, each
	// seen twice within a short window, all four admitted.
	rds_reset();
	uint16_t alt[4] = { (uint16_t)(224 << 8 | 41), (uint16_t)(225 << 8 | 79),
			    (uint16_t)(226 << 8 | 130), (uint16_t)(227 << 8 | 204) };
	for (int i = 0; i < 2; i++) for (int k = 0; k < 4; k++) rds_group(0, pi1, (uint16_t)(k & 3), alt[k], 0x4141);
	{ uint32_t k[8]; int n = rds_af(k, 8);
	  // each pair's high byte is the count code (224-249), which is not a frequency; the low byte is
	  CHECK(n == 4, "alternating AF pairs all listed: n=%d", n);
	  CHECK(k[0] == 91600 && k[1] == 95400 && k[2] == 100500 && k[3] == 107900,
		"the four pairs' frequencies: %.1f %.1f %.1f %.1f",
		k[0] / 1000.0, k[1] / 1000.0, k[2] / 1000.0, k[3] / 1000.0); }

	// 15b. The longest list a station may send is 13 blocks, one after the other. Each comes round again only
	// after the 12 others, and the list must still fill.
	rds_reset();
	for (int i = 0; i < 2; i++) for (int k = 0; k < 13; k++)
		rds_group(0, pi1, (uint16_t)(k & 3), (uint16_t)((k ? 2 * k : 249) << 8 | (2 * k + 1)), 0x4141);
	{ uint32_t k[RDS_NAF]; int n = rds_af(k, RDS_NAF);
	  CHECK(n == (RDS_NAF < 25 ? RDS_NAF : 25), "a full 25 frequency list fills: n=%d", n); }

	// 16. AF: a pair heard once on one frequency cannot complete on another. A retune (bcast_af_tune
	// calls rds_retuned) drops the window, so one block there starts it again.
	rds_reset();
	rds_group(0, pi1, 0x0001, (uint16_t)(99 << 8 | 41), 0x4141);	// one pair, once, on this station
	{ uint32_t k[8]; int n = rds_af(k, 8);
	  CHECK(n == 0, "a single AF pair is not admitted yet: n=%d", n); }
	rds_retuned();							// the hunt tunes another frequency
	rds_group(0, pi1, 0x0002, (uint16_t)(99 << 8 | 41), 0x4141);	// the same pair once there
	{ uint32_t k[8]; int n = rds_af(k, 8);
	  CHECK(n == 0, "one pair across a retune is not admitted: n=%d", n); }
	rds_group(0, pi1, 0x0003, (uint16_t)(99 << 8 | 41), 0x4141);	// twice on the new frequency: now it is
	{ uint32_t k[8]; int n = rds_af(k, 8);
	  CHECK(n == 2 && k[0] == 97400 && k[1] == 91600, "two pairs on the new frequency are admitted: n=%d", n); }

	// 17. an AF tried keeps the PI of the station it came from until the new one reads clean:
	// the hunt's "same station" test must not see a stale PI as the current one
	rds_reset();
	for (int s = 0; s < 4; s++) g0(0, pi1, s, "KXYZ FM ");
	{ uint16_t pn = rds_pi_now(); CHECK(pn == pi1, "the station's own PI before the retune: %04X", pn); }
	rds_retuned();
	{ uint16_t pn = rds_pi_now(); CHECK(!pn, "a retune clears the current PI: %04X", pn); }
	rds_group(0, pi1, 0x0001, (uint16_t)(99 << 8 | 41), 0x4141);	// a block A of the same station again
	{ uint16_t pn = rds_pi_now(); CHECK(pn == pi1, "the same station's PI comes back: %04X", pn); }

	printf("rds_test: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
