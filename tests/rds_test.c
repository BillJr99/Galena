// SPDX-License-Identifier: GPL-3.0-or-later
// RDS groups into the name, text and PI code (src/rds.c): a strong steady station, a weaker one that misses pieces and
// only corrects its PI blocks, a name that scrolls (with and without a radio text), 2B text, block E ignored.
//   cc -Isrc -o t tests/rds_test.c src/rds.c && ./t
#include <stdio.h>
#include <string.h>
#include "rds.h"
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

	printf("rds_test: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
