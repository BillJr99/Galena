// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 1.4.1: what the PC reads back over the cable besides your channels and the settings (see pcread.h).
// The Channel Manager used to say "the radio can't send back its repeaters, satellites, boot picture or DMR ID
// database", and showed only your own zones; these answers let it show the radio as it is.
#include <string.h>
#include "pcread.h"
#include "flash.h"
#include "port.h"
#include "radio.h"
#include "chans.h"
#include "iddb.h"
#include "ui.h"
#include "aprs_map.h"

static int area(int a, uint32_t *base, uint32_t *nsec)
{
	switch (a) {
	case PCR_BOOT: *base = BOOT_IMG_ADDR; *nsec = 40; return 1;
	case PCR_IDS: *base = FLASH_IDDB; *nsec = (FLASH_IDDB_END - FLASH_IDDB) / 4096u; return 1;
	case PCR_RPT: *base = FLASH_RPT; *nsec = (FLASH_RPT_END - FLASH_RPT) / 4096u; return 1;
	case PCR_SATS: *base = FLASH_TLE; *nsec = 1; return 1;
	case PCR_MAP: *base = FLASH_MAP; *nsec = (FLASH_MAP_END - FLASH_MAP) / 4096u; return 1;
	}
	return 0;
}
int pcread_area(int a, uint32_t sc, int part, uint8_t out[1024])
{
	uint32_t base, nsec;
	if (!area(a, &base, &nsec) || sc >= nsec || part < 0 || part > 3) return 0;
	return flash_read(base + 4096u * sc + 1024u * (uint32_t)part, out, 1024);
}
const char *pcread_area_name(int a)
{
	return a == PCR_BOOT ? "reading start-up picture" : a == PCR_IDS ? "reading DMR IDs" : a == PCR_RPT ? "reading repeaters" :
	       a == PCR_MAP ? "reading street map" : "reading satellites";
}
uint32_t pcread_area_used(int a)	// the header sector and the records after it (as the PC asks for them)
{
	if (a == PCR_BOOT) return 38;	// 16 + 240 x 320 x 2 bytes
	if (a == PCR_IDS) return 1 + (iddb_count() * 24u + 4095u) / 4096u;
	if (a == PCR_RPT) {	// 1.5: 32-byte records (the website, the Channel Manager) or 48 (tools/repeaters.html: a channel record each)
		int n = radio_repeaters_web(); uint8_t h[12]; uint32_t sz = flash_read(FLASH_RPT, h, sizeof h) && h[8] == 48 ? 48u : 32u;
		return 1 + ((uint32_t)(n > 0 ? n : 0) * sz + 4095u) / 4096u;
	}
	if (a == PCR_MAP) { uint32_t size; if (!flash_read(FLASH_MAP + 8, &size, sizeof size)) return 1;
		return size >= APRS_MAP_HEADER && size <= FLASH_MAP_MAX ? 1 + (size + 4095u) / 4096u : (FLASH_MAP_END - FLASH_MAP) / 4096u; }
	return 1;
}
// 'h': a CRC-32 (the zip one) of each 4 KB sector of the channel area, so the PC sees what differs from what it would
// write without reading it all: it reads and writes only those sectors (the Channel Manager's quick write and its
// backup of what a write replaces). A nibble table keeps it small; 192 KB take a fraction of a second
static uint32_t crc32_add(uint32_t c, const uint8_t *p, uint32_t n)
{
	static const uint32_t t[16] = { 0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
		0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu, 0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu };
	while (n--) { c ^= *p++; c = (c >> 4) ^ t[c & 15]; c = (c >> 4) ^ t[c & 15]; }
	return c;
}
int pcread_crcs(int a, uint8_t *work, uint8_t *o)	// work: 4 KB; o may be the same buffer (filled at the end)
{
	uint32_t crc[48], n = (FLASH_CH_END - FLASH_CH) / 4096u;
	if (a != 0 || n > 48) return 0;
	for (uint32_t s = 0; s < n; s++) {
		if (!flash_read(FLASH_CH + 4096u * s, work, 4096)) return 0;
		crc[s] = ~crc32_add(0xFFFFFFFFu, work, 4096);
	}
	o[0] = 0; o[1] = (uint8_t)n;
	for (uint32_t s = 0; s < n; s++) { o[2 + 4 * s] = (uint8_t)crc[s]; o[3 + 4 * s] = (uint8_t)(crc[s] >> 8); o[4 + 4 * s] = (uint8_t)(crc[s] >> 16); o[5 + 4 * s] = (uint8_t)(crc[s] >> 24); }
	return 2 + 4 * (int)n;
}
int pcread_zones(int first, uint8_t *o)
{
	int n = zone_count(), k = 0;
	o[0] = (uint8_t)n; o[1] = (uint8_t)first;
	for (int z = first; z >= 0 && z < n && k < PCR_ZPAGE; z++, k++) {
		uint8_t *e = o + 3 + PCR_ZENT * k;
		int len = zone_len(z);
		e[0] = (uint8_t)(z < 3 ? z : zone_is_mine(z) ? PCR_Z_MINE : zone_is_codeplug(z) ? PCR_Z_OLD : PCR_Z_LIST);
		e[1] = (uint8_t)((ui_zone_shown(z) ? PCR_ZF_SHOWN : 0) | (radio_zone_ch(z) ? PCR_ZF_TICK : 0));
		e[2] = (uint8_t)len; e[3] = (uint8_t)(len >> 8);
		memset(e + 4, 0, PCR_ZENT - 4); strncpy((char *)e + 4, zone_name(z), PCR_ZENT - 5);
	}
	o[2] = (uint8_t)k;
	return 3 + PCR_ZENT * k;
}
int pcread_chans(int z, int first, uint8_t *o)
{
	int k = 0;
	o[0] = (uint8_t)z; o[1] = (uint8_t)first; o[2] = (uint8_t)(first >> 8);
	if (z >= 0 && z < zone_count() && first >= 0)
		for (int i = first, n = zone_len(z); i < n && k < PCR_CPAGE; i++, k++) {
			uint8_t *r = o + 4 + CH_REC * k;
			chans_encode(zone_chan(z, i), r);
			r[26] = (uint8_t)((r[26] & ~0x40) | (radio_chan_skip(z, i) ? 0x40 : 0));	// left out of scans, as the radio decides it
			const chan_t *c = zone_chan(z, i);	// the old radio's names have 16 characters, the record 14: the last two in
			r[35] = (uint8_t)c->name[14]; r[36] = r[35] ? (uint8_t)c->name[15] : 0;	// its spare bytes (this answer only)
		}
	o[3] = (uint8_t)k;
	return 4 + CH_REC * k;
}
