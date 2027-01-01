// host test: chans.c editing (insert/remove/move across the two member sectors), against a model
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../src/chans.h"
#include "../src/flash.h"
static unsigned char fl[0x30000];
static unsigned record_reads;
uint8_t port_sect[4096];
int flash_read(uint32_t a, void *b, uint32_t n) { if (a < FLASH_CH || n > FLASH_CH_END - a) { memset(b, 0xFF, n); return 1; } if (n == CH_REC) record_reads++; memcpy(b, fl + a - FLASH_CH, n); return 1; }
static int cut_save = -1, save_calls;					// a write cut off after the erase (a power cut)
int flash_save(uint32_t a, const void *b, uint32_t n) { if (a < FLASH_CH || n > FLASH_CH_END - a || (a & 4095)) { printf("bad save %x\n", a); exit(1); }
	if (cut_save == ++save_calls) { memset(fl + a - FLASH_CH, 0xFF, n); return 0; }
	memcpy(fl + a - FLASH_CH, b, n); return 1; }
#define MZ 6
static int model[MZ][3000], mn[MZ], nwhere; static unsigned id;
unsigned drop_k, drop_m = 1;
int drop_rule(const chan_t *c) { return c->rx % drop_m == drop_k; }
static void check(const char *what) {
	for (int z = 0; z < MZ; z++) {
		if (chans_zone_len(z) != mn[z]) { printf("%s: zone %d len %d want %d\n", what, z, chans_zone_len(z), mn[z]); exit(1); }
		for (int i = 0; i < mn[z]; i++) { const chan_t *c = chans_get(z, i); if (c->rx != (uint32_t)model[z][i]) { printf("%s: zone %d ch %d rx %u want %d\n", what, z, i, c->rx, model[z][i]); exit(1); } }
	}
}
static int ops(int from, int to)		// random adds (most), removals and moves; 0 when one failed
{
	for (int step = from; step < to; step++) {
		int z = rand() % MZ, op = rand() % 10;
		if (op < 6 || mn[z] == 0) {
			int at = mn[z] ? rand() % (mn[z] + 1) : 0;
			chan_t c; memset(&c, 0, sizeof c); strcpy(c.name, "x"); c.rx = 100000000 + ++id; c.tx = c.rx; c.cc = 1; c.ts = 1;
			if (!chans_add(z, at, &c)) { int tot = 0; for (int k = 0; k < MZ; k++) tot += mn[k]; if (tot >= CH_RECS || tot >= CH_MEMBERS) continue; printf("add failed at %d (tot %d)\n", step, tot); return 0; }
			memmove(&model[z][at + 1], &model[z][at], sizeof(int) * (mn[z] - at)); model[z][at] = (int)c.rx; mn[z]++;
		} else if (op < 8) {
			int i = rand() % mn[z]; if (!chans_remove(z, i)) { printf("rm fail\n"); return 0; }
			memmove(&model[z][i], &model[z][i + 1], sizeof(int) * (mn[z] - i - 1)); mn[z]--;
		} else {
			int i = rand() % mn[z], to = rand() % mn[z]; if (!chans_move(z, i, to)) { printf("mv fail\n"); return 0; }
			int v = model[z][i]; memmove(&model[z][i], &model[z][i + 1], sizeof(int) * (mn[z] - i - 1)); memmove(&model[z][to + 1], &model[z][to], sizeof(int) * (mn[z] - 1 - to)); model[z][to] = v;
		}
		if (step % 97 == 0) { check("live"); chans_load(); check("reload"); }
	}
	return 1;
}
int main(void) {
	memset(fl, 0x5A, sizeof fl);			// old ID-database bytes in the area
	chans_load(); if (chans_zones()) return 1;
	char nm[8]; for (int z = 0; z < MZ; z++) { sprintf(nm, "Z%d", z); if (chans_new_zone(nm) != z) { printf("zone\n"); return 1; } }
	srand(7);
	if (!ops(0, 6000)) return 1;
	// the channel in use stays decoded while others come and go, also when the 16-bit use stamp wraps
	for (int z = 0; z < MZ; z++) if (mn[z] > 40) {
		const chan_t *held = chans_get(z, 0);
		for (int n = 0; n < 140000; n++) {
			chans_get(z, 1 + n % 40); chans_get(z, 1 + (n + 20) % 40);	// three looks a round: the wrap lands on each in turn
			if (held->rx != (uint32_t)model[z][0] || chans_get(z, 0) != held) { printf("the channel in use left the cache after %d\n", n); return 1; }
		}
		break;
	}
	check("end"); int tot = 0; for (int k = 0; k < MZ; k++) tot += mn[k];
	// 1.3: every channel of a zone that a rule names, out in one go (chans_remove_where): 150 rounds on the long list
	// (it lies across both member sectors), a few channels to a whole zone each time, with more random editing between
	{
		int most = tot, least = tot, whole = 0;
		for (int round = 0; round < 150; round++) {
			int zz = rand() % MZ, want = 0, k = 0;
			drop_m = 8 + (unsigned)(rand() % 24); drop_k = (unsigned)rand() % drop_m;
			if (round % 25 == 12) { drop_m = 1; drop_k = 0; whole++; }	// (now and then: the whole zone)
			for (int i = 0; i < mn[zz]; i++) { if ((unsigned)model[zz][i] % drop_m == drop_k) want++; else model[zz][k++] = model[zz][i]; }
			int got = chans_remove_where(zz, drop_rule);
			if (got != want) { printf("remove where: %d went, want %d (round %d)\n", got, want, round); return 1; }
			mn[zz] = k; nwhere += got;
			check("remove where");
			tot = 0; for (int q = 0; q < MZ; q++) tot += mn[q];
			if (chans_total() != tot) { printf("remove where: %d records in use, %d channels (round %d)\n", chans_total(), tot, round); return 1; }
			if (round % 10 == 3) { chans_load(); check("remove where, read again"); }
			if (!ops(6000 + round * 100, 6100 + round * 100)) return 1;
			tot = 0; for (int q = 0; q < MZ; q++) tot += mn[q];
			if (tot > most) most = tot;
			if (tot < least) least = tot;
		}
		check("after the rule removals");
		if (most < 2100 || nwhere < 1000 || whole < 5) { printf("remove where: the list was not long enough (%d at most, %d out)\n", most, nwhere); return 1; }
		printf("ok: %d channels taken out by a rule in 150 rounds (%d whole zones), the list between %d and %d long\n", nwhere, whole, least, most);
	}
	tot = 0; for (int k = 0; k < MZ; k++) tot += mn[k];
	printf("ok: %d channels in %d zones, records in use %d\n", tot, MZ, chans_total());
	if (chans_total() != tot) return 1;
	// 1.3: a record two zones hold stays when one of them drops it (the PC tools may share records); nothing goes when
	// the rule names nothing
	if (mn[0] && mn[1]) {
		int shared = model[1][0], p0 = -1, rec1 = chans_rec_of(1, 0);
		for (int z = 0; z < 1; z++) { unsigned char e[24]; flash_read(FLASH_CH + 16, e, 24); p0 = e[16] | e[17] << 8; }
		int old = fl[4096 + 2 * p0] | fl[4096 + 2 * p0 + 1] << 8;		// zone 0's first place now points at zone 1's first record
		fl[4096 + 2 * p0] = (unsigned char)rec1; fl[4096 + 2 * p0 + 1] = (unsigned char)(rec1 >> 8);
		int keep0 = model[0][0]; model[0][0] = shared; chans_load();
		drop_m = 1000000000u; drop_k = (unsigned)shared % drop_m;	// only that one
		if (chans_remove_where(1, drop_rule) != 1) { printf("shared: not dropped from zone 1\n"); return 1; }
		memmove(&model[1][0], &model[1][1], sizeof(int) * (mn[1] - 1)); mn[1]--;
		check("shared record kept for the zone that still holds it");
		drop_k = 77u; drop_m = 0xFFFFFFFFu;			// names nothing
		if (chans_remove_where(0, drop_rule) != 0) { printf("a rule that names nothing took something\n"); return 1; }
		// (put zone 0's first place back: its own record was left without a member, so it is free now: a fresh one)
		(void)old; (void)keep0;
		if (chans_remove_where(0, drop_rule) != 0) return 1;
		drop_m = 1000000000u; drop_k = (unsigned)shared % drop_m;
		if (chans_remove_where(0, drop_rule) != 1) { printf("shared: not dropped from zone 0\n"); return 1; }
		memmove(&model[0][0], &model[0][1], sizeof(int) * (mn[0] - 1)); mn[0]--;
		check("shared record gone from both");
		tot = 0; for (int k = 0; k < MZ; k++) tot += mn[k];
		if (chans_total() != tot) { printf("shared: %d records in use, %d channels\n", chans_total(), tot); return 1; }
	}
	// a zone deleted: the others as they were, its records free again (blanked a sector at a time)
	{
		int zd = 2, gone = mn[zd];
		if (!chans_delete_zone(zd)) { printf("delete zone\n"); return 1; }
		for (int z = zd; z < MZ - 1; z++) { memcpy(model[z], model[z + 1], sizeof model[z]); mn[z] = mn[z + 1]; }
		mn[MZ - 1] = 0;
		if (chans_zones() != MZ - 1) { printf("delete zone: %d zones\n", chans_zones()); return 1; }
		for (int z = 0; z < MZ - 1; z++) {
			if (chans_zone_len(z) != mn[z]) { printf("delete zone: zone %d len\n", z); return 1; }
			for (int i = 0; i < mn[z]; i++) if (chans_get(z, i)->rx != (uint32_t)model[z][i]) { printf("delete zone: zone %d ch %d\n", z, i); return 1; }
		}
		tot -= gone;
		if (chans_total() != tot) { printf("delete zone: %d records in use, %d channels\n", chans_total(), tot); return 1; }
		if (chans_new_zone("Z5") != MZ - 1) { printf("delete zone: a new one after\n"); return 1; }	// (six zones again, for the checks below)
		chans_load(); check("delete zone, read again");
		printf("ok: shared records, a rule that names nothing, a zone deleted (%d channels)\n", gone);
	}
	// 1.3: talk group names, in sectors 46-47. The old bytes there are no table; then a full one (511), every key found,
	// keys between and outside not found, and the list read again after a reload
	if (chans_tg_names() || chans_tg_name(TGN_DMR, 91)) { printf("names where there is no table\n"); return 1; }
	unsigned char *t = fl + CH_TGN_AT; int nn = 0;
	memset(t, 0xFF, 8192); memcpy(t, "WXTN", 4); memset(t + 8, 0, 8);
	for (int kind = 1; kind <= 3; kind++) for (int k = 0; k < (kind == 1 ? 171 : 170); k++) {
		uint32_t num = kind == 1 ? 91u + 97u * (uint32_t)k * (uint32_t)k : 100u + 3u * (uint32_t)k, key = (uint32_t)kind << 24 | num;
		unsigned char *r = t + 16 + 16 * nn++;
		r[0] = (unsigned char)key; r[1] = (unsigned char)(key >> 8); r[2] = (unsigned char)(key >> 16); r[3] = (unsigned char)(key >> 24);
		memset(r + 4, 0, 12); sprintf((char *)r + 4, "%c%u", "?DPN"[kind], (unsigned)num % 100000u);
	}
	t[4] = (unsigned char)nn; t[5] = (unsigned char)(nn >> 8); t[6] = 16; t[7] = 0;
	chans_load();
	if (chans_tg_names() != 511 || nn != 511) { printf("names: %d of %d\n", chans_tg_names(), nn); return 1; }
	int found = 0, wrong = 0;
	for (int kind = 1; kind <= 3; kind++) for (int k = 0; k < (kind == 1 ? 171 : 170); k++) {
		uint32_t num = kind == 1 ? 91u + 97u * (uint32_t)k * (uint32_t)k : 100u + 3u * (uint32_t)k; char want[16];
		sprintf(want, "%c%u", "?DPN"[kind], (unsigned)num % 100000u);
		const char *g = chans_tg_name(kind, num);
		if (g && !strcmp(g, want)) found++; else wrong++;
		if (chans_tg_name(kind, num + 1)) wrong++;		// the numbers between have none
	}
	if (chans_tg_name(TGN_P25, 91) || chans_tg_name(TGN_DMR, 100) || chans_tg_name(4, 100) || chans_tg_name(TGN_DMR, 0) || chans_tg_name(TGN_NXDN, 0x1000000)) wrong++;
	if (found != 511 || wrong) { printf("names: %d found, %d wrong\n", found, wrong); return 1; }
	if (strcmp(chans_tg_name(TGN_DMR, 91), "D91") || strcmp(chans_tg_name(TGN_DMR, 91), "D91")) { printf("names: the kept answer\n"); return 1; }
	t[0] = 'X'; chans_load();
	if (chans_tg_names() || chans_tg_name(TGN_DMR, 91)) { printf("names after the table went\n"); return 1; }
	check("names left the channels alone");
	printf("ok: 511 talk group names found, none where there is none\n");
	// 1.7: the names table has two copies with a sequence and a check; a write cut at either step leaves the old list
	{
		unsigned char *t = fl + CH_TGN_AT;
		memset(t, 0xFF, 8192); memcpy(t, "WXTN", 4); memset(t + 8, 0, 8);
		unsigned char *r = t + 16;
		uint32_t key = (uint32_t)TGN_DMR << 24 | 91;
		r[0] = (unsigned char)key; r[1] = (unsigned char)(key >> 8); r[2] = (unsigned char)(key >> 16); r[3] = (unsigned char)(key >> 24);
		memset(r + 4, 0, 12); sprintf((char *)r + 4, "D91");
		t[4] = 1; t[5] = 0; t[6] = 16; t[7] = 0;
		chans_load();
		if (chans_tg_names() != 1 || !chans_tg_name(TGN_DMR, 91)) { printf("names cut: the old table\n"); return 1; }
		for (int cut = 1; cut <= 2; cut++) {
			save_calls = 0; cut_save = cut;
			if (chans_tg_set(TGN_DMR, 999, "NEW")) { printf("names cut %d: the write went\n", cut); return 1; }
			cut_save = -1; chans_load();
			if (chans_tg_names() != 1 || !chans_tg_name(TGN_DMR, 91) || chans_tg_name(TGN_DMR, 999)) {
				printf("names cut %d: the old list is gone\n", cut); return 1;
			}
		}
		if (!chans_tg_set(TGN_DMR, 999, "NEW")) { printf("names cut: the good write failed\n"); return 1; }
		chans_load();
		if (chans_tg_names() != 2 || !chans_tg_name(TGN_DMR, 91) || strcmp(chans_tg_name(TGN_DMR, 999), "NEW")) {
			printf("names cut: the new list\n"); return 1;
		}
		printf("ok: a names write cut at either step keeps the old list, a whole write the new one\n");
	}
	// M1: the sequence bytes are under the FNV check; a copy with a corrupted seq is refused
	{
		memset(fl + CH_TGN_AT2, 0xFF, 16384);	// both copies (44..47 sectors)
		unsigned char *t = fl + CH_TGN_AT;
		memcpy(t, "WXTN", 4); memset(t + 8, 0, 8);
		unsigned char *r = t + 16;
		uint32_t key = (uint32_t)TGN_DMR << 24 | 91;
		r[0] = (unsigned char)key; r[1] = (unsigned char)(key >> 8); r[2] = (unsigned char)(key >> 16); r[3] = (unsigned char)(key >> 24);
		memset(r + 4, 0, 12); sprintf((char *)r + 4, "D91");
		t[4] = 1; t[5] = 0; t[6] = 16; t[7] = 0;
		chans_load();
		if (!chans_tg_set(TGN_DMR, 999, "NEW")) { printf("names seq: the first write failed\n"); return 1; }
		if (!chans_tg_set(TGN_DMR, 999, "NEW2")) { printf("names seq: the second write failed\n"); return 1; }
		chans_load();
		if (chans_tg_names() != 2 || !chans_tg_name(TGN_DMR, 999) || strcmp(chans_tg_name(TGN_DMR, 999), "NEW2")) {
			printf("names seq: the two-write list\n"); return 1;
		}
		unsigned char *a = fl + CH_TGN_AT2;	// the inactive copy (seq 1)
		a[8] = a[9] = a[10] = a[11] = 0xFF;
		chans_load();
		if (chans_tg_names() != 2 || !chans_tg_name(TGN_DMR, 999) || strcmp(chans_tg_name(TGN_DMR, 999), "NEW2")) {
			printf("names seq: a corrupted sequence copy was taken\n"); return 1;
		}
		printf("ok: a names copy with a corrupted sequence is refused\n");
	}
	// 1.7: a kind at the top of the range counts (no next kind to mark the end)
	if (!chans_tg_set(255, 7, "K255")) { printf("names: a kind-255 name\n"); return 1; }
	chans_load();
	if (chans_tg_count(255) != 1 || !chans_tg_name(255, 7)) { printf("names: the kind-255 count\n"); return 1; }
	printf("ok: a kind-255 name counts\n");
	// 1.3: chans_append: many channels onto the end of a new zone in one go, into the free records left between the
	// others (some lie across two sectors), some left out by the caller; then more than fits
	{
		extern int app_n; extern const chan_t *app_get(int i);
		int z = chans_new_zone("Appended"), before = chans_total();
		if (z != MZ) { printf("append: zone %d\n", z); return 1; }
		if (chans_append(0, app_get, 5)) { printf("append: took a zone that is not the last\n"); return 1; }
		app_n = 900;
		int want = 0; for (int i = 0; i < app_n; i++) if (i % 7 != 3) want++;
		int got = chans_append(z, app_get, app_n);
		if (got != want || chans_zone_len(z) != want || chans_total() != before + want) { printf("append: %d of %d, zone %d, total %d\n", got, want, chans_zone_len(z), chans_total()); return 1; }
		for (int pass = 0; pass < 2; pass++) {
			for (int i = 0, k = 0; i < app_n; i++) { if (i % 7 == 3) continue; const chan_t *c = chans_get(z, k++);
				if (c->rx != 400000000u + (uint32_t)i || c->tx != c->rx + 5000000u || c->rx_tone != 1000 + i % 50 || strncmp(c->name, "APP", 3) || c->skip != (i & 1)) { printf("append: channel %d wrong (pass %d)\n", i, pass); return 1; } }
			check(pass ? "append, read again" : "append left the others alone");
			chans_load();
		}
		int z2 = chans_new_zone("Full"); app_n = 5000;
		int got2 = chans_append(z2, app_get, app_n), room_r = CH_RECS - (before + want), room_m = CH_MEMBERS - (tot + want);
		int most = room_r < room_m ? room_r : room_m, want2 = 0, seen = 0;
		for (int i = 0; i < app_n && want2 < most; i++) if (i % 7 != 3) want2++;
		if (got2 != want2 || chans_zone_len(z2) != want2) { printf("append to the brim: %d, want %d (room %d)\n", got2, want2, most); return 1; }
		for (int i = 0; i < app_n && seen < got2; i++) { if (i % 7 == 3) continue; if (chans_get(z2, seen++)->rx != 400000000u + (uint32_t)i) { printf("append to the brim: channel %d\n", i); return 1; } }
		chans_load(); check("append to the brim left the others alone");
		if (chans_zone_len(z) != want || chans_zone_len(z2) != want2) { printf("append: lengths after a reload\n"); return 1; }
		printf("ok: %d and %d channels appended in bulk, the rest untouched\n", want, want2);
	}
	// 1.3: a zone's flags (channel mode): kept through a reload, a rename, channels going in and out, and the
	// deletion of a zone before it; a new zone starts with none; an entry with FF there (erased) reads as none
	{
		int nzs = chans_zones(), a = nzs - 2, b = nzs - 1;
		if (nzs < 3 || chans_zone_flags(a) || chans_zone_flags(b)) { printf("flags: not clear to start with\n"); return 1; }
		if (!chans_zone_set_flags(b, 1) || chans_zone_flags(b) != 1) { printf("flags: set\n"); return 1; }
		chans_load(); if (chans_zone_flags(b) != 1 || chans_zone_flags(a) != 0) { printf("flags: lost by a reload\n"); return 1; }
		char keep[17]; strcpy(keep, chans_zone_name(b));
		if (!chans_rename_zone(b, "Renamed") || chans_zone_flags(b) != 1) { printf("flags: lost by a rename\n"); return 1; }
		chan_t c; memset(&c, 0, sizeof c); strcpy(c.name, "FLG"); c.rx = c.tx = 146520000;
		int len = chans_zone_len(b);
		if (len) { if (!chans_remove(b, 0) || chans_zone_flags(b) != 1) { printf("flags: lost when a channel went out\n"); return 1; } }
		int z3 = chans_new_zone("Third");
		if (z3 < 0 || chans_zone_flags(z3) != 0) { printf("flags: a new zone has some\n"); return 1; }
		if (!chans_add(z3, 0, &c) || chans_zone_flags(b) != 1 || chans_zone_flags(z3) != 0) { printf("flags: moved by a channel going in\n"); return 1; }
		if (!chans_zone_set_flags(z3, 1)) { printf("flags: set on the new zone\n"); return 1; }
		if (!chans_delete_zone(a)) { printf("flags: delete the zone before\n"); return 1; }	// b is now a, z3 one lower
		chans_load();
		if (strcmp(chans_zone_name(a), "Renamed") || chans_zone_flags(a) != 1 || chans_zone_flags(z3 - 1) != 1) { printf("flags: did not stay with their zones through a deletion\n"); return 1; }
		if (!chans_zone_set_flags(a, 0)) { printf("flags: clear\n"); return 1; }
		chans_load(); if (chans_zone_flags(a) != 0 || chans_zone_flags(z3 - 1) != 1) { printf("flags: clear, read again\n"); return 1; }
		fl[16 + 24 * (z3 - 1) + 20] = 0xFF; chans_load();
		if (chans_zone_flags(z3 - 1) != 0) { printf("flags: FF read as set\n"); return 1; }
		printf("ok: zone flags stay with their zones (reload, rename, channels in and out, a zone deleted before them)\n");
	}
	// 1.7: a marked digital channel's settings survive the decode cache, an eviction and a reload, and a
	// rename. The cache holds only decoded channels, so what is tested here is that decode() and encode()
	// agree on xt/xb/x28 in both directions, including when the entry has been evicted and read again.
	{
		memset(fl, 0xFF, sizeof fl); chans_load();
		int z = chans_new_zone("Marked");
		if (z < 0) { printf("settings: new zone\n"); return 1; }
		chan_t c; memset(&c, 0, sizeof c);
		strcpy(c.name, "M17"); c.rx = c.tx = 439000000u; c.digital = 7;	// M17: a mode with its own settings
		c.settings_mode = 7; c.x28 = 5;				// bit 2 set: the record is marked
		memcpy(c.xt, (uint8_t[]) { 1, 2, 3, 4 }, 4); memcpy(c.xb, (uint8_t[]) { 5, 6, 7, 8, 9 }, 5);
		if (!chans_add(z, 0, &c)) { printf("settings: add\n"); return 1; }
		for (int k = 1; k <= 16; k++) {
			chan_t other = c;
			other.rx += 12500u * k;
			if (!chans_add(z, k, &other)) return 1;
		}
		const chan_t *g = chans_get(z, 0);
		if (!(g->x28 & 4) || g->settings_mode != 7 || memcmp(g->xt, c.xt, 4) || memcmp(g->xb, c.xb, 5))
			{ printf("settings: not decoded as marked (x28 %u)\n", g->x28); return 1; }
		if (g->rx_tone || g->tx_tone) { printf("settings: a marked record reads tones\n"); return 1; }	// 22-25 are xt
		// Confirm a cache hit, then fill all 16 slots with other records.
		unsigned before = record_reads;
		(void)chans_get(z, 0);
		if (record_reads != before) return 1;
		for (int k = 1; k <= 16; k++) (void)chans_get(z, k);
		before = record_reads;
		g = chans_get(z, 0);
		if (record_reads != before + 1) { printf("settings: expected a flash read after eviction\n"); return 1; }
		if (memcmp(g->xt, c.xt, 4) || memcmp(g->xb, c.xb, 5) || !(g->x28 & 4))
			{ printf("settings: lost across a cache eviction\n"); return 1; }
		// Rename the channel itself so the record goes through the encoder.
		chan_t renamed = *g;
		strcpy(renamed.name, "Saved");
		if (!chans_set(z, 0, &renamed)) return 1;
		if (!chans_rename_zone(z, "Marked2")) { printf("settings: rename\n"); return 1; }
		chans_load();
		if (strcmp(chans_zone_name(z), "Marked2")) { printf("settings: name after a reload\n"); return 1; }
		g = chans_get(z, 0);
		if (strcmp(g->name, "Saved") || memcmp(g->xt, c.xt, 4) || memcmp(g->xb, c.xb, 5) || g->x28 != c.x28)
			{ printf("settings: lost by a rename or a reload\n"); return 1; }
		// and the record on the flash still carries them, byte for byte
		unsigned char r[CH_REC]; int rec = chans_rec_of(z, 0);
		if (!flash_read((FLASH_CH + 3u * 4096u + CH_REC * (uint32_t)rec), r, CH_REC)) { printf("settings: read back\n"); return 1; }
		if (!(r[28] & 0x80) || memcmp(r + 22, c.xt, 4) || memcmp(r + 35, c.xb, 5))
			{ printf("settings: not written to the record\n"); return 1; }
		// an unmarked digital record keeps bytes 22-25 as tones: same mode, marker clear, real CTCSS
		chan_t t; memset(&t, 0, sizeof t); strcpy(t.name, "TONES"); t.rx = t.tx = 439500000u;
		t.digital = 7; t.rx_tone = 885; t.tx_tone = 0; t.settings_mode = 0;
		if (!chans_add(z, 1, &t)) { printf("settings: add the tone record\n"); return 1; }
		g = chans_get(z, 1);
		if (g->rx_tone != 885 || g->tx_tone || g->x28 || g->settings_mode)
			{ printf("settings: an unmarked record was read as settings\n"); return 1; }
		chans_load(); g = chans_get(z, 1);
		if (g->rx_tone != 885 || g->x28) { printf("settings: the tone record changed on a reload\n"); return 1; }
		printf("ok: marked settings survive add, eviction, rename and reload; an unmarked record keeps its tones\n");
	}
	return 0;
}
int app_n;
const chan_t *app_get(int i)
{
	static chan_t c;
	if (i < 0 || i >= app_n || i % 7 == 3) return 0;
	memset(&c, 0, sizeof c); sprintf(c.name, "APP%d", i); c.rx = 400000000u + (uint32_t)i; c.tx = c.rx + 5000000u; c.rx_tone = (uint16_t)(1000 + i % 50); c.cc = 1; c.ts = 1; c.wide = 1; c.skip = (uint8_t)(i & 1);
	return &c;
}
