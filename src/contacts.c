// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: your own DMR contacts in the data flash (see contacts.h for the layout and the two-sector rule)
#include <string.h>
#include "contacts.h"
#include "flash.h"

#define HDR 16u
#define REC 16u
extern uint8_t port_sect[4096];	// one sector, for the writes (shared with the cable link's buffer, as chans.c)
#define sec port_sect

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static int n = -1;			// how many (-1: not looked at yet)
static uint32_t cur_seq, cur_addr;	// the sector in use: its sequence and address
static uint8_t seeded;			// the sector's flags byte (bit 0: the built-in talk groups were put in)
static struct { uint32_t id; int16_t at; } last[4];	// the last answers of contacts_find (a call asks many times a second)
static uint8_t last_next;
static void forget(void) { for (int i = 0; i < 4; i++) last[i].id = 0; }

// the sector's check: an FNV-1a hash of the whole sector with the seq and check bytes left out
static uint16_t sect_check(const uint8_t *s)
{
	uint32_t h = 2166136261u;
	for (uint32_t i = 0; i < 4096; i++) {
		if (i >= 9 && i <= 14) continue;
		h ^= s[i]; h *= 16777619u;
	}
	return (uint16_t)(h ^ (h >> 16));
}

// read a sector and say whether it is a list: a new one (its check matches, seq at 9) or WaveX's own single-sector
// one (no seq, bytes 9-15 zero, byte 8 the seeded flag). Leaves the sector in sec.
static int sector_read(uint32_t addr, uint32_t *seq, int *cnt, uint8_t *flags)
{
	if (!flash_read(addr, sec, 4096)) return 0;
	if (memcmp(sec, "WXCT", 4) || rd16(sec + 6) != REC) return 0;
	int k = rd16(sec + 4);
	if (k > CT_MAX) return 0;
	*flags = sec[8];
	uint16_t want = (uint16_t)(sec[13] | sec[14] << 8);
	if (sect_check(sec) == want) { *seq = rd32(sec + 9); *cnt = k; return 1; }
	// WaveX's list: the spare header bytes are zero (write_back in its contacts.c)
	if (sec[8] <= 1 && sec[9] == 0 && sec[10] == 0 && sec[11] == 0 && sec[12] == 0 && sec[13] == 0 && sec[14] == 0 && sec[15] == 0) {
		*seq = 0; *cnt = k; return 1;
	}
	return 0;
}

static void open_list(void)
{
	uint32_t sa, sb; int ca, cb; static uint8_t fa, fb;
	int a = sector_read(FLASH_CONTACTS, &sa, &ca, &fa), b = sector_read(FLASH_CONTACTS2, &sb, &cb, &fb);
	n = 0; forget();
	cur_seq = 0; cur_addr = FLASH_CONTACTS; seeded = 0;
	if (a && (!b || sa >= sb)) { cur_seq = sa; cur_addr = FLASH_CONTACTS; n = ca; seeded = fa; }
	else if (b) { cur_seq = sb; cur_addr = FLASH_CONTACTS2; n = cb; seeded = fb; }
}
void contacts_reload(void) { n = -1; }
int contacts_count(void) { if (n < 0) open_list(); return n; }

static void decode(const uint8_t *r, contact_t *c)
{
	c->id = r[0] | r[1] << 8 | (uint32_t)r[2] << 16;
	c->priv = r[3] & 1;
	int k = 0;
	for (; k < CT_NAME && r[4 + k] && r[4 + k] != 0xFF; k++) c->name[k] = (char)(r[4 + k] >= 32 && r[4 + k] < 127 ? r[4 + k] : '?');
	c->name[k] = 0;
}
int contacts_get(int i, contact_t *c)
{
	uint8_t r[REC];
	if (i < 0 || i >= contacts_count() || !flash_read(cur_addr + HDR + REC * (uint32_t)i, r, REC)) return 0;
	decode(r, c);
	return 1;
}
int contacts_find(uint32_t id, contact_t *c)
{
	if (!id) return -1;
	int cnt = contacts_count();
	if (!cnt) return -1;
	for (int j = 0; j < 4; j++) if (last[j].id == id) { if (last[j].at >= 0 && c) contacts_get(last[j].at, c); return last[j].at; }
	int j = last_next++ & 3, at = -1;
	for (int i = 0; i < cnt; i++) {
		uint8_t r[REC];
		if (!flash_read(cur_addr + HDR + REC * (uint32_t)i, r, REC)) break;
		if ((r[0] | r[1] << 8 | (uint32_t)r[2] << 16) == id) { at = i; if (c) decode(r, c); break; }
	}
	last[j].id = id; last[j].at = (int16_t)at;
	return at;
}

static int before(const contact_t *a, const uint8_t *r)	// a sorts before record r (by name, then ID)
{
	contact_t b; decode(r, &b);
	for (int k = 0; k <= CT_NAME; k++) {
		int x = (unsigned char)a->name[k], y = (unsigned char)b.name[k];
		if (x >= 'a' && x <= 'z') x -= 32;
		if (y >= 'a' && y <= 'z') y -= 32;
		if (x && (x < 32 || x >= 127)) x = '?';	// as decode() shows it; NUL stays NUL, or the end check never fires
		if (y && (y < 32 || y >= 127)) y = '?';
		if (x != y) return x < y;
		if (!x) break;
	}
	return a->id < b.id;
}
// write the sector in RAM to the other one, with the next sequence and its check; the sector in use is untouched
// until the other one is whole, so a power cut leaves the last good list.
static int write_back(int cnt)
{
	uint32_t seq = cur_seq + 1;
	uint32_t addr = (cur_addr == FLASH_CONTACTS) ? FLASH_CONTACTS2 : FLASH_CONTACTS;
	memcpy(sec, "WXCT", 4);
	sec[4] = (uint8_t)cnt; sec[5] = (uint8_t)(cnt >> 8); sec[6] = (uint8_t)REC; sec[7] = 0;
	sec[8] = seeded;
	sec[9] = (uint8_t)seq; sec[10] = (uint8_t)(seq >> 8); sec[11] = (uint8_t)(seq >> 16); sec[12] = (uint8_t)(seq >> 24);
	sec[13] = 0; sec[14] = 0; sec[15] = 0;
	memset(sec + HDR + REC * (uint32_t)cnt, 0xFF, 4096 - HDR - REC * (uint32_t)cnt);
	uint16_t ck = sect_check(sec);
	sec[13] = (uint8_t)ck; sec[14] = (uint8_t)(ck >> 8);
	if (!flash_save(addr, sec, 4096)) { n = -1; return 0; }
	cur_seq = seq; cur_addr = addr; n = cnt;
	forget();
	return 1;
}
static int load_sector(void)
{
	int cnt = contacts_count();
	if (!flash_read(cur_addr, sec, 4096)) return -1;
	if (memcmp(sec, "WXCT", 4)) { cnt = 0; seeded = 0; }	// a fresh (erased) sector
	else seeded = sec[8];
	return cnt;
}
int contacts_del(int i)
{
	int cnt = load_sector();
	if (cnt < 0 || i < 0 || i >= cnt) return 0;
	uint8_t *at = sec + HDR + REC * (uint32_t)i;
	memmove(at, at + REC, REC * (uint32_t)(cnt - i - 1));
	return write_back(cnt - 1);
}
static int insert(int cnt, const contact_t *c)	// into the sector in RAM at its sorted place (room checked before)
{
	int w = 0;
	while (w < cnt && !before(c, sec + HDR + REC * (uint32_t)w)) w++;
	uint8_t *at = sec + HDR + REC * (uint32_t)w;
	memmove(at + REC, at, REC * (uint32_t)(cnt - w));
	memset(at, 0, REC);
	at[0] = (uint8_t)c->id; at[1] = (uint8_t)(c->id >> 8); at[2] = (uint8_t)(c->id >> 16); at[3] = c->priv ? 1 : 0;
	for (int k = 0; k < CT_NAME && c->name[k]; k++) at[4 + k] = (uint8_t)c->name[k];
	return w;
}
int contacts_put(int i, const contact_t *c)
{
	if (!c->id || c->id > CT_ID_MAX) return -1;
	int cnt = load_sector();
	if (cnt < 0) return -1;
	if (i >= 0 && i < cnt) {			// changed: out of its old place first
		uint8_t *at = sec + HDR + REC * (uint32_t)i;
		memmove(at, at + REC, REC * (uint32_t)(cnt - i - 1));
		cnt--;
	} else if (cnt >= CT_MAX) return -1;
	for (int j = 0; j < cnt; j++) {			// a duplicate ID at another place is refused
		const uint8_t *r = sec + HDR + REC * (uint32_t)j;
		if ((r[0] | r[1] << 8 | (uint32_t)r[2] << 16) == c->id) return -2;
	}
	int w = insert(cnt, c);
	return write_back(cnt + 1) ? w : -1;
}
int contacts_seed(const ct_default_t *d, int nd)
{
	int cnt = load_sector();
	if (cnt < 0) return 0;
	if (!memcmp(sec, "WXCT", 4) && (sec[8] & 1)) return 0;	// done before (or the PC wrote them)
	for (int i = 0; i < nd && cnt < CT_MAX; i++) {
		int have = 0;
		for (int j = 0; j < cnt && !have; j++) { const uint8_t *r = sec + HDR + REC * (uint32_t)j; have = (r[0] | r[1] << 8 | (uint32_t)r[2] << 16) == d[i].id && !(r[3] & 1); }
		if (have) continue;
		contact_t c; memset(&c, 0, sizeof c); c.id = d[i].id;
		strncpy(c.name, d[i].name, CT_NAME);
		insert(cnt, &c); cnt++;
	}
	seeded = 1;
	return write_back(cnt);
}
