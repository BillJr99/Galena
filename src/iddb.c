// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the DMR ID database in the data flash at FLASH_IDDB. Sector 0: "WXID", count (u32 LE), record size
// (24). From the next sector: records sorted by ID: ID (u24 LE), callsign (7, zero padded), name (14, zero padded).
// The PC page writes the records first and the header last, so a cut-short upload is never used. Looked up by a
// binary search (about 19 reads of 24 bytes); the last answer is kept.
#include <string.h>
#include "iddb.h"
#include "flash.h"
#define REC 24
static int known = -1; static uint32_t n;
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
void iddb_reset(void) { known = -1; }
int iddb_find(uint32_t id, char call[8], char name[16])
{
	static uint32_t last_id; static int last_ok; static char lc[8], ln[16];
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
