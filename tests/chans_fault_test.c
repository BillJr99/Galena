// host test: a member-list read that fails is not "no entry" (chans.c member_get). A record another zone still
// holds must not be freed because one member place could not be read.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../src/chans.h"
#include "../src/flash.h"
static unsigned char fl[0x30000];
uint8_t port_sect[4096];
static uint32_t fail_a, fail_n;		// a read touching [fail_a, fail_a + fail_n) fails
static int touched;
int flash_read(uint32_t a, void *b, uint32_t n) {
	if (fail_n && n <= 2 && a < fail_a + fail_n && a + n > fail_a) { touched++; memset(b, 0xFF, n); return 0; }	// only the 2-byte member reads
	if (a < FLASH_CH || n > FLASH_CH_END - a) { memset(b, 0xFF, n); return 1; }
	memcpy(b, fl + a - FLASH_CH, n); return 1;
}
int flash_save(uint32_t a, const void *b, uint32_t n) { if (a < FLASH_CH || n > FLASH_CH_END - a || (a & 4095)) { printf("bad save %x\n", a); exit(1); } memcpy(fl + a - FLASH_CH, b, n); return 1; }
static int add(int z, uint32_t rx) { chan_t c; memset(&c, 0, sizeof c); strcpy(c.name, "F"); c.rx = rx; c.tx = rx; c.cc = 1; c.ts = 1; return chans_add(z, -1, &c); }
// zone B (0) and zone A (1) share one record: B's place is 0, A's place is 1 (A added first, so B's insert pushed A up)
static int setup(void)
{
	memset(fl, 0x5A, sizeof fl); fail_n = 0; touched = 0; chans_load();
	if (chans_zones()) return -1;
	if (chans_new_zone("B") != 0 || chans_new_zone("A") != 1) return -1;
	if (!add(1, 100000000)) return -1;		// zone A's place: 0
	if (!add(0, 100000000)) return -1;		// zone B's place: 0, zone A shifts to 1
	int rec = chans_rec_of(1, 0); if (rec < 0) return -1;		// zone A's record
	fl[4096 + 2 * 0] = (unsigned char)rec; fl[4096 + 2 * 0 + 1] = (unsigned char)(rec >> 8);		// zone B's place: the same record
	chans_load();
	return rec;
}
int main(void) {
	int rec = setup(); if (rec < 0) return 1;
	// 1. a member read fails while a record is taken out of the other zone: the record is still held, so it stays
	fail_a = FLASH_CH + 4096; fail_n = 2; touched = 0;		// member place 0 (zone B's place, the shared record)
	if (!chans_remove(1, 0)) { printf("remove: failed\n"); return 1; }	// zone A's place (member 1) goes
	if (chans_zone_len(1) != 0 || chans_zone_len(0) != 1) { printf("remove: lengths\n"); return 1; }
	if (!touched) { printf("remove: the failed place was never read\n"); return 1; }
	fail_n = 0;								// the fault was for the remove; read the place back
	if (chans_get(0, 0)->rx != 100000000u) { printf("remove: the record another zone holds was blanked\n"); return 1; }
	printf("ok: a failed member read did not free the record another zone holds\n");
	// 2. the same in free_unreferenced, when a zone goes
	rec = setup(); if (rec < 0) return 1;
	fail_a = FLASH_CH + 4096; fail_n = 2; touched = 0;		// member place 0 (zone B's place, the shared record)
	if (!chans_delete_zone(1)) { printf("delete zone: failed\n"); return 1; }	// zone A (member 1) goes; zone B stays at 0
	if (!touched) { printf("delete zone: the failed place was never read\n"); return 1; }
	fail_n = 0;								// the fault was for the delete; read the place back
	if (chans_zone_len(0) != 1 || chans_get(0, 0)->rx != 100000000u) { printf("delete zone: the shared record was blanked\n"); return 1; }
	printf("ok: a failed member read did not free the shared record of a deleted zone\n");
	return 0;
}
