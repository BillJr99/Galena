// host test: a write that fails halfway must leave no half-written record, no lost channel and no zone table that
// disagrees with the member list (chans.c record_write, chans_move, chans_add, chans_remove, chans_delete_zone,
// chans_remove_where).
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../src/chans.h"
#include "../src/flash.h"
static unsigned char fl[0x30000];
uint8_t port_sect[4096];
static uint32_t fail_save_a, fail_read_a;	// the next save/read at this base fails this many times
static int fail_save_n, fail_read_n;
int flash_read(uint32_t a, void *b, uint32_t n) {
	if (a < FLASH_CH || n > FLASH_CH_END - a) { memset(b, 0xFF, n); return 1; }
	if (fail_read_n && a == fail_read_a) { fail_read_n--; return 0; }
	memcpy(b, fl + a - FLASH_CH, n); return 1;
}
int flash_save(uint32_t a, const void *b, uint32_t n) {
	if (a < FLASH_CH || n > FLASH_CH_END - a || (a & 4095)) { printf("bad save %x\n", a); exit(1); }
	if (fail_save_n && a == fail_save_a) { fail_save_n--; return 0; }
	memcpy(fl + a - FLASH_CH, b, n); return 1;
}
static chan_t mk(const char *name, uint32_t rx) { chan_t c; memset(&c, 0, sizeof c); strncpy(c.name, name, 14); c.rx = rx; c.tx = rx; c.cc = 1; c.ts = 1; return c; }
static int add_ch(int z, const char *nm, uint32_t rx) { chan_t c = mk(nm, rx); return chans_add(z, -1, &c); }
static uint32_t rx_at(int z, int i) { const chan_t *c = chans_get(z, i); return c ? c->rx : 0xFFFFFFFFu; }
static const char *name_at(int z, int i) { const chan_t *c = chans_get(z, i); return c ? c->name : ""; }
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static int drop_x1(const chan_t *c) { return c->rx == 600000001u; }
static int drop_all(const chan_t *c) { (void)c; return 1; }
// the whole member list as the zone table and the flash hold it: rx of every channel of every zone
static uint32_t sb[4200], sa[4200];
static void snap(uint32_t *v, int *n)
{
	chans_load();
	*n = 0;
	for (int z = 0; z < chans_zones(); z++) {
		int len = chans_zone_len(z);
		for (int i = 0; i < len && *n < 4200; i++) { const chan_t *c = chans_get(z, i); v[(*n)++] = c ? c->rx : 0xFFFFFFFFu; }
	}
}
// the raw member list (both sectors), for checking every entry and not just the channels a zone names
#define T_MEMB (FLASH_CH + 4096u)
static uint8_t mb_a[8192], mb_b[8192], mb_e[8192];
static void put16b(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static uint16_t get16b(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static void memb_snap(uint8_t *v) { memcpy(v, fl + (T_MEMB - FLASH_CH), 8192); }
static int memb_same(const uint8_t *a, const uint8_t *b) { return !memcmp(a, b, 8192); }
// a move takes the entry at p and puts it at q, the ones between shifting one place toward p
static void memb_move_expect(const uint8_t *b, int p, int q, uint8_t *e)
{
	memcpy(e, b, 8192);
	uint16_t v = get16b(b + 2 * p);
	if (p < q) for (int k = p; k < q; k++) put16b(e + 2 * k, get16b(b + 2 * (k + 1)));
	else for (int k = p; k > q; k--) put16b(e + 2 * k, get16b(b + 2 * (k - 1)));
	put16b(e + 2 * q, v);
}
// one zone holding the whole member list (the records are not unique: only CH_RECS exist, the list is u16 numbers)
static void fill_full(void)
{
	memset(fl, 0xFF, sizeof fl);
	uint8_t h[16]; memset(h, 0, sizeof h);
	memcpy(h, "WXC1", 4); put16b(h + 4, 1); put16b(h + 6, 0); memset(h + 8, 0, 8);
	memcpy(fl, h, 16);
	uint8_t e[24]; memset(e, 0, sizeof e);
	memcpy(e, "FULL", 4); put16b(e + 16, 0); put16b(e + 18, CH_MEMBERS); e[20] = 0;
	memcpy(fl + 16, e, 24);
	for (int k = 0; k < CH_MEMBERS; k++) put16b(fl + (T_MEMB - FLASH_CH) + 2 * k, (uint16_t)(k % CH_RECS));
	chans_load();
}
int main(void) {
	memset(fl, 0x5A, sizeof fl); fail_save_n = fail_read_n = 0;
	chans_load();
	if (chans_new_zone("Z") != 0) return 1;

	// 1. record_write: record 102 straddles a sector boundary (16 bytes in one, 24 in the next); the second write fails
	for (int i = 0; i < 103; i++) { char nm[8]; snprintf(nm, sizeof nm, "C%03d", i); if (!add_ch(0, nm, 100000000u + (uint32_t)i)) return 1; }
	CHECK(chans_rec_of(0, 102) == 102, "record 102 is the 103rd channel");
	chan_t c2 = mk("NEW", 100000999u);
	fail_save_a = FLASH_CH + 3u * 4096u + 4096u; fail_save_n = 1;		// the second sector of record 102
	CHECK(!chans_set(0, 102, &c2), "a set whose second sector write fails is refused");
	CHECK(rx_at(0, 102) == 100000102u && !strcmp(name_at(0, 102), "C102"), "the record is not half written: %s %u", name_at(0, 102), rx_at(0, 102));
	fail_save_n = 0;

	// 2. chans_move: the reinsert write fails after the remove shifted the list. The zone's members are above the
	// member list's first sector, so the remove writes only the upper sector and the reinsert's lower-sector write
	// is the one that fails.
	if (chans_new_zone("BIG") != 1) return 1;
	for (int i = 0; i < 2049; i++) { char nm[8]; snprintf(nm, sizeof nm, "B%04d", i); if (!add_ch(1, nm, 150000000u + (uint32_t)i)) return 1; }
	if (chans_new_zone("M") != 2) return 1;
	if (!add_ch(2, "M0", 200000000u) || !add_ch(2, "M1", 200000001u) || !add_ch(2, "M2", 200000002u)) return 1;
	fail_save_a = FLASH_CH + 4096u; fail_save_n = 1;		// the reinsert's lower-sector write
	CHECK(!chans_move(2, 0, 2), "a move whose reinsert write fails is refused");
	CHECK(chans_zone_len(2) == 3, "the zone still holds three: %d", chans_zone_len(2));
	CHECK(rx_at(2, 0) == 200000000u && rx_at(2, 1) == 200000001u && rx_at(2, 2) == 200000002u,
		"the list is put back: %u %u %u", rx_at(2, 0), rx_at(2, 1), rx_at(2, 2));
	fail_save_n = 0;

	// 3. chans_add: header_write fails after the member list moved
	if (chans_new_zone("W") != 3) return 1;
	if (!add_ch(3, "W0", 300000000u) || !add_ch(3, "W1", 300000001u)) return 1;
	chan_t wx = mk("WX", 300000002u);
	fail_save_a = FLASH_CH; fail_save_n = 1;		// the header write
	CHECK(!chans_add(3, -1, &wx), "an add whose header write fails is refused");
	CHECK(chans_zone_len(3) == 2, "the zone length is rolled back: %d", chans_zone_len(3));
	CHECK(rx_at(3, 0) == 300000000u && rx_at(3, 1) == 300000001u, "the member list is rolled back");
	chans_load();
	CHECK(chans_zone_len(3) == 2, "after a reload the zone length is still 2: %d", chans_zone_len(3));
	CHECK(rx_at(3, 0) == 300000000u && rx_at(3, 1) == 300000001u, "after a reload the list is unchanged");

	// 4. chans_remove: header_write fails after the list closed
	if (chans_new_zone("R") != 4) return 1;
	if (!add_ch(4, "R0", 400000000u) || !add_ch(4, "R1", 400000001u) || !add_ch(4, "R2", 400000002u)) return 1;
	fail_save_a = FLASH_CH; fail_save_n = 1;
	CHECK(!chans_remove(4, 1), "a remove whose header write fails is refused");
	CHECK(chans_zone_len(4) == 3, "the zone still holds three: %d", chans_zone_len(4));
	CHECK(rx_at(4, 0) == 400000000u && rx_at(4, 1) == 400000001u && rx_at(4, 2) == 400000002u, "the list is put back");
	chans_load();
	CHECK(chans_zone_len(4) == 3 && rx_at(4, 1) == 400000001u, "after a reload the list is unchanged");

	// 5. chans_delete_zone: header_write fails after the zone entry went and the list closed
	if (chans_new_zone("D") != 5) return 1;
	if (!add_ch(5, "D0", 500000000u) || !add_ch(5, "D1", 500000001u)) return 1;
	if (chans_new_zone("X") != 6) return 1;
	if (!add_ch(6, "X0", 600000000u) || !add_ch(6, "X1", 600000001u) || !add_ch(6, "X2", 600000002u)) return 1;
	fail_save_a = FLASH_CH; fail_save_n = 1;
	CHECK(!chans_delete_zone(5), "a delete whose header write fails is refused");
	CHECK(chans_zones() == 7, "the zone table is put back: %d zones", chans_zones());
	CHECK(chans_zone_len(5) == 2 && rx_at(5, 0) == 500000000u && rx_at(5, 1) == 500000001u, "the deleted zone is still there");
	CHECK(chans_zone_len(6) == 3 && rx_at(6, 0) == 600000000u, "the zone after it is still there");
	CHECK(chans_zone_len(4) == 3 && rx_at(4, 0) == 400000000u, "the zones before it are unchanged");
	chans_load();
	CHECK(chans_zones() == 7 && chans_zone_len(5) == 2 && chans_zone_len(6) == 3, "after a reload the zone table is unchanged");
	CHECK(rx_at(5, 0) == 500000000u && rx_at(6, 0) == 600000000u, "after a reload the member list is unchanged");

	// 6. chans_remove_where: header_write fails after the list closed
	fail_save_a = FLASH_CH; fail_save_n = 1;
	CHECK(chans_remove_where(6, drop_x1) == -1, "a remove_where whose header write fails is refused");
	CHECK(chans_zone_len(6) == 3, "the zone still holds three: %d", chans_zone_len(6));
	CHECK(rx_at(6, 0) == 600000000u && rx_at(6, 1) == 600000001u && rx_at(6, 2) == 600000002u, "the list is put back");
	chans_load();
	CHECK(chans_zone_len(6) == 3 && rx_at(6, 1) == 600000001u, "after a reload the list is unchanged");

	// 7. members_insert: the list is past the first sector and the entry goes below it, so both sectors are written,
	// the upper one first. The lower one's save fails: the upper one is already shifted.
	int sn, sn2;
	snap(sb, &sn);
	chan_t ad = mk("AD", 150099999u);
	fail_save_a = FLASH_CH + 4096u; fail_save_n = 1;		// the insert's lower-sector write (the upper one went first)
	CHECK(!chans_add(1, 0, &ad), "an add whose lower member write fails is refused");
	CHECK(chans_zone_len(1) == 2049, "the zone length is unchanged: %d", chans_zone_len(1));
	snap(sa, &sn2);
	CHECK(sn == sn2 && !memcmp(sb, sa, (size_t)sn * sizeof *sb), "the member list is unchanged (%d and %d entries)", sn, sn2);
	fail_save_n = 0;

	// 8. members_remove: the lower sector is written first and the upper one's save fails
	snap(sb, &sn);
	fail_save_a = FLASH_CH + 8192u; fail_save_n = 1;		// the remove's upper-sector write (the lower one went first)
	CHECK(!chans_remove(1, 0), "a remove whose upper member write fails is refused");
	CHECK(chans_zone_len(1) == 2049, "the zone length is unchanged: %d", chans_zone_len(1));
	snap(sa, &sn2);
	CHECK(sn == sn2 && !memcmp(sb, sa, (size_t)sn * sizeof *sb), "the member list is unchanged (%d and %d entries)", sn, sn2);
	fail_save_n = 0;

	// 9. the same two-sector write inside chans_delete_zone and chans_remove_where
	snap(sb, &sn);
	fail_save_a = FLASH_CH + 8192u; fail_save_n = 1;		// the closing pass's upper sector (the lower one went first)
	CHECK(!chans_delete_zone(1), "a delete whose upper member write fails is refused");
	CHECK(chans_zones() == 7 && chans_zone_len(1) == 2049, "the zones are unchanged: %d zones, %d in it", chans_zones(), chans_zone_len(1));
	snap(sa, &sn2);
	CHECK(sn == sn2 && !memcmp(sb, sa, (size_t)sn * sizeof *sb), "the member list is unchanged (%d and %d entries)", sn, sn2);
	fail_save_n = 0;

	snap(sb, &sn);
	fail_save_a = FLASH_CH + 8192u; fail_save_n = 1;
	CHECK(chans_remove_where(1, drop_all) == -1, "a remove_where whose upper member write fails is refused");
	CHECK(chans_zones() == 7 && chans_zone_len(1) == 2049, "the zones are unchanged: %d zones, %d in it", chans_zones(), chans_zone_len(1));
	snap(sa, &sn2);
	CHECK(sn == sn2 && !memcmp(sb, sa, (size_t)sn * sizeof *sb), "the member list is unchanged (%d and %d entries)", sn, sn2);
	fail_save_n = 0;

	// 10. chans_add at place 0 of a zone that is not the last: the undo must put the whole member list back,
	// not just up to the old length (which would blank the last entry and leave a stale one past it)
	memb_snap(mb_a);
	chan_t a0 = mk("A0", 700000000u);
	fail_save_a = FLASH_CH; fail_save_n = 1;		// the header write
	CHECK(!chans_add(2, 0, &a0), "an add at place 0 whose header write fails is refused");
	CHECK(chans_zone_len(2) == 3, "the zone length is rolled back: %d", chans_zone_len(2));
	memb_snap(mb_b);
	CHECK(memb_same(mb_a, mb_b), "the member list is put back byte for byte");
	chans_load();
	CHECK(chans_zone_len(2) == 3 && rx_at(2, 0) == 200000000u && rx_at(2, 2) == 200000002u, "after a reload the zone is unchanged");
	memb_snap(mb_b);
	CHECK(memb_same(mb_a, mb_b), "after a reload the member list is unchanged");
	fail_save_n = 0;

	// 11. chans_remove from a full list (CH_MEMBERS): the undo must put the list back even though the
	// length it computes is already at the ceiling
	fill_full();
	memb_snap(mb_a);
	fail_save_a = FLASH_CH; fail_save_n = 1;		// the header write
	CHECK(!chans_remove(0, 0), "a remove from a full list whose header write fails is refused");
	CHECK(chans_zone_len(0) == CH_MEMBERS, "the zone length is rolled back: %d", chans_zone_len(0));
	memb_snap(mb_b);
	CHECK(memb_same(mb_a, mb_b), "the full member list is put back byte for byte");
	chans_load();
	CHECK(chans_zone_len(0) == CH_MEMBERS, "after a reload the zone length is still %d: %d", CH_MEMBERS, chans_zone_len(0));
	memb_snap(mb_b);
	CHECK(memb_same(mb_a, mb_b), "after a reload the full member list is unchanged");
	fail_save_n = 0;

	// 12. chans_move within a full list: a move changes no length, so the ceiling must not refuse it
	fill_full();
	memb_snap(mb_a);
	CHECK(chans_move(0, 0, 1) == 1, "a move within a full list works");
	memb_move_expect(mb_a, 0, 1, mb_e);
	memb_snap(mb_b);
	CHECK(memb_same(mb_e, mb_b), "the move took the entry and put it one place later");

	// 13. the same move when a member write fails: the original list comes back. The move stays in the
	// upper sector, so the remove writes only that sector and the failed lower write is the reinsert's
	fill_full();
	memb_snap(mb_a);
	fail_save_a = T_MEMB; fail_save_n = 1;			// the reinsert's lower-sector write (it goes second)
	CHECK(!chans_move(0, 3000, 3001), "a move in a full list whose write fails is refused");
	memb_snap(mb_b);
	CHECK(memb_same(mb_a, mb_b), "the member list is put back byte for byte");
	chans_load();
	memb_snap(mb_b);
	CHECK(memb_same(mb_a, mb_b), "after a reload the member list is unchanged");
	fail_save_n = 0;

	printf("%s\n", fails ? "chans_rollback_test: FAIL" : "chans_rollback_test: ok");
	return fails != 0;
}
