// D-STAR slow-data text (WaveX 1.8, queztor #251): the blocks are taken only in order within one transmission, so a
// block that arrives out of order, a duplicate, or a start at block 2 is dropped, and the message reaches the inbox
// whole. A new header starts a new message: the rest of an old one does not join the new callsign. Needs gcc only.
#include <stdio.h>
#include <string.h>
#include "../src/dstar.h"
static int fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } else printf("ok   %s\n", m); } while (0)
int voice_room(void) { return 1; }
void voice_out(const int16_t *p) { (void)p; }
void voice_idle_check(void) {}
void dstar_test_voice(const uint8_t *v) { (void)v; }	// the air test's hook, unused here
static uint32_t tk; uint32_t board_ticks(void) { return tk; }
void dstar_test_text_reset(void);
void dstar_test_text_block(int n, const char *t);
void dstar_test_header(const uint8_t *h);
void dstar_test_header_slow(const uint8_t h[41]);
static void header(uint8_t *h, const char *call, const char *sfx)	// MY at h+27 (8), the suffix at h+35 (4)
{
	memset(h, ' ', 41);
	memcpy(h + 27, call, strlen(call));
	if (*sfx) memcpy(h + 35, sfx, strlen(sfx));
}
int main(void)
{
	dstar_test_text_reset();
	dstar_test_text_block(0, "ABCDE"); dstar_test_text_block(1, "FGHIJ");
	dstar_test_text_block(2, "KLMNO"); dstar_test_text_block(3, "PQRST");
	CHECK(!strcmp(dstar.text, "ABCDEFGHIJKLMNOPQRST"), "in order: the whole message");

	dstar_test_text_reset();
	dstar_test_text_block(0, "AAAAA"); dstar_test_text_block(2, "CCCCC");
	CHECK(dstar.text[0] == 0, "out of order: a missed block drops the message");

	dstar_test_text_reset();
	dstar_test_text_block(2, "CCCCC");
	CHECK(dstar.text[0] == 0, "start at block 2: nothing yet");

	dstar_test_text_reset();
	dstar_test_text_block(0, "AAAAA"); dstar_test_text_block(0, "BBBBB");
	dstar_test_text_block(1, "CCCCC"); dstar_test_text_block(2, "DDDDD"); dstar_test_text_block(3, "EEEEE");
	CHECK(!strcmp(dstar.text, "BBBBBCCCCCDDDDDEEEEE"), "a duplicate block 0 restarts the message");

	dstar_test_text_reset();
	dstar_test_text_block(0, "AAAAA"); dstar_test_text_block(1, "BBBBB");
	dstar_test_text_block(2, "CCCCC"); dstar_test_text_block(3, "DDDDD"); dstar_test_text_block(3, "EEEEE");
	CHECK(!strcmp(dstar.text, "AAAAABBBBBCCCCCDDDDD"), "a duplicate last block is ignored");

	uint8_t h[41];
	header(h, "ABCDEFGH", "WXYZ");
	dstar_test_header(h);
	CHECK(!strcmp(dstar.my, "ABCDEFGH/WXYZ"), "the longest caller and suffix fit with a NUL");

	dstar_test_text_reset();
	dstar_test_text_block(0, "AAAAA"); dstar_test_text_block(1, "BBBBB");
	header(h, "NEWCALL", "WX");
	dstar_test_header(h);
	dstar_test_text_block(2, "CCCCC"); dstar_test_text_block(3, "DDDDD");
	CHECK(dstar.text[0] == 0, "a new header drops the rest of the old message");

	uint8_t bad[41], good[41];
	dstar_header_make(bad, "OLDCALL", "X", "CQCQCQ", "DIRECT", "DIRECT"); bad[38] ^= 0xFF; bad[40] ^= 0xFF;
	dstar_test_header_slow(bad);
	dstar_header_make(good, "NEWCALL", "WX", "CQCQCQ", "DIRECT", "DIRECT");
	dstar_test_header_slow(good);
	dstar_test_text_block(2, "CCCCC"); dstar_test_text_block(3, "DDDDD");
	CHECK(dstar.text[0] == 0, "a header after a failed air header drops the rest of the old message");
	CHECK(!strcmp(dstar.my, "NEWCALL/WX"), "the later valid header applies");

	printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	return fails;
}
