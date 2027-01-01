// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 1.4.1: what the PC reads back over the cable besides your channels and the settings (port.c 'r', 'k',
// 'c'): the start-up picture, the DMR ID database, the repeaters and the satellites as the memory chip keeps them, and
// every zone the radio lists, with its channels as the channel store's 40-byte records (chans.c).
#pragma once
#include <stdint.h>

#define PCR_BOOT 0	// 'r' areas: the start-up picture (BOOT_IMG_ADDR, 40 sectors)
#define PCR_IDS  1	// the DMR ID database (FLASH_IDDB: the header sector, then 24-byte records)
#define PCR_RPT  2	// the repeaters from the website (FLASH_RPT: the header sector, then 32-byte records)
#define PCR_SATS 3	// the satellites from the website (FLASH_TLE, one sector)
#define PCR_MAP  4	// N6: the user's street map (FLASH_MAP), written only after a load

#define PCR_ZPAGE 46	// 'k': zones in one answer (3 + 46 x 22 bytes)
#define PCR_ZENT  22	// kind, flags, channels (u16), name (18, zero padded)
#define PCR_CPAGE 25	// 'c': channels in one answer (4 + 25 x 40 bytes)

// zone kinds in 'k'
#define PCR_Z_WAVEX 0	// WaveX's own channels
#define PCR_Z_MEM   1	// the Memories
#define PCR_Z_RPT   2	// the nearest repeaters
#define PCR_Z_MINE  3	// one of your channel zones (read and written with 'L' / 'H')
#define PCR_Z_OLD   4	// a zone the old firmware left (read only on the radio)
#define PCR_Z_LIST  5	// a personal build's own list, before it became a zone of yours
// zone flags in 'k'
#define PCR_ZF_SHOWN 1	// the ZONES app lists it
#define PCR_ZF_TICK  2	// ticked there (channel mode)

int pcread_area(int area, uint32_t sector, int part, uint8_t out[1024]);	// 1 read, 0 no such area / sector / part
const char *pcread_area_name(int area);		// for the screen ("reading DMR IDs")
uint32_t pcread_area_used(int area);		// sectors holding something (the progress on the screen)
int pcread_zones(int first, uint8_t *out);	// the 'k' answer; its length
int pcread_crcs(int area, uint8_t *work4k, uint8_t *out);	// 'h' (1.4.1): area 0, the channel area -> 0, sectors, a CRC-32 per sector; its length
int pcread_chans(int zone, int first, uint8_t *out);	// the 'c' answer; its length (bytes 35-36 of a record: name characters 15-16)
