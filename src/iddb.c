// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the DMR ID database in the data flash at FLASH_IDDB. Sector 0: "WXID", count (u32 LE), record size
// (24). From the next sector: records sorted by ID: ID (u24 LE), callsign (7, zero padded), name (14, zero padded).
// The PC page writes the records first and the header last, so a cut-short upload is never used. Looked up by a
// binary search (about 19 reads of 24 bytes); the last answer is kept.
#include <string.h>
#include "iddb.h"
#include "flash.h"
#define REC 24
static int known = -1; static uint32_t n, last_id;
// One-entry MDC name cache, hit or miss, so redraws do not re-read flash. iddb_reset clears it.
static uint16_t mdc_cached; static int mdc_hit; static char mdc_label[8];
uint32_t iddb_count(void)
{
	if (known < 0) {
		uint8_t h[12];
		known = 0; n = 0;
		if (flash_read(FLASH_IDDB, h, sizeof h) && !memcmp(h, "WXID", 4) && h[8] == REC) {
			n = (uint32_t)(h[4] | h[5] << 8 | h[6] << 16 | (uint32_t)h[7] << 24);
			if (n > (FLASH_IDDB_END - FLASH_IDDB - 4096u) / REC) n = (FLASH_IDDB_END - FLASH_IDDB - 4096u) / REC;	// a list written before 1.1 runs into the channel area: keep the part that fits (sorted, so still searchable)
			known = 1;
		}
	}
	return n;
}
void iddb_reset(void) { known = -1; last_id = 0; mdc_cached = 0; mdc_hit = 0; }
int iddb_find(uint32_t id, char call[8], char name[16])
{
	static int last_ok; static char lc[8], ln[16];
	if (id == last_id && id) { if (last_ok) { memcpy(call, lc, 8); memcpy(name, ln, 16); } return last_ok; }
	last_id = id; last_ok = 0;
	uint32_t lo = 0, hi = iddb_count();
	uint8_t r[REC];
	while (lo < hi) {
		uint32_t mid = (lo + hi) / 2;
		if (!flash_read(FLASH_IDDB + 4096u + mid * REC, r, REC)) return 0;
		uint32_t v = (uint32_t)(r[0] | r[1] << 8 | r[2] << 16);
		if (v == id) {
			memcpy(lc, r + 3, 7); lc[7] = 0;
			memcpy(ln, r + 10, 14); ln[14] = 0; ln[15] = 0;
			for (int i = 0; i < 7; i++) if (lc[i] && (lc[i] < 32 || lc[i] > 126)) lc[i] = '?';
			for (int i = 0; i < 14; i++) if (ln[i] && (ln[i] < 32 || ln[i] > 126)) ln[i] = '?';
			memcpy(call, lc, 8); memcpy(name, ln, 16);
			return last_ok = 1;
		}
		if (v < id) lo = mid + 1; else hi = mid;
	}
	return 0;
}

// Optional MDC1 table in the WXID header. Invalid tables fall back to the numeric unit.
int iddb_mdc_find(uint16_t unit, char label[8])
{
	uint8_t h[21 + 4 * 9];
	if (!unit || !flash_read(FLASH_IDDB, h, sizeof h) || memcmp(h, "WXID", 4) ||
	    h[8] != REC || memcmp(h + 16, "MDC1", 4) || !h[20] || h[20] > 4) return 0;

	const uint8_t *match = NULL;
	uint16_t previous = 0;
	for (unsigned i = 0; i < h[20]; i++) {
		const uint8_t *r = h + 21 + 9 * i;
		uint16_t id = r[0] | r[1] << 8;
		if (id <= previous) return 0;
		previous = id;
		int visible = 0, ended = 0;
		for (int j = 2; j < 9; j++) {
			if (!r[j]) ended = 1;
			else if (ended || r[j] < 32 || r[j] > 126) return 0;
			else if (r[j] != ' ') visible = 1;
		}
		if (!visible) return 0;
		if (id == unit) match = r + 2;
	}
	if (!match) return 0;
	memcpy(label, match, 7);
	label[7] = 0;
	return 1;
}

// Cached MDC name for the display: 1 with 7 chars plus NUL in label, 0 when the caller shows hex.
// The same unit answers from the cache and a miss is cached too, so an unlisted unit costs one read.
int iddb_mdc_name(uint16_t unit, char label[8])
{
	if (unit != mdc_cached) {
		mdc_cached = unit;
		mdc_hit = 0;
		if (unit && iddb_mdc_find(unit, mdc_label)) mdc_hit = 1;
	}
	if (!mdc_hit) return 0;
	memcpy(label, mdc_label, sizeof mdc_label);
	return 1;
}
