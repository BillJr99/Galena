// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: your own channels and zones in the data flash (see chans.h for the layout)
#include <string.h>
#include "chans.h"
#include "flash.h"

#define HDR FLASH_CH
#define MEMB (FLASH_CH + 4096u)
#define RECS (FLASH_CH + 3u * 4096u)

static struct { char name[17]; uint16_t first, n; uint8_t flags; } zl[CH_ZONES];	// flags (1.3): the zone entry's byte 20, bit 0 = in channel mode
static int nz;
extern uint8_t port_sect[4096];	// one sector, for the writes (shared with the cable link's buffer)
#define sec port_sect

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void wr16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void wr32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

// a small cache of decoded channels: zone_chan() is called many times for the same channel.
// The least recently used one goes, so the channel in use is not thrown out by scan, dual watch
// and the home card after 16 other lookups (which showed another channel's talk group).
#define NC 16
#define CREC_EMPTY 0xFFFFu		// no record (a record number stays below CH_RECS)
static struct { uint32_t r; chan_t c; } cache[NC];	// low 16 bits: the record; high 16: when it was last used
static uint32_t cache_clock;
static void cache_clear(void) { for (int i = 0; i < NC; i++) cache[i].r = CREC_EMPTY; }
void chans_cache_clear(void) { cache_clear(); }					// a sector was written over the cable: decode again

static int tgn_n = -1;			// 1.3: talk group names: how many (-1: not looked at yet)
void chans_load(void)
{
	uint8_t h[16];
	nz = 0; cache_clear();
	tgn_n = -1;
	if (!flash_read(HDR, h, 16) || memcmp(h, "WXC1", 4)) return;
	int n = rd16(h + 4);
	if (n > CH_ZONES) n = CH_ZONES;
	for (int z = 0; z < n; z++) {
		uint8_t e[24];
		if (!flash_read(HDR + 16u + 24u * (uint32_t)z, e, 24)) break;
		int k = 0;
		for (; k < 16 && e[k] && e[k] != 0xFF; k++) zl[z].name[k] = (char)(e[k] >= 32 && e[k] < 127 ? e[k] : '?');
		zl[z].name[k] = 0;
		if (!k) strcpy(zl[z].name, "Zone");
		zl[z].first = rd16(e + 16); zl[z].n = rd16(e + 18);
		zl[z].flags = e[20] == 0xFF ? 0 : e[20];	// (1.3; an entry written before it has 0 there, an erased one FF)
		if (zl[z].first >= CH_MEMBERS || zl[z].first + zl[z].n > CH_MEMBERS) zl[z].n = 0;
	}
	nz = n;
}
int chans_zones(void) { return nz; }
const char *chans_zone_name(int z) { return z >= 0 && z < nz ? zl[z].name : ""; }
int chans_zone_len(int z) { return z >= 0 && z < nz ? zl[z].n : 0; }
int chans_rec_of(int z, int i)
{
	uint8_t m[2];
	if (z < 0 || z >= nz || i < 0 || i >= zl[z].n) return -1;
	if (!flash_read(MEMB + 2u * (uint32_t)(zl[z].first + i), m, 2)) return -1;
	int r = rd16(m);
	return r < CH_RECS ? r : -1;
}
static void decode(const uint8_t *r, chan_t *c)
{
	memset(c, 0, sizeof *c);
	int k = 0;
	for (; k < 14 && r[k] && r[k] != 0xFF; k++) c->name[k] = (char)(r[k] >= 32 && r[k] < 127 ? r[k] : '?');
	c->name[k] = 0;
	c->rx = rd32(r + 14); c->tx = rd32(r + 18);
	if (c->rx < 16000000 || c->rx > 1300000000) c->rx = 0;
	if (c->tx == 0xFFFFFFFF || (c->tx && (c->tx < 16000000 || c->tx > 1300000000))) c->tx = 0;
	c->rx_tone = rd16(r + 22); c->tx_tone = rd16(r + 24);
	if (c->rx_tone == 0xFFFF) c->rx_tone = 0;
	if (c->tx_tone == 0xFFFF) c->tx_tone = 0;
	c->wide = r[26] & 1; c->group = (r[26] >> 1) & 1;
	c->digital = r[27] <= 8 ? r[27] : 0;
	c->cc = r[28] & 15; c->ts = r[28] & 0x10 ? 2 : 1;
	c->tg = rd32(r + 30); if (c->tg == 0xFFFFFFFF) c->tg = 0;
	// 1.1.3: power (flags bits 4-5), AM / SSB receive (flags bits 2-3), squelch (byte 29), receive talk group list
	// (byte 34). An old record has zeros there (the radio's own settings); a byte of FF reads as 0 as well
	c->power = r[26] == 0xFF ? 0 : (uint8_t)((r[26] >> 4) & 3);
	c->skip = r[26] == 0xFF ? 0 : (uint8_t)((r[26] >> 6) & 1);	// 1.3: left out of scans (flags bit 6)
	c->alias = r[26] == 0xFF ? 0 : (uint8_t)((r[26] >> 7) & 1);	// our name in the P25 low speed data (off by default)
	c->am = r[26] == 0xFF || c->digital ? 0 : (uint8_t)((r[26] >> 2) & 3);
	if (c->am == 3) c->am = 0;
	c->sq = r[29] <= 10 ? r[29] : 0;
	c->rxg = r[34] <= CH_RXG ? r[34] : 0;
	c->ctcss_tail = !c->digital && r[37] <= 3 ? r[37] : 0;	// 1.7 (N2UGS): the FM CTCSS tail (byte 37, spare for FM)
	// Older records can contain tones even on digital channels. Only a marked
	// digital record uses these bytes for settings. An erased byte reads as FF.
	if (c->digital && r[28] != 0xFF && (r[28] & 0x80)) {
		c->settings_mode = c->digital;
		memcpy(c->xt, r + 22, 4); memcpy(c->xb, r + 35, 5); c->x28 = (uint8_t)(r[28] >> 5);
		c->rx_tone = c->tx_tone = 0;
	}
	if (!c->name[0]) strcpy(c->name, "Channel");
}
void chans_decode(const uint8_t *r, chan_t *c) { decode(r, c); }	// EA7JRS: the repeater list's 48-byte records start with one
static void encode(const chan_t *c, uint8_t *r)
{
	memset(r, 0, CH_REC);
	strncpy((char *)r, c->name, 14);
	wr32(r + 14, c->rx); wr32(r + 18, c->tx);
	wr16(r + 22, c->rx_tone); wr16(r + 24, c->tx_tone);
	r[26] = (uint8_t)((c->wide & 1) | (c->group & 1) << 1 | (c->am & 3) << 2 | (c->power & 3) << 4 | (c->skip & 1) << 6 | (c->alias & 1) << 7);
	r[27] = c->digital;
	r[28] = (uint8_t)((c->cc & 15) | (c->ts == 2 ? 0x10 : 0));
	r[29] = c->sq <= 10 ? c->sq : 0;
	wr32(r + 30, c->tg);
	r[34] = c->rxg <= CH_RXG ? c->rxg : 0;
	if (!c->digital) r[37] = c->ctcss_tail <= 3 ? c->ctcss_tail : 0;	// 1.7 (N2UGS): the FM CTCSS tail
	if (c->digital && c->digital == c->settings_mode && (c->x28 & 4)) {	// 1.7: the mode's own settings (chans.h); only then are bytes 22-25 not tones
		memcpy(r + 22, c->xt, 4); memcpy(r + 35, c->xb, 5); r[28] |= (uint8_t)((c->x28 & 7) << 5);
	}
}
void chans_encode(const chan_t *c, uint8_t *r) { encode(c, r); }	// 1.4.1: any zone's channel as a record (pcread.c)
static chan_t blank = { .name = "-", .wide = 1, .cc = 1, .ts = 1, .group = 1 };
const chan_t *chans_get(int z, int i)
{
	int rec = chans_rec_of(z, i);
	if (rec < 0) return &blank;
	for (int k = 0; k < NC; k++) if ((cache[k].r & 0xFFFFu) == (uint32_t)rec) {
		cache[k].r = (cache[k].r & 0xFFFFu) | ((++cache_clock & 0xFFFFu) << 16); return &cache[k].c;
	}
	uint8_t r[CH_REC]; int ok = 0;
	for (int t = 0; t < 3 && !ok; t++) ok = flash_read(RECS + CH_REC * (uint32_t)rec, r, CH_REC);
	if (!ok) return &blank;					// (not kept: the next look reads it again)
	int k = 0;
	uint32_t oldest = 0;			// the age, not the stamp: the stamp's 16 bits wrap
	for (int j = 0; j < NC; j++) {
		uint32_t age = (cache[j].r & 0xFFFFu) == CREC_EMPTY ? 0x10000u : (cache_clock - (cache[j].r >> 16)) & 0xFFFFu;
		if (age > oldest) { oldest = age; k = j; }
	}
	decode(r, &cache[k].c); cache[k].r = (uint32_t)rec | ((++cache_clock & 0xFFFFu) << 16);
	return &cache[k].c;
}
int chans_total(void)
{
	int n = 0; uint8_t f[4];
	for (int r = 0; r < CH_RECS; r++) if (flash_read(RECS + CH_REC * (uint32_t)r, f, 4) && rd32(f) != 0xFFFFFFFF) n++;
	return n;
}

// ---- writing ----
static int sector_edit(uint32_t addr, const void *data, uint32_t len)	// read the sector, change len bytes at addr, write it
{
	uint32_t base = addr & ~4095u, off = addr - base;
	if (off + len > 4096 || !flash_read(base, sec, 4096)) return 0;
	memcpy(sec + off, data, len);
	return flash_save(base, sec, 4096);
}
static int header_write(void)		// the header from the zone list in memory
{
	uint8_t h[16];
	if (!flash_read(HDR, sec, 4096)) return 0;
	// 1.1.3: only the zone table is rewritten: past it (CH_RXG_AT) the sector holds the receive talk group lists
	memset(sec, 0xFF, 16 + 24 * CH_ZONES);
	memcpy(h, "WXC1", 4); wr16(h + 4, (uint16_t)nz); wr16(h + 6, 0); memset(h + 8, 0, 8);
	memcpy(sec, h, 16);
	for (int z = 0; z < nz; z++) {
		uint8_t *e = sec + 16 + 24 * z;
		memset(e, 0, 24); strncpy((char *)e, zl[z].name, 16);
		wr16(e + 16, zl[z].first); wr16(e + 18, zl[z].n);
		e[20] = zl[z].flags;
	}
	return flash_save(HDR, sec, 4096);
}
static int members_used(void) { int m = 0; for (int z = 0; z < nz; z++) if (zl[z].first + zl[z].n > m) m = zl[z].first + zl[z].n; return m; }
static int member_get(int k) { uint8_t m[2]; return flash_read(MEMB + 2u * (uint32_t)k, m, 2) ? rd16(m) : -1; }
static uint8_t memb_img[2 * 4096];
static int members_save(void) { return flash_read(MEMB, memb_img, 4096) && flash_read(MEMB + 4096u, memb_img + 4096, 4096); }
static void members_restore(void) { flash_save(MEMB, memb_img, 4096); flash_save(MEMB + 4096u, memb_img + 4096, 4096); }
// insert value v at list position p (everything from p moves up one); the upper sector first, so its new contents
// are made from old entries that are still unchanged. Both sectors go: on a failed second save the first is put back
// from the image, so 0 means the list is exactly as it was. room: the caller has already taken an entry out (a move),
// so there is a free place even when the zone lengths already add up to CH_MEMBERS.
static int members_insert(int p, uint16_t v, int room)
{
	int used = members_used();
	if ((used >= CH_MEMBERS && !room) || p > used) return 0;
	if (p <= 2048 && used >= 2048 && member_get(2047) < 0) return 0;	// the cross-sector read, before any write
	if (!members_save()) return 0;
	for (int s = 1; s >= 0; s--) {
		int k0 = s * 2048;
		if (k0 > used) continue;
		if (!flash_read(MEMB + 4096u * (uint32_t)s, sec, 4096)) { members_restore(); return 0; }
		for (int j = 2047; j >= 0; j--) {
			int k = k0 + j;
			if (k < p || k > used) continue;
			uint16_t nv = k == p ? v : j > 0 ? rd16(sec + 2 * (j - 1)) : (uint16_t)member_get(k - 1);
			wr16(sec + 2 * j, nv);
		}
		if (!flash_save(MEMB + 4096u * (uint32_t)s, sec, 4096)) { members_restore(); return 0; }
	}
	return 1;
}
// remove the entry at p (everything above moves down one); the lower sector first. Same as members_insert: a failed
// second save puts the first sector back, so 0 means the list is exactly as it was.
static int members_remove(int p)
{
	int used = members_used();
	if (p <= 2047 && used > 2048 && member_get(2048) < 0) return 0;	// the cross-sector read, before any write
	if (!members_save()) return 0;
	for (int s = 0; s < 2; s++) {
		int k0 = s * 2048;
		if (k0 + 2047 < p || k0 >= used) continue;
		if (!flash_read(MEMB + 4096u * (uint32_t)s, sec, 4096)) { members_restore(); return 0; }
		for (int j = 0; j < 2048; j++) {
			int k = k0 + j;
			if (k < p) continue;
			uint16_t nv = k + 1 < used ? (j + 1 < 2048 ? rd16(sec + 2 * (j + 1)) : (uint16_t)member_get(k + 1)) : 0xFFFF;
			wr16(sec + 2 * j, nv);
		}
		if (!flash_save(MEMB + 4096u * (uint32_t)s, sec, 4096)) { members_restore(); return 0; }
	}
	return 1;
}

// ---- rollback images: a write that fails after the list moved must put the list and the zone table back
static uint8_t zl_img[sizeof zl];
static int zl_img_nz;
static void zones_save(void) { memcpy(zl_img, zl, sizeof zl); zl_img_nz = nz; }
static void zones_restore(void) { memcpy(zl, zl_img, sizeof zl); nz = zl_img_nz; }

static int free_record(void)
{
	uint8_t f[4];
	for (int r = 0; r < CH_RECS; r++) if (flash_read(RECS + CH_REC * (uint32_t)r, f, 4) && rd32(f) == 0xFFFFFFFF) return r;
	return -1;
}
static int record_write(int rec, const chan_t *c)
{
	uint8_t r[CH_REC];
	if (c) encode(c, r); else memset(r, 0xFF, CH_REC);
	cache_clear();
	uint32_t a = RECS + CH_REC * (uint32_t)rec, b = a + CH_REC - 1;
	if ((a & ~4095u) == (b & ~4095u)) return sector_edit(a, r, CH_REC);
	uint32_t first = 4096 - (a & 4095u);		// a record across two sectors
	uint8_t old[CH_REC];
	if (!flash_read(a, old, first)) return 0;
	if (!sector_edit(a, r, first)) return 0;
	if (!sector_edit(a + first, r + first, CH_REC - first)) { sector_edit(a, old, first); return 0; }	// the first half back
	return 1;
}
int chans_new_zone(const char *name)
{
	if (nz >= CH_ZONES) return -1;
	if (!nz) {				// nothing yet: a fresh header (the member list starts empty)
		uint8_t h[4];
		if (!flash_read(HDR, h, 4) || memcmp(h, "WXC1", 4)) {	// the area may hold old data: clear the list and records
			memset(sec, 0xFF, 4096);
			for (uint32_t a = MEMB; a < FLASH_CH + CH_TGN_AT2; a += 4096u) if (!flash_save(a, sec, 4096)) return -1;	// (1.3: not the talk group names after them)
		}
	}
	memset(zl[nz].name, 0, sizeof zl[nz].name); strncpy(zl[nz].name, name, 16);
	zl[nz].first = (uint16_t)members_used(); zl[nz].n = 0; zl[nz].flags = 0;
	nz++;
	if (!header_write()) { nz--; return -1; }
	return nz - 1;
}
int chans_add(int z, int at, const chan_t *c)
{
	if (z < 0 || z >= nz) return 0;
	int rec = free_record();
	if (rec < 0 || !record_write(rec, c)) return 0;
	if (at < 0 || at > zl[z].n) at = zl[z].n;
	int p = zl[z].first + at;
	if (!members_insert(p, (uint16_t)rec, 0)) { record_write(rec, 0); return 0; }
	zones_save();
	zl[z].n++;
	// the zones that start above the new entry move up one. 1.3: an empty zone that starts where this zone does stays
	// there when the entry goes in at this zone's first place (it moved to inside this zone, and a channel added to it
	// later landed in this zone's list)
	for (int k = 0; k < nz; k++) if (k != z && (zl[k].first > p || (zl[k].first == p && (zl[k].n || at)))) zl[k].first++;
	if (!header_write()) { zones_restore(); members_restore(); record_write(rec, 0); return 0; }
	return 1;
}
// 1.3: many channels onto the end of a zone in a few sector writes (a zone copied, a list brought in): one at a time
// is three sector writes for each. The zone's members must be the last of the member list (a new zone's are).
// get(i) gives channel i, or 0 to leave it out. Returns how many went in; the header is written after each batch, so
// a cut-off run leaves the zone shorter, never broken.
int chans_append(int z, const chan_t *(*get)(int i), int n)
{
	enum { BATCH = 128 };
	static uint16_t got[BATCH];		// the records of one batch
	static uint8_t pick[BATCH];		// which of the caller's channels goes into each (an offset from the batch's first)
	if (z < 0 || z >= nz || n < 1) return 0;
	int used = members_used(), done = 0, next = 0, from = 0;
	if (zl[z].first + zl[z].n != used) return 0;
	cache_clear();
	while (next < n && used < CH_MEMBERS) {
		// 1. free records for the next channels (those get() leaves out take none)
		int m = 0, base = next;
		while (next < n && m < BATCH && used + m < CH_MEMBERS && next - base < 256) {
			if (!get(next)) { next++; continue; }
			uint8_t f[4]; int rec = -1;
			for (; from < CH_RECS; from++) if (flash_read(RECS + CH_REC * (uint32_t)from, f, 4) && rd32(f) == 0xFFFFFFFF) { rec = from++; break; }
			if (rec < 0) break;				// no room for more
			got[m] = (uint16_t)rec; pick[m] = (uint8_t)(next - base); m++; next++;
		}
		if (!m) break;
		// 2. the records, a sector at a time (a record can lie across two)
		uint32_t s0 = (RECS + CH_REC * (uint32_t)got[0]) & ~4095u, s1 = (RECS + CH_REC * (uint32_t)got[m - 1] + CH_REC - 1) & ~4095u;
		for (uint32_t sa = s0; sa <= s1; sa += 4096u) {
			int hit = 0;
			for (int j = 0; j < m; j++) {
				uint32_t a = RECS + CH_REC * (uint32_t)got[j], b = a + CH_REC;	// [a, b)
				if (b <= sa || a >= sa + 4096u) continue;
				if (!hit) { if (!flash_read(sa, sec, 4096)) return done; hit = 1; }
				uint8_t r[CH_REC]; encode(get(base + pick[j]), r);
				uint32_t lo = a > sa ? a : sa, hi = b < sa + 4096u ? b : sa + 4096u;
				memcpy(sec + (lo - sa), r + (lo - a), hi - lo);
			}
			if (hit && !flash_save(sa, sec, 4096)) return done;
		}
		// 3. their numbers onto the end of the member list (it has two sectors)
		for (int s = 0; s < 2; s++) {
			int k0 = s * 2048, lo = used > k0 ? used : k0, hi = used + m < k0 + 2048 ? used + m : k0 + 2048;
			if (lo >= hi) continue;
			if (!flash_read(MEMB + 4096u * (uint32_t)s, sec, 4096)) return done;
			for (int k = lo; k < hi; k++) wr16(sec + 2 * (k - k0), got[k - used]);
			if (!flash_save(MEMB + 4096u * (uint32_t)s, sec, 4096)) return done;
		}
		// 4. the zone is that much longer
		zl[z].n = (uint16_t)(zl[z].n + m); used += m;
		if (!header_write()) { zl[z].n = (uint16_t)(zl[z].n - m); return done; }
		done += m;
	}
	cache_clear();
	return done;
}
int chans_set(int z, int i, const chan_t *c)
{
	int rec = chans_rec_of(z, i);
	return rec >= 0 && record_write(rec, c);
}
static int referenced(int rec)
{
	int used = members_used();
	for (int k = 0; k < used; k++) { int r = member_get(k); if (r < 0 || r == rec) return 1; }	// a failed read: assume referenced
	return 0;
}
int chans_remove(int z, int i)
{
	int rec = chans_rec_of(z, i);
	if (rec < 0) return 0;
	int p = zl[z].first + i;
	if (!members_remove(p)) return 0;
	zones_save();
	zl[z].n--;
	for (int k = 0; k < nz; k++) if (k != z && zl[k].first > p) zl[k].first--;
	if (!header_write()) { zones_restore(); members_restore(); return 0; }
	if (!referenced(rec)) record_write(rec, 0);
	cache_clear();
	return 1;
}
int chans_move(int z, int i, int to)
{
	int rec = chans_rec_of(z, i);
	if (rec < 0 || to < 0 || to >= zl[z].n || to == i) return rec >= 0;
	int p = zl[z].first + i, q = zl[z].first + to;
	if (!members_remove(p)) return 0;
	if (!members_insert(q, (uint16_t)rec, 1)) { members_insert(p, (uint16_t)rec, 1); return 0; }	// the remove left a free place
	cache_clear();
	return 1;
}

// ---- 1.1.3: a whole zone deleted on the radio. The member list closes the gap in one pass (lower sector first: every
// entry it takes comes from higher up, still unchanged), then each of the zone's records that no other zone holds is freed
static uint8_t refmap[((CH_RECS > CH_MEMBERS ? CH_RECS : CH_MEMBERS) + 7) / 8];	// a bit for each record (or each place of a zone)
// 1.3: every record no member points at, blanked, a sector at a time: one write for each sector that holds any (one
// write for each record before: a long wait after a big zone went). A record can lie across two sectors.
static void free_unreferenced(void)
{
	memset(refmap, 0, sizeof refmap);
	int left = members_used();
	for (int k = 0; k < left; k++) { int r = member_get(k); if (r < 0) return; if (r < CH_RECS) refmap[r >> 3] |= (uint8_t)(1 << (r & 7)); }	// a failed read: leave every record alone
	const uint32_t end = RECS + CH_REC * (uint32_t)CH_RECS;
	for (uint32_t sa = RECS; sa < end; sa += 4096u) {
		int r0 = (int)((sa - RECS) / CH_REC), r1 = (int)((sa + 4095u - RECS) / CH_REC), dirty = 0;	// the records that touch this sector
		if (!flash_read(sa, sec, 4096)) return;
		for (int r = r0; r <= r1 && r < CH_RECS; r++) {
			if (refmap[r >> 3] & (1 << (r & 7))) continue;
			uint32_t a = RECS + CH_REC * (uint32_t)r, b = a + CH_REC;
			uint32_t lo = a > sa ? a : sa, hi = b < sa + 4096u ? b : sa + 4096u;
			for (uint32_t x = lo; x < hi; x++) if (sec[x - sa] != 0xFF) { sec[x - sa] = 0xFF; dirty = 1; }
		}
		if (dirty && !flash_save(sa, sec, 4096)) return;
	}
	cache_clear();
}
int chans_delete_zone(int z)
{
	if (z < 0 || z >= nz) return 0;
	int p0 = zl[z].first, n = zl[z].n, used = members_used();
	zones_save();
	if (n) {
		for (int k = p0; k < used; k++) if (k + n < used && member_get(k + n) < 0) return 0;	// a read that would fail: leave the list alone
		if (!members_save()) return 0;
		for (int s = 0; s < 2; s++) {
			int k0 = s * 2048;
			if (k0 + 2047 < p0 || k0 >= used) continue;
			if (!flash_read(MEMB + 4096u * (uint32_t)s, sec, 4096)) { members_restore(); return 0; }
			for (int j = 0; j < 2048; j++) {
				int k = k0 + j;
				if (k < p0) continue;
				int src = k + n;
				wr16(sec + 2 * j, src < used ? (uint16_t)member_get(src) : 0xFFFF);
			}
			if (!flash_save(MEMB + 4096u * (uint32_t)s, sec, 4096)) { members_restore(); return 0; }	// the sector that went first back
		}
	}
	// the zone entry out, then every record no remaining member points at is freed (the zone's own, and any left over)
	for (int k = z; k < nz - 1; k++) zl[k] = zl[k + 1];
	nz--;
	for (int k = 0; k < nz; k++) if (zl[k].first > p0) zl[k].first = (uint16_t)(zl[k].first - n);
	if (!header_write()) { zones_restore(); if (n) members_restore(); return 0; }
	free_unreferenced();
	return 1;
}
// 1.3: every channel of a zone that drop() names, out in a few sector writes (one at a time is three for each).
// The member list closes up in one pass, the lower sector first (every entry it takes comes from higher up, still
// unchanged), then the zone table, then the records nobody points at any more. Returns how many went, -1 if a write
// failed.
int chans_remove_where(int z, int (*drop)(const chan_t *c))
{
	if (z < 0 || z >= nz || !drop) return 0;
	int p0 = zl[z].first, n = zl[z].n, used = members_used(), d = 0;
	memset(refmap, 0, sizeof refmap);		// first: which of the zone's places go
	for (int i = 0; i < n; i++) {
		uint8_t r[CH_REC]; chan_t c; int rec = member_get(p0 + i);
		if (rec < 0) return -1;		// a read that would fail: leave the list alone
		if (rec >= CH_RECS || !flash_read(RECS + CH_REC * (uint32_t)rec, r, CH_REC)) continue;
		decode(r, &c);
		if (drop(&c)) { refmap[i >> 3] |= (uint8_t)(1 << (i & 7)); d++; }
	}
	if (!d) return 0;
	zones_save();
	for (int k = p0; k < used; k++) if (member_get(k) < 0) return -1;	// the sector loop reads them
	if (!members_save()) return -1;
	int src = p0;					// the next old place an entry comes from
	for (int s = 0; s < 2; s++) {
		int k0 = s * 2048;
		if (k0 + 2047 < p0 || k0 >= used) continue;
		if (!flash_read(MEMB + 4096u * (uint32_t)s, sec, 4096)) { members_restore(); return -1; }
		for (int j = 0; j < 2048; j++) {
			int k = k0 + j;
			if (k < p0) continue;
			while (src < p0 + n && (refmap[(src - p0) >> 3] >> ((src - p0) & 7) & 1)) src++;
			uint16_t v = 0xFFFF;		// (src >= k: in this sector it is still as it was, higher up it is read)
			if (src < used) v = src < k0 + 2048 ? rd16(sec + 2 * (src - k0)) : (uint16_t)member_get(src);
			src++;
			wr16(sec + 2 * j, v);
		}
		if (!flash_save(MEMB + 4096u * (uint32_t)s, sec, 4096)) { members_restore(); return -1; }	// the sector that went first back
	}
	zl[z].n = (uint16_t)(n - d);
	for (int k = 0; k < nz; k++) if (k != z && zl[k].first > p0) zl[k].first = (uint16_t)(zl[k].first - d);
	if (!header_write()) { zones_restore(); members_restore(); return -1; }
	free_unreferenced();
	return d;
}
int chans_rename_zone(int z, const char *name)
{
	if (z < 0 || z >= nz) return 0;
	memset(zl[z].name, 0, sizeof zl[z].name); strncpy(zl[z].name, name, 16);
	return header_write();
}
// 1.3: a zone's flags (its entry's byte 20; bit 0: the zone is in channel mode, radio.c). They stay with the zone
// through renames, reordering by deletes, and the website's edits (which keeps the byte)
int chans_zone_flags(int z) { return z >= 0 && z < nz ? zl[z].flags : 0; }
int chans_zone_set_flags(int z, int flags)
{
	if (z < 0 || z >= nz) return 0;
	uint8_t was = zl[z].flags;
	if (was == (uint8_t)flags) return 1;
	zl[z].flags = (uint8_t)flags;
	if (!header_write()) { zl[z].flags = was; return 0; }
	return 1;
}

// ---- 1.1.3: receive talk group lists (sector 0 from CH_RXG_AT): CH_RXG lists of 56 bytes, a name (8) and up to
// CH_RXG_N talk groups (u32, 0 / FFFFFFFF unused). A DMR channel with list n (1..CH_RXG) plays only those groups
int chans_rxg(int n, char name[9], uint32_t *tg)
{
	uint8_t b[56];
	if (name) name[0] = 0;
	if (n < 1 || n > CH_RXG || !flash_read(HDR + CH_RXG_AT + 56u * (uint32_t)(n - 1), b, 56)) return 0;
	int k = 0;
	if (name) { int i = 0; for (; i < 8 && b[i] && b[i] != 0xFF; i++) name[i] = (char)(b[i] >= 32 && b[i] < 127 ? b[i] : '?'); name[i] = 0; }
	for (int i = 0; i < CH_RXG_N; i++) { uint32_t v = rd32(b + 8 + 4 * i); if (v && v != 0xFFFFFFFF && v < 0x1000000) { if (tg) tg[k] = v; k++; } }
	return k;
}

// ---- 1.3: your own talk group names (chans.h) ----
static struct { uint32_t key; char name[13]; uint8_t hit; } tgn_c[4];	// the last answers (a call asks many times a second)
static uint8_t tgn_next;
static uint8_t tgn_cur;			// 1.7: which copy is in use (0 = CH_TGN_AT, 1 = CH_TGN_AT2)
static uint32_t tgn_seq;			// its sequence
static uint32_t tgn_fnv(uint32_t h, const uint8_t *p, int n)
{
	for (int i = 0; i < n; i++) { h ^= p[i]; h *= 16777619u; }
	return h;
}
static uint32_t tgn_base(void) { return FLASH_CH + (tgn_cur ? CH_TGN_AT2 : CH_TGN_AT); }
// one copy: the header's seq and check over both sectors; an old table (bytes 9-15 zero) is sequence 0
static int tgn_read_copy(uint32_t base, int *cnt, uint32_t *seq)
{
	uint8_t h[16];
	if (!flash_read(base + 4096, sec, 4096)) return 0;
	uint32_t hh = tgn_fnv(2166136261u, sec, 4096);
	if (!flash_read(base, sec, 4096)) return 0;
	memcpy(h, sec, 16);
	if (memcmp(h, "WXTN", 4) || rd16(h + 6) != 16 || rd16(h + 4) > CH_TGN_MAX) return 0;
	if (!h[8] && !h[9] && !h[10] && !h[11] && !h[12] && !h[13] && !h[14] && !h[15]) {
		*seq = 0; *cnt = rd16(h + 4); return 1;
	}
	hh = tgn_fnv(hh, sec, 12); hh = tgn_fnv(hh, sec + 14, 4096 - 14);	// the seq (sec[8..11]) is under the check too
	if ((uint16_t)(hh ^ (hh >> 16)) != (uint16_t)(h[12] | h[13] << 8)) return 0;
	*seq = rd32(h + 8); *cnt = rd16(h + 4);
	return 1;
}
static void tgn_open(void)
{
	int ca, cb; uint32_t sa, sb;
	int a = tgn_read_copy(FLASH_CH + CH_TGN_AT, &ca, &sa), b = tgn_read_copy(FLASH_CH + CH_TGN_AT2, &cb, &sb);
	tgn_n = 0; memset(tgn_c, 0, sizeof tgn_c); tgn_cur = 0; tgn_seq = 0;
	if (a && (!b || sa >= sb)) { tgn_n = ca; tgn_seq = sa; }
	else if (b) { tgn_cur = 1; tgn_n = cb; tgn_seq = sb; }
}
int chans_tg_names(void) { if (tgn_n < 0) tgn_open(); return tgn_n; }
const char *chans_tg_name(int kind, uint32_t number)
{
	if (tgn_n < 0) tgn_open();
	if (!tgn_n || kind < 1 || kind > 255 || !number || number > 0xFFFFFF) return 0;
	uint32_t key = (uint32_t)kind << 24 | number;
	for (int i = 0; i < 4; i++) if (tgn_c[i].key == key) return tgn_c[i].hit ? tgn_c[i].name : 0;
	int lo = 0, hi = tgn_n - 1, k = tgn_next++ & 3;
	tgn_c[k].key = key; tgn_c[k].hit = 0;
	while (lo <= hi) {
		int mid = (lo + hi) / 2;
		uint8_t r[16];
		if (!flash_read(tgn_base() + 16u + 16u * (uint32_t)mid, r, sizeof r)) break;
		uint32_t v = rd32(r);
		if (v == key) {
			int n = 0;
			for (; n < 12 && r[4 + n] && r[4 + n] != 0xFF; n++) tgn_c[k].name[n] = (char)(r[4 + n] >= 32 && r[4 + n] < 127 ? r[4 + n] : '?');
			tgn_c[k].name[n] = 0; tgn_c[k].hit = n > 0;
			break;
		}
		if (v < key) lo = mid + 1; else hi = mid - 1;
	}
	return tgn_c[k].hit ? tgn_c[k].name : 0;
}
// 1.7: stepping through a kind's names in number order (the editor's P1 / P2 on a talk group): the first one after
// (or before) "from"; past the last it starts again at the other end. 0 if the kind has none
uint32_t chans_tg_step(int kind, uint32_t from, int dir)
{
	if (tgn_n < 0) tgn_open();
	if (!tgn_n || kind < 1 || kind > 255) return 0;
	uint32_t lo_key = (uint32_t)kind << 24, key = lo_key | (from & 0xFFFFFF);
	int lo = 0, hi = tgn_n;			// the first record with a key > key (dir 1) or >= key (dir -1)
	while (lo < hi) {
		int mid = (lo + hi) / 2; uint8_t r[4];
		if (!flash_read(tgn_base() + 16u + 16u * (uint32_t)mid, r, 4)) return 0;
		uint32_t v = rd32(r);
		if (dir > 0 ? v <= key : v < key) lo = mid + 1; else hi = mid;
	}
	int i = dir > 0 ? lo : lo - 1;
	for (int pass = 0; pass < 2; pass++) {
		if (i >= 0 && i < tgn_n) {
			uint8_t r[4];
			if (!flash_read(tgn_base() + 16u + 16u * (uint32_t)i, r, 4)) return 0;
			uint32_t v = rd32(r);
			if ((v >> 24) == (uint32_t)kind && (v & 0xFFFFFF)) return v & 0xFFFFFF;
		}
		// wrap: the kind's first (or last) entry
		lo = 0; hi = tgn_n;
		uint32_t want = dir > 0 ? lo_key : lo_key | 0xFFFFFF;
		while (lo < hi) {
			int mid = (lo + hi) / 2; uint8_t r[4];
			if (!flash_read(tgn_base() + 16u + 16u * (uint32_t)mid, r, 4)) return 0;
			if (rd32(r) < want + (dir > 0 ? 0u : 1u)) lo = mid + 1; else hi = mid;
		}
		i = dir > 0 ? lo : lo - 1;
	}
	return 0;
}

// 1.7: names written on the radio (Contacts). The table has two copies, each with a sequence and a check; a write
// goes to the other copy's second sector first, then its header sector, so a power cut keeps the old or the new list
static int tgn_rec(int i, uint8_t r[16]) { return flash_read(tgn_base() + 16u + 16u * (uint32_t)i, r, 16); }
static int tgn_find(uint32_t key, int *at)	// 1 there (at: its place), 0 not (at: where it would go), -1 can't read
{
	int lo = 0, hi = tgn_n; uint8_t r[16];
	while (lo < hi) { int mid = (lo + hi) / 2; if (!tgn_rec(mid, r)) return -1; if (rd32(r) < key) lo = mid + 1; else hi = mid; }
	*at = lo;
	if (lo < tgn_n) { if (!tgn_rec(lo, r)) return -1; if (rd32(r) == key) return 1; }
	return 0;
}
static int tgn_rewrite(int mode, int p, const uint8_t *rec)	// 0: delete p; 1: insert rec at p; 2: replace p
{
	int n = tgn_n, nn = mode == 1 ? n + 1 : mode == 0 ? n - 1 : n;
	uint32_t other = FLASH_CH + (tgn_cur ? CH_TGN_AT : CH_TGN_AT2);
	uint32_t seq = tgn_seq + 1;
	uint8_t h[16]; memset(h, 0, 16); memcpy(h, "WXTN", 4);
	wr16(h + 4, (uint16_t)nn); wr16(h + 6, 16);
	// the second sector first: the other copy's first sector stays until the second is whole
	memset(sec, 0xFF, 4096);
	for (int i = 255; i <= 510 && i < nn; i++) {
		uint8_t *d = sec + 16 + 16 * i - 4096;
		if ((mode == 1 || mode == 2) && i == p) memcpy(d, rec, 16);
		else if (!tgn_rec(mode == 0 ? (i < p ? i : i + 1) : mode == 1 ? (i < p ? i : i - 1) : i, d)) return 0;
	}
	uint32_t hh = tgn_fnv(2166136261u, sec, 4096);
	if (!flash_save(other + 4096, sec, 4096)) { tgn_n = -1; return 0; }
	memset(sec, 0xFF, 4096);
	memcpy(sec, h, 16);
	for (int i = 0; i <= 254 && i < nn; i++) {
		uint8_t *d = sec + 16 + 16 * i;
		if ((mode == 1 || mode == 2) && i == p) memcpy(d, rec, 16);
		else if (!tgn_rec(mode == 0 ? (i < p ? i : i + 1) : mode == 1 ? (i < p ? i : i - 1) : i, d)) return 0;
	}
	sec[8] = (uint8_t)seq; sec[9] = (uint8_t)(seq >> 8); sec[10] = (uint8_t)(seq >> 16); sec[11] = (uint8_t)(seq >> 24);
	hh = tgn_fnv(hh, sec, 12); hh = tgn_fnv(hh, sec + 14, 4096 - 14);
	uint16_t ck = (uint16_t)(hh ^ (hh >> 16));
	sec[12] = (uint8_t)ck; sec[13] = (uint8_t)(ck >> 8);
	if (!flash_save(other, sec, 4096)) { tgn_n = -1; return 0; }
	tgn_cur = !tgn_cur; tgn_seq = seq; tgn_n = nn; memset(tgn_c, 0, sizeof tgn_c);
	return 1;
}
int chans_tg_set(int kind, uint32_t number, const char *name)	// a name for a number (a new one, or a new name)
{
	if (tgn_n < 0) tgn_open();
	if (kind < 1 || kind > 255 || !number || number > 0xFFFFFF || !name || !name[0]) return 0;
	uint32_t key = (uint32_t)kind << 24 | number;
	uint8_t r[16]; memset(r, 0, 16); wr32(r, key);
	for (int i = 0; i < 12 && name[i]; i++) r[4 + i] = (uint8_t)name[i];
	int at, f = tgn_find(key, &at);
	if (f < 0) return 0;
	if (f) return tgn_rewrite(2, at, r);			// a rename: replace the record, with a fresh check
	if (tgn_n >= CH_TGN_MAX) return 0;
	return tgn_rewrite(1, at, r);
}
int chans_tg_del(int kind, uint32_t number)
{
	if (tgn_n < 0) tgn_open();
	int at, f = tgn_find((uint32_t)kind << 24 | (number & 0xFFFFFF), &at);
	return f == 1 && tgn_rewrite(0, at, 0);
}
uint32_t chans_tg_at(int kind, int i)	// the i-th number of a kind (in number order), 0 past the last
{
	if (tgn_n < 0) tgn_open();
	int at; if (tgn_find((uint32_t)kind << 24, &at) < 0) return 0;
	uint8_t r[16];
	if (i < 0 || at + i >= tgn_n || !tgn_rec(at + i, r) || (rd32(r) >> 24) != (uint32_t)kind) return 0;
	return rd32(r) & 0xFFFFFF;
}
int chans_tg_count(int kind)
{
	if (tgn_n < 0) tgn_open();
	int a, b; if (tgn_find((uint32_t)kind << 24, &a) < 0) return 0;
	if (kind >= 255) b = tgn_n;			// kind 255 has no next kind; the table ends here
	else if (tgn_find((uint32_t)(kind + 1) << 24, &b) < 0) return 0;
	return b - a;
}
// 1.7: a receive list written on the radio (Contacts > RX lists): its name and groups
int chans_rxg_set(int n, const char *name, const uint32_t *tg, int count)
{
	if (n < 1 || n > CH_RXG || count < 0 || count > CH_RXG_N) return 0;
	uint8_t b[56]; memset(b, 0, 56);
	for (int i = 0; i < 8 && name && name[i]; i++) b[i] = (uint8_t)name[i];
	for (int i = 0; i < count; i++) wr32(b + 8 + 4 * i, tg[i]);
	return sector_edit(HDR + CH_RXG_AT + 56u * (uint32_t)(n - 1), b, 56);
}
