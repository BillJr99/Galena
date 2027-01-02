// host test: the 'c' answer's channel records (src/pcread.c pcread_chans), pinned against
// src/chans.h. The PC's Channel Manager reads this answer, so five things must hold:
//   * the 14-byte name field round-trips;
//   * the last two characters of a 16-character name travel in record bytes 35-36 of the
//     answer only (src/pcread.h:33), and only when the radio's channel still carries them:
//     a record holds 14 characters, so a channel read back from flash has none to send;
//   * on a WaveX 1.7 digital record (byte 28 bit 7) the answer still replaces bytes 35-36
//     with those name characters, while the mode settings in bytes 22-25 and 37-39 are
//     reported untouched and the record in flash is not written at all;
//   * byte 26 bit 6 ("left out of scans") comes from the radio's own decision
//     (radio_chan_skip), not from the stored record, and the other flag bits stay as stored;
//   * the page's zone, first position and count are right, including a page from the middle
//     and an empty zone.
// No radio, no cable, no flash chip: chans.c and pcread.c run against a byte array.
#include <stdio.h>
#include <string.h>
#include "../src/chans.h"
#include "../src/flash.h"
#include "../src/pcread.h"

static unsigned char fl[0x30000];
uint8_t port_sect[4096];
int flash_read(uint32_t a, void *b, uint32_t n) { if (a < FLASH_CH || n > FLASH_CH_END - a) { memset(b, 0xFF, n); return 1; } memcpy(b, fl + a - FLASH_CH, n); return 1; }
int flash_save(uint32_t a, const void *b, uint32_t n)
{
	if (a < FLASH_CH || n > FLASH_CH_END - a) { printf("bad save %lx\n", (unsigned long)a); return 0; }
	// the real chip changes erased bytes in place; this one rewrites the whole 4 KB sector
	while (n) {
		uint32_t base = a & ~4095u, off = a & 4095u, k = 4096 - off < n ? 4096 - off : n;
		memcpy(fl + base - FLASH_CH + off, b, k);
		a += k; b = (const uint8_t *)b + k; n -= k;
	}
	return 1;
}

// ---- the radio.c answers pcread.c uses, reduced to this fixture's zones ----
// Zones 0-2 (WaveX, Memories, Repeaters) have no channels here, so a page asked of one is
// the empty case at the end.
static int skip_of(int z, int i);
int zone_count(void) { return 3 + chans_zones(); }
int zone_len(int z) { return z >= 3 ? chans_zone_len(z - 3) : 0; }
const chan_t *zone_chan(int z, int i) { return z >= 3 ? chans_get(z - 3, i) : 0; }
int radio_chan_skip(int z, int i) { return skip_of(z, i); }
int iddb_count(void) { return 0; }
int radio_repeaters_web(void) { return 0; }
int radio_zone_ch(int z) { (void)z; return 0; }
int ui_zone_shown(int z) { (void)z; return 0; }
int zone_is_mine(int z) { return z >= 3 && z < zone_count(); }
int zone_is_codeplug(int z) { (void)z; return 0; }
const char *zone_name(int z) { return z >= 3 ? chans_zone_name(z - 3) : "builtin"; }
void ui_pc_note(const char *what, uint32_t done, uint32_t total, int fin) { (void)what; (void)done; (void)total; (void)fin; }

static int skips[8][64];						// one left-out-of-scans bit per channel
static int skip_of(int z, int i) { return (z < 8 && i < 64) ? skips[z][i] : 0; }

static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } else printf("ok   %s\n", m); } while (0)

static void add(int z, const char *name, uint32_t rx, uint32_t tx)
{
	chan_t c; memset(&c, 0, sizeof c);
	memcpy(c.name, name, strlen(name)); c.name[sizeof c.name - 1] = 0;
	c.rx = rx; c.tx = tx; c.wide = 1; c.cc = 1; c.ts = 1;
	if (!chans_add(z, -1, &c)) { printf("add failed\n"); fails++; }
}

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

// one byte of the channel area, for building a record exactly as a 1.7 writer would leave it
static void put(int addr, int off, uint8_t v) { uint8_t b = v; flash_save(addr + off, &b, 1); }

// A zone "Raw" holding one marked P25 record. Bytes 22-25 and 37-39 are the mode settings;
// 35-36 are where the cable answer puts the name tail, so they are filled with something
// recognisably not name text.
static const int RAW_REC = 0;						// its record number
static void build_p25_area(void)
{
	memset(fl, 0xFF, sizeof fl);
	const uint32_t hdr = FLASH_CH, memb = FLASH_CH + 4096u, recs = FLASH_CH + 3u * 4096u;
	uint8_t h[16]; memset(h, 0, sizeof h);
	memcpy(h, "WXC1", 4); h[4] = 1; h[5] = 0;			// one zone
	flash_save(hdr, h, 16);
	uint8_t e[24]; memset(e, 0, sizeof e);
	memcpy(e, "Raw", 3); e[16] = 0; e[17] = 0; e[18] = 1; e[19] = 0;	// first member 0, one member
	flash_save(hdr + 16, e, 24);
	uint8_t m[2] = { (uint8_t)RAW_REC, 0 };
	flash_save(memb, m, 2);
	for (int i = 0; i < CH_REC; i++) put(recs, CH_REC * RAW_REC + i, 0xFF);
	for (int i = 0; i < 14; i++) put(recs, CH_REC * RAW_REC + i, (uint8_t)"P25 settings channel"[i]);
	put(recs, CH_REC * RAW_REC + 14, 438425000 & 255);			// rx
	put(recs, CH_REC * RAW_REC + 15, (438425000 >> 8) & 255);
	put(recs, CH_REC * RAW_REC + 16, (438425000 >> 16) & 255);
	put(recs, CH_REC * RAW_REC + 17, (438425000 >> 24) & 255);
	put(recs, CH_REC * RAW_REC + 18, 430850000 & 255);			// tx
	put(recs, CH_REC * RAW_REC + 19, (430850000 >> 8) & 255);
	put(recs, CH_REC * RAW_REC + 20, (430850000 >> 16) & 255);
	put(recs, CH_REC * RAW_REC + 21, (430850000 >> 24) & 255);
	put(recs, CH_REC * RAW_REC + 22, 0x11);put(recs, CH_REC * RAW_REC + 23, 0x22);	// settings, kept
	put(recs, CH_REC * RAW_REC + 24, 0x33);put(recs, CH_REC * RAW_REC + 25, 0x44);
	put(recs, CH_REC * RAW_REC + 26, 0x01);					// wide
	put(recs, CH_REC * RAW_REC + 27, 3);					// P25
	put(recs, CH_REC * RAW_REC + 28, 0x80 | 0x20);				// bit 7 set, bits 5-6 settings
	put(recs, CH_REC * RAW_REC + 29, 4);					// squelch
	put(recs, CH_REC * RAW_REC + 30, 0x01);put(recs, CH_REC * RAW_REC + 31, 0x02);	// talk group
	put(recs, CH_REC * RAW_REC + 32, 0x03);put(recs, CH_REC * RAW_REC + 33, 0x04);
	put(recs, CH_REC * RAW_REC + 34, 2);					// receive list
	put(recs, CH_REC * RAW_REC + 35, 0xDE);put(recs, CH_REC * RAW_REC + 36, 0xAD);	// settings, not text
	put(recs, CH_REC * RAW_REC + 37, 0x37);put(recs, CH_REC * RAW_REC + 38, 0x38);put(recs, CH_REC * RAW_REC + 39, 0x39);
}

int main(void)
{
	memset(fl, 0xFF, sizeof fl);
	chans_load(); if (chans_zones()) { printf("the erased area is not empty\n"); return 1; }
	if (chans_new_zone("Mine") != 0) { printf("no zone\n"); return 1; }
	chans_load();

	// entry 0: a 14-character name, exactly the field. entry 1: added short, then given its
	// last two characters by the on-radio editor (a chan_t holds 16, a record 14). entry 2:
	// a short name, receive only.
	add(0, "ABCDEFGHIJKLMN", 146520000, 146520000);
	add(0, "0123456789abcd", 438425000, 430850000);
	add(0, "Short", 446000000, 0);
	CHECK(chans_zone_len(0) == 3, "the zone holds three channels");
	{
		const chan_t *c = chans_get(0, 1);			// Only the test edits the RAM cache to model a 16-character name.
		memcpy((char *)c->name + 14, "XY", 3);			// name[14], name[15], name[16]
	}
	CHECK(memcmp(chans_get(0, 1)->name, "0123456789abcd", 14) == 0, "the stored record keeps its 14 characters");

	uint8_t o[1024];
	int len = pcread_chans(3, 0, o);
	CHECK(len == 4 + 3 * CH_REC, "'c' answers 4 + 3 x 40 bytes");
	CHECK(o[0] == 3 && o[1] == 0 && o[2] == 0 && o[3] == 3, "the page names zone 3, first 0, three records");

	// names
	CHECK(memcmp(o + 4, "ABCDEFGHIJKLMN", 14) == 0, "a 14-character name fills the field");
	CHECK(o[4 + 35] == 0 && o[4 + 36] == 0, "a 14-character name leaves 35-36 zero");
	CHECK(memcmp(o + 4 + 40, "0123456789abcd", 14) == 0, "a 16-character name keeps its first 14");
	CHECK(o[4 + 40 + 35] == 'X' && o[4 + 40 + 36] == 'Y', "the last two characters ride in bytes 35-36 of the answer");
	CHECK(memcmp(o + 4 + 80, "Short", 5) == 0, "a short name stays short");

	// frequencies, and the receive-only case
	CHECK(rd32(o + 4 + 14) == 146520000 && rd32(o + 4 + 18) == 146520000, "the first channel's frequencies are as stored");
	CHECK(rd32(o + 4 + 40 + 14) == 438425000 && rd32(o + 4 + 40 + 18) == 430850000, "the second channel's frequencies are as stored");
	CHECK(rd32(o + 4 + 80 + 14) == 446000000 && rd32(o + 4 + 80 + 18) == 0, "the receive-only channel keeps tx 0");

	// byte 26 bit 6 is the radio's decision; the stored flags keep their other bits
	skips[3][1] = 1;						// the second channel is left out of scans
	len = pcread_chans(3, 0, o);
	CHECK(len == 4 + 3 * CH_REC, "re-read after the skip change");
	CHECK((o[4 + 26] & 0x40) == 0, "channel 0 stays in scans");
	CHECK((o[4 + 40 + 26] & 0x40) != 0, "channel 1 carries bit 6 from the radio, not from the record");
	CHECK((o[4 + 80 + 26] & 0x40) == 0, "channel 2 stays in scans");
	CHECK((o[4 + 40 + 26] & ~0x40) == 1, "bit 6 does not disturb the stored wide/group/AM/power bits");
	skips[3][1] = 0;

	// flags bit 7 (our P25 caller-name switch) is stored and survives the answer
	{ chan_t c = *chans_get(0, 0); c.alias = 1; CHECK(chans_set(0, 0, &c), "store the alias bit"); }
	len = pcread_chans(3, 0, o);
	CHECK((o[4 + 26] & 0x80) != 0, "channel 0 carries flags bit 7");
	CHECK((o[4 + 40 + 26] & 0x80) == 0, "channel 1 has no bit 7");

	// a page from the middle: first position honoured, count is what is left, not what is asked
	len = pcread_chans(3, 1, o);
	CHECK(len == 4 + 2 * CH_REC, "from first 1 two records fit the page");
	CHECK(o[0] == 3 && o[1] == 1 && o[2] == 0 && o[3] == 2, "the page names zone 3, first 1, two records");
	CHECK(memcmp(o + 4, "0123456789abcd", 14) == 0, "the middle page starts at the right channel");

	// the same channel after a reload: 14 characters, no tail, and giving it two brings them back
	chans_load();
	CHECK(strlen(chans_get(0, 1)->name) == 14, "a channel reloaded from its record holds 14 characters");
	pcread_chans(3, 1, o);
	CHECK(o[4 + 35] == 0 && o[4 + 36] == 0, "a reloaded channel sends no tail");
	memcpy((char *)chans_get(0, 1)->name + 14, "XY", 3);
	pcread_chans(3, 1, o);
	CHECK(o[4 + 35] == 'X' && o[4 + 36] == 'Y', "the editor's two characters come back in the answer");

	// Extend the same zone beyond one cable page. Each record has a distinct frequency.
	enum { N = PCR_CPAGE + 5 };
	for (int i = 3; i < N; ++i) add(0, "Page", 146520000u + 25000u * i, 0);
	chans_load();
	CHECK(chans_zone_len(0) == N, "the zone exceeds a full page");
	// The cable index is unsigned. Only a direct caller can pass a negative index.
	const int first[] = { 0, 5, PCR_CPAGE, N, N + 1, 65535, -1 };
	const int count[] = { PCR_CPAGE, PCR_CPAGE, 5, 0, 0, 0, 0 };
	for (unsigned i = 0; i < sizeof first / sizeof first[0]; ++i) {
		uint8_t page[4 + N * CH_REC + 1];
		memset(page, 0xA5, sizeof page);
		int expected = 4 + count[i] * CH_REC;
		CHECK(pcread_chans(3, first[i], page) == expected, "reply length respects the page and zone limits");
		CHECK(page[0] == 3 && (page[1] | page[2] << 8) == (uint16_t)first[i] && page[3] == count[i], "page header");
		if (count[i]) {
			int last = first[i] + count[i] - 1;
			CHECK(rd32(page + expected - CH_REC + 14) == 146520000u + 25000u * last, "last channel on page");
		}
		size_t k = expected;
		while (k < sizeof page && page[k] == 0xA5) ++k;
		CHECK(k == sizeof page, "no writes beyond the reply");
	}

	// ---- the marked P25 record: the cable tail wins at 35-36, the rest is untouched ----
	build_p25_area();
	const uint32_t recs = FLASH_CH + 3u * 4096u;
	uint8_t before[CH_REC]; flash_read(recs + CH_REC * RAW_REC, before, CH_REC);
	chans_load();
	CHECK(chans_zone_len(0) == 1, "the raw zone holds one channel");
	{
		const chan_t *c = chans_get(0, 0);
		CHECK(c->digital == 3, "the record reads as P25");
		CHECK(c->settings_mode == 3, "its settings are recognised as its own mode");
		CHECK(memcmp(c->xt, "\x11\x22\x33\x44", 4) == 0, "bytes 22-25 decode as the settings");
		CHECK(c->xb[0] == 0xDE && c->xb[1] == 0xAD, "bytes 35-36 decode as the settings");
		CHECK(c->xb[2] == 0x37 && c->xb[3] == 0x38 && c->xb[4] == 0x39, "bytes 37-39 decode as the settings");
	}
	// give it two name characters, as the on-radio editor would on a 16-character name
	memcpy((char *)chans_get(0, 0)->name + 14, "PQ", 3);
	len = pcread_chans(3, 0, o);
	CHECK(len == 4 + CH_REC, "the raw zone answers one record");
	CHECK(o[4 + 35] == 'P' && o[4 + 36] == 'Q', "the cable answer replaces bytes 35-36 with the name tail");
	CHECK(o[4 + 22] == 0x11 && o[4 + 23] == 0x22 && o[4 + 24] == 0x33 && o[4 + 25] == 0x44,
		"bytes 22-25 still report the settings");
	CHECK(o[4 + 37] == 0x37 && o[4 + 38] == 0x38 && o[4 + 39] == 0x39,
		"bytes 37-39 still report the settings");
	CHECK(o[4 + 28] == (0x80 | 0x20), "byte 28 still reports the marker and its bits 5-6");
	CHECK(o[4 + 27] == 3 && o[4 + 34] == 2, "digital mode and receive list survive");
	CHECK(rd32(o + 4 + 14) == 438425000 && rd32(o + 4 + 18) == 430850000, "the P25 frequencies are as stored");
	{
		uint8_t after[CH_REC]; flash_read(recs + CH_REC * RAW_REC, after, CH_REC);
		CHECK(memcmp(before, after, CH_REC) == 0, "answering 'c' does not write the record in flash");
		CHECK(after[35] == 0xDE && after[36] == 0xAD, "the record's bytes 35-36 in flash are unchanged");
	}

	// an empty builtin zone, and a zone past the list, both answer a header and nothing else
	CHECK(pcread_chans(0, 0, o) == 4 && o[0] == 0 && o[3] == 0, "a builtin zone answers 4 bytes, no records");
	CHECK(pcread_chans(9, 0, o) == 4 && o[3] == 0, "a zone outside the test fixture answers 4 bytes, no records");

	printf("%s: %d failure(s)\n", fails ? "PCREAD CHANS" : "pcread_chans", fails);
	return fails != 0;
}
