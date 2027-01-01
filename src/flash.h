// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
int flash_read(uint32_t addr, void *buf, uint32_t len);	// the data flash, read only
uint32_t flash_id(void);
#define FLASH_SETTINGS  0x71E000u	// WaveX settings: two 4 KB sectors used in turn, the only ones WaveX writes
#define FLASH_SETTINGS2 0x71F000u	// (above the stock codeplug, contacts and calibration; RadioFoundry's spare gap)
#define FLASH_SETTINGS_OLD 0xFFF000u	// before 0.6.5 (the stock firmware's "unallocated block" sentinel: left alone now)
#define FLASH_MAP      0x748000u	// N6: the APRS street map, loaded only when the user asks
#define FLASH_MAP_END  0x7F8000u	// the end of the area; never reaches the ID database at 0x800000
#define FLASH_MAP_MAX  0xAF000u	// the map image: sectors 0..174; sector 175 holds the mark
#define FLASH_MAP_FLAG 0x7F7000u	// the mark sector, just past the image (the write path writes it last)
#define FLASH_MAP_SAVE 0xB0000u	// the whole area, mark sector included, as saved and put back
#define FLASH_IDDB     0x800000u	// the DMR ID database (header sector, then 24-byte records sorted by ID)
#define FLASH_IDDB_END 0xF78000u	// (0xFB0000 before 1.1: a longer list is cut to fit, sorted, so it still works)
#define FLASH_TRACK    0xF78000u	// the GPS track (1.1): 12-byte points, a ring over 8 sectors
#define FLASH_TRACK_END 0xF80000u
#define FLASH_CH       0xF80000u	// your channels and zones (1.1): header, two sectors of zone member lists, 40-byte records
#define FLASH_CH_END   0xFB0000u
#define FLASH_TLE      0xFB0000u	// satellites from the website: "WXTL", count, then 176-byte records (one sector)
#define FLASH_SSDV     0xFB1000u	// APRS+ (EA7JRS): the last SSDV image, its 256-byte packets by number (7 sectors, 112)
#define FLASH_SSDV_END 0xFB8000u
#define FLASH_APRS     0xFB8000u	// APRS+: the APRS settings (aprs.c), two sectors used in turn (unused before)
#define FLASH_APRS2    0xFB9000u
#define FLASH_APMSG    0xFBA000u	// APRS+: the APRS messages, two sectors used in turn
#define FLASH_APMSG2   0xFBB000u
#define FLASH_CONTACTS 0xFBC000u	// your DMR contacts made on the radio (contacts.h): two sectors used in turn
#define FLASH_CONTACTS2 0xFBD000u	// the other copy, so a power cut mid-write keeps the last list
#define FLASH_INBOX    0xFBE000u	// 1.8 (#191): the received messages (inbox.h) kept over power-off (msgkeep.c): one sector
#define FLASH_PAGES     0xFBF000u	// the pager pages, in the next sector
#define FLASH_RPT      0xFC0000u	// repeaters from the website: "WXRP" header sector, then 32-byte records
#define FLASH_RPT_END  0xFF0000u
int flash_save(uint32_t addr, const void *buf, uint32_t len);
int flash_erase(uint32_t addr);			// a sector to FF
int flash_program(uint32_t addr, const void *buf, uint32_t len);	// into erased bytes (within one sector)	// erase that sector, write it					// JEDEC ID, 0 if it doesn't answer
