// SPDX-License-Identifier: GPL-3.0-or-later
#include "settings.h"
#include "flash.h"
#include "mini.h"

#define MAGIC 0x57580335u	// "WX" layout 5
#define MAGIC4 0x57580334u	// layout 4 (0.6.x): carried over
saved_t saved;
int settings_pc_session;		// a PC settings session is open: settings_flush holds
int settings_pc_write;		// the session is writing the live block: no key-up
static int dirty;
static uint32_t wait_ms;

static uint32_t sum(const saved_t *s)
{
	const uint8_t *p = (const uint8_t *)s;
	uint32_t h = 2166136261u;
	for (uint32_t i = 0; i < sizeof *s - 4; i++) h = (h ^ p[i]) * 16777619u;
	return h;
}

#ifdef WASM
// The same magic and check settings_load accepts, for a block a caller holds: the web emulator stages a
// settings image and must not copy a corrupted block over the live one.
int settings_block_ok(const saved_t *s) { return s->magic == MAGIC && s->check == sum(s); }
#endif

// (Re)write the check over the live block, so an image saved now carries the same seal settings_load accepts.
void settings_seal(void) { saved.check = sum(&saved); }

// Two 4 KB sectors used in turn (flash.h FLASH_SETTINGS, FLASH_SETTINGS2), each holding the block and a save count;
// the newer good one wins at power-on, so a save cut short by the power can't lose everything. Every save is read back.
// Before 0.6.5 the block lived at 0xFFF000 (FLASH_SETTINGS_OLD): read once if neither new sector has one.
typedef struct { saved_t s; uint32_t seq, seq_check; } rec_t;
static rec_t rec, back;			// a save and its read-back; 1.5: also the two sectors read at power-on (4 KB of RAM)
static uint32_t seq, next_addr;
static int8_t last_ok = -1;		// -1 no save yet, 1 saved and read back, 0 the write didn't stick
static uint32_t saves;

// Layout 4 ended after last_lat / last_lon with its check word; its record's save count followed
#define OLD4 ((uint32_t)((const uint8_t *)&((saved_t *)0)->nxdn_id - (const uint8_t *)0))
static uint32_t sum_n(const uint8_t *p, uint32_t n)
{
	uint32_t h = 2166136261u;
	for (uint32_t i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u;
	return h;
}
static int load_from(uint32_t addr, rec_t *r, int with_seq)
{
	if (!flash_read(addr, r, sizeof *r)) return 0;
	if (r->s.magic == MAGIC4) {			// a layout 4 block: the new fields start out zero (defaults)
		const uint8_t *p = (const uint8_t *)&r->s;
		uint32_t chk, sq, sqc;
		memcpy(&chk, p + OLD4, 4); memcpy(&sq, p + OLD4 + 4, 4); memcpy(&sqc, p + OLD4 + 8, 4);
		if (chk != sum_n(p, OLD4)) return 0;
		if (with_seq && sqc != ~sq) return 0;
		memset((uint8_t *)&r->s + OLD4, 0, sizeof r->s - OLD4);
		r->s.magic = MAGIC; r->s.check = sum(&r->s);
		r->seq = sq; r->seq_check = ~sq;
		return 1;
	}
	if (r->s.magic != MAGIC || r->s.check != sum(&r->s)) return 0;
	if (with_seq && r->seq_check != ~r->seq) return 0;
	return 1;
}
void settings_load(void)
{
	rec_t *a = &rec, *b = &back;		// (no save runs meanwhile: settings_flush fills both again)
	int ga = load_from(FLASH_SETTINGS, a, 1), gb = load_from(FLASH_SETTINGS2, b, 1);
	if (ga && (!gb || (int32_t)(a->seq - b->seq) > 0)) { saved = a->s; seq = a->seq; next_addr = FLASH_SETTINGS2; return; }
	if (gb) { saved = b->s; seq = b->seq; next_addr = FLASH_SETTINGS; return; }
	next_addr = FLASH_SETTINGS; seq = 0;
	if (load_from(FLASH_SETTINGS_OLD, a, 0)) { saved = a->s; return; }	// an earlier WaveX's settings
	memset(&saved, 0, sizeof saved);
	saved.magic = MAGIC;
	saved.v[0] = 0xFF;		// "no values yet": ui.c keeps its defaults
	saved.vfo_hz = 146520000;
	saved.fm_khz = 100000;
	saved.b_idx = 1;
	saved.ssid = 7;			// 7: a handheld
	saved.last_lat = saved.last_lon = 0x7FFFFFFF;
}
void settings_dirty(void) { dirty = 1; wait_ms = 0; }
void settings_flush(void)
{
	if (settings_pc_session) return;	// the session's commit or undo flushes
	if (!dirty) return;
	settings_seal();
	rec.s = saved; rec.seq = seq + 1; rec.seq_check = ~rec.seq;
	int ok = 0;
	for (int tries = 0; tries < 2 && !ok; tries++) {
		ok = flash_save(next_addr, &rec, sizeof rec) && flash_read(next_addr, &back, sizeof back)
			&& !memcmp(&back, &rec, sizeof rec);
	}
	last_ok = (int8_t)ok;
	if (ok) { seq = rec.seq; saves++; next_addr = next_addr == FLASH_SETTINGS ? FLASH_SETTINGS2 : FLASH_SETTINGS; }
	dirty = 0;
}
void settings_tick(uint32_t ms)
{
	if (!dirty) return;
	wait_ms += ms;
	if (wait_ms >= 2000) settings_flush();	// 2 s after the last change: one write for a run of changes
}
int settings_state(uint32_t *count) { *count = saves; return last_ok; }
