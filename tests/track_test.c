// host test: track.c ring recovery (one corrupt slot must not wipe the whole track)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include "../src/track.h"
#include "../src/flash.h"
#include "../src/gps.h"

static unsigned char fl[FLASH_TRACK_END - FLASH_TRACK];
static int fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } else printf("ok   %s\n", m); } while (0)

gps_t gps;
int flash_read(uint32_t a, void *b, uint32_t n) { if (a < FLASH_TRACK || n > FLASH_TRACK_END - a) { memset(b, 0xFF, n); return 1; } memcpy(b, fl + a - FLASH_TRACK, n); return 1; }
int flash_erase(uint32_t a) { if (a < FLASH_TRACK || a + 4096u > FLASH_TRACK_END || (a & 4095)) { printf("bad erase %x\n", a); return 0; } memset(fl + a - FLASH_TRACK, 0xFF, 4096); return 1; }
int flash_program(uint32_t a, const void *b, uint32_t n) { if (a < FLASH_TRACK || n > FLASH_TRACK_END - a || (a & 4095) + n > 4096u) { printf("bad program %x\n", a); return 0; } memcpy(fl + a - FLASH_TRACK, b, n); return 1; }

#define PER 341
static uint32_t addr(int i) { return FLASH_TRACK + 4096u * (uint32_t)(i / PER) + 12u * (uint32_t)(i % PER); }
static void put(int i, int32_t la, int32_t lo, uint32_t t) { uint8_t b[12]; memcpy(b, &la, 4); memcpy(b + 4, &lo, 4); memcpy(b + 8, &t, 4); flash_program(addr(i), b, 12); }

static int scenario_one_bad(void)
{
	memset(fl, 0xFF, sizeof fl);
	for (int i = 0; i < 341; i++) put(i, 100000 + i, 200000, 1000 + i);
	for (int i = 341; i < 682; i++) put(i, 100000 + i, 200000, 1000 + i);
	put(400, 0x12345678, 0x12345678, 0);		// one slot outside every accepted encoding
	CHECK(track_points() == 341, "one corrupt slot clears only its sector, not the whole track");
	uint8_t b[12]; int32_t la, lo;
	flash_read(addr(0), b, 12); memcpy(&la, b, 4); memcpy(&lo, b + 4, 4);
	CHECK(la == 100000 && lo == 200000, "the points before the corrupt sector survive");
	flash_read(addr(341), b, 12);
	CHECK(b[0] == 0xFF, "the corrupt sector is cleared");
	return fails;
}

static int scenario_bad_at_sector_end(void)
{
	memset(fl, 0xFF, sizeof fl);
	for (int i = 0; i < 341; i++) put(i, 100000 + i, 200000, 1000 + i);
	for (int i = 341; i < 682; i++) put(i, 100000 + i, 200000, 1000 + i);
	put(340, 0x12345678, 0x12345678, 0);		// the last slot of sector 0, not a point
	CHECK(track_points() == 341, "a corrupt slot at a sector's end clears that sector");
	uint8_t b[12]; int32_t la, lo;
	flash_read(addr(0), b, 12);
	CHECK(b[0] == 0xFF, "the sector holding the corrupt slot is cleared");
	flash_read(addr(341), b, 12); memcpy(&la, b, 4); memcpy(&lo, b + 4, 4);
	CHECK(la == 100000 + 341 && lo == 200000, "the next sector's points survive");
	return fails;
}

static int scenario_all_bad(void)
{
	memset(fl, 0x5A, sizeof fl);			// left-over ID-database bytes
	CHECK(track_points() == 0, "an area of left-over bytes is still wiped");
	int ff = 1;
	for (uint32_t a = 0; a < sizeof fl; a += 4096) {
		uint8_t b[16]; flash_read(FLASH_TRACK + a, b, 16);
		for (int k = 0; k < 16; k++) if (b[k] != 0xFF) ff = 0;
	}
	CHECK(ff, "every sector of the left-over area is erased");
	return fails;
}

int main(void)
{
	int bad = 0; pid_t p;
	p = fork(); if (p == 0) exit(scenario_one_bad());
	int st; waitpid(p, &st, 0); bad += WEXITSTATUS(st);
	p = fork(); if (p == 0) exit(scenario_bad_at_sector_end());
	waitpid(p, &st, 0); bad += WEXITSTATUS(st);
	p = fork(); if (p == 0) exit(scenario_all_bad());
	waitpid(p, &st, 0); bad += WEXITSTATUS(st);
	printf(bad ? "%d FAILED\n" : "all passed\n", bad);
	return bad ? 1 : 0;
}
