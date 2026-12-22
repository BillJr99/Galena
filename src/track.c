// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the GPS track logger (1.1). Points (latitude, longitude in 1e-5 degrees, seconds since 2000 UTC; 12
// bytes) go into a ring over the 8 sectors at FLASH_TRACK, 341 to a sector. Gathered in memory and written 16 at a
// time into erased flash (no erase per point); the sector ahead is erased when the ring reaches it, dropping the
// oldest points. A point with latitude 0x7FFFFFFF starts a new segment (logging switched on, or the radio started).
// The website reads the sectors back ('Z') and makes a GPX file.
#include <string.h>
#include "track.h"
#include "flash.h"
#include "gps.h"

#define PER 341
#define NSEC ((FLASH_TRACK_END - FLASH_TRACK) / 4096u)
#define NPT (PER * NSEC)
static int wr = -1;			// the next free point slot, -1 not found yet
static uint8_t buf[16][12]; static int nbuf, seg_due = 1;
static uint32_t every_s, since_ms, total;

static uint32_t slot_addr(int i) { return FLASH_TRACK + 4096u * (uint32_t)(i / PER) + 12u * (uint32_t)(i % PER); }
static int bad;
static int slot_free(int i)
{
	uint8_t b[12]; if (!flash_read(slot_addr(i), b, 12)) return 0;
	int ff = 1; for (int k = 0; k < 12; k++) if (b[k] != 0xFF) ff = 0;
	if (ff) return 1;
	int32_t la, lo; memcpy(&la, b, 4); memcpy(&lo, b + 4, 4);
	if (!((la == 0x7FFFFFFF && lo == 0x7FFFFFFF) || (la >= -9000000 && la <= 9000000 && lo >= -18000000 && lo <= 18000000))) bad = 1;
	return 0;
}
static void find(void)			// the first free slot after a used one (or 0 on an empty ring)
{
	bad = 0;
	for (int i = 0; i < (int)NPT && !bad; i++) slot_free(i);	// left-over bytes (an older ID database was here): wipe the area
	if (bad) { for (uint32_t a = FLASH_TRACK; a < FLASH_TRACK_END; a += 4096u) flash_erase(a); wr = 0; total = 0; return; }
	wr = 0; total = 0;
	int prev = slot_free(NPT - 1);
	for (int i = 0; i < (int)NPT; i++) {
		int f = slot_free(i);
		if (!f) total++;
		if (f && !prev) wr = i;
		prev = f;
	}
}
static void flush(void)
{
	if (!nbuf) return;
	if (wr < 0) find();
	for (int k = 0; k < nbuf; k++) {
		if (wr % PER == 0) flash_erase(FLASH_TRACK + 4096u * (uint32_t)(wr / PER));	// a fresh sector (the oldest points go)
		flash_program(slot_addr(wr), buf[k], 12);
		wr = (wr + 1) % NPT;
		if (total < NPT) total++;
	}
	nbuf = 0;
	// the sector after the write position is erased ahead of time, so the ring always has a clear end
	if (wr % PER) { int next = (wr / PER + 1) % NSEC; uint8_t b[12]; if (flash_read(FLASH_TRACK + 4096u * (uint32_t)next, b, 12) && b[0] != 0xFF) { flash_erase(FLASH_TRACK + 4096u * (uint32_t)next); total = total > PER ? total - PER : 0; } }
}
static uint32_t secs_2000(void)
{
	static const uint16_t cum[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
	uint32_t y = gps.year, m = gps.month ? gps.month - 1 : 0, d = gps.day ? gps.day - 1 : 0;
	uint32_t days = y * 365 + (y + 3) / 4 + cum[m % 12] + d + (m >= 2 && y % 4 == 0 ? 1 : 0);
	return ((days * 24 + gps.hour) * 60 + gps.minute) * 60 + gps.second;
}
static void add(int32_t lat, int32_t lon, uint32_t t)
{
	uint8_t *p = buf[nbuf++];
	memcpy(p, &lat, 4); memcpy(p + 4, &lon, 4); memcpy(p + 8, &t, 4);
	if (nbuf == 16) flush();
}
void track_set(uint32_t s) { if (s && !every_s) seg_due = 1; if (!s) flush(); every_s = s; since_ms = 0; }
uint32_t track_every(void) { return every_s; }
void track_tick(uint32_t ms)
{
	if (!every_s) return;
	since_ms += ms;
	if (since_ms < every_s * 1000u || !gps.fix || !gps.have_time) return;
	since_ms = 0;
	if (seg_due) { add(0x7FFFFFFF, 0x7FFFFFFF, secs_2000()); seg_due = 0; }
	add(gps.lat_e5, gps.lon_e5, secs_2000());
}
void track_flush(void) { flush(); }
uint32_t track_points(void) { if (wr < 0) find(); return total + (uint32_t)nbuf; }
void track_clear(void) { for (uint32_t a = FLASH_TRACK; a < FLASH_TRACK_END; a += 4096u) flash_erase(a); wr = 0; total = 0; nbuf = 0; seg_due = 1; }
