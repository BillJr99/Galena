// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: your own channels and zones (1.1), in the data flash at FLASH_CH, written by the website's channel
// editor or edited on the radio. Read as needed (only the zone list stays in memory), so thousands of channels fit.
//
// Layout (all little-endian):
//   sector 0: "WXC1", zones (u16), records in use (u16, informational), then 128 zone entries of 24 bytes:
//             name (16, zero padded), first member (u16, index into the member list), member count (u16), 4 spare
//   sectors 1-2: the member list: u16 record numbers, zone by zone (4096 entries)
//   sector 3 on: 40-byte channel records; a free record starts FF FF FF FF at its receive frequency:
//             0 name (14, zero padded)   14 rx Hz (u32)   18 tx Hz (u32, 0 = receive only)
//             22 rx tone (u16)   24 tx tone (u16)   (0 none; CTCSS 0.1 Hz; DCS 0x8000 | octal, 0x4000 inverted)
//             26 flags: bit 0 wide, bit 1 group call, bits 4-5 power (0 the radio's setting, 1 low, 2 mid, 3 high)
//             27 digital: 0 FM, 1 DMR, 2 NXDN, 3 P25, 4 NXDN 9600, 5 dPMR, 6 YSF, 7 M17, 8 D-STAR
//             28 DMR color code (low 4 bits), timeslot 2 (bit 4)   29 squelch   30 talk group or ID (u32)   34 receive list
//             37 CTCSS tail (FM only, N2UGS): 0 Off, 1 180, 2 120, 3 55 Hz; a digital record's byte 37 is its own
//   WaveX 1.7 digital records with byte 28 bit 7 set and byte 28 different from FF
//   use bytes 22-25, 35-39 and bits 5-6 of byte 28 for mode settings. The cable
//   channel list replaces bytes 35-36 with the last two name characters.
//   1.1.3: flags bits 2-3 receive AM (1) / SSB (2) on an FM channel; byte 29 squelch (0 the radio's setting, 1-10 = SQ 0-9);
//   1.3: flags bit 6: left out of scans. Our P25 name in the low speed data: flags bit 7 (off by default).
//             byte 34 receive talk group list (0 none: every group plays; 1-16). Sector 0 from 0xC20: the 16 lists, 56 bytes
//             each: name (8, zero padded), 12 talk groups (u32; 0 or FFFFFFFF unused)
#pragma once
#include <stdint.h>
#include "radio.h"

#define CH_ZONES 128
#define CH_MEMBERS 4096
#define CH_REC 40
#define CH_RECS 4000
#define CH_RXG 16
#define CH_RXG_N 12
#define CH_RXG_AT 0xC20u

void chans_load(void);
void chans_decode(const uint8_t *r, chan_t *c);	// a 40-byte record (as above) into a channel (the repeater list uses it too)				// read the zone list again (after the website wrote it)
int chans_zones(void);
const char *chans_zone_name(int z);
int chans_zone_len(int z);
const chan_t *chans_get(int z, int i);		// i-th channel of zone z (a cached copy)
void chans_cache_clear(void);			// forget the decoded channels (a sector was written over the cable)
int chans_rec_of(int z, int i);		// its record number, -1 if none
// Editing on the radio (each returns 1 when written)
int chans_add(int z, int at, const chan_t *c);	// a new channel into zone z at position at (or the end)
int chans_append(int z, const chan_t *(*get)(int i), int n);	// 1.3: many at once onto the end of a (new) zone; how many went in
int chans_set(int z, int i, const chan_t *c);	// change a channel (every zone that holds it sees the change)
int chans_remove(int z, int i);		// take it out of the zone; the record is freed when no zone holds it
int chans_move(int z, int i, int to);		// reorder within the zone
int chans_new_zone(const char *name);		// a new empty zone, its number (-1 if full)
void chans_encode(const chan_t *c, uint8_t *r);	// 1.4.1: a channel as a 40-byte record (the PC reads any zone)
int chans_total(void);				// records in use
int chans_delete_zone(int z);			// 1.1.3: the zone and every channel only it held
int chans_remove_where(int z, int (*drop)(const chan_t *c));	// 1.3: every channel of the zone that drop() names; how many went (-1: a write failed)
int chans_rename_zone(int z, const char *name);
int chans_zone_flags(int z);			// 1.3: bit 0 = the zone is in channel mode
int chans_zone_set_flags(int z, int flags);
int chans_rxg(int n, char name[9], uint32_t *tg);	// 1.1.3: receive talk group list n (1..CH_RXG): its groups (tg may be 0), name
// 1.3: your own talk group names, in the unused end of the channel area (sectors 46-47): "WXTN", count (u16),
// record size (u16, 16), 8 spare; then records sorted by key: key (u32) = kind << 24 | number, name (12, zero padded)
#define CH_TGN_AT (46u * 4096u)
#define CH_TGN_AT2 (44u * 4096u)	// 1.7: the second copy of the names table, so a power cut mid-write keeps a list
#define CH_TGN_MAX 511
enum { TGN_DMR = 1, TGN_P25 = 2, TGN_NXDN = 3, TGN_DPMR = 4, TGN_YSF = 5 };	// 1.7: dPMR IDs, YSF / WIRES-X rooms
const char *chans_tg_name(int kind, uint32_t number);	// 0 if it has none
int chans_tg_names(void);				// how many names there are
uint32_t chans_tg_step(int kind, uint32_t from, int dir);	// 1.7: the next (dir 1) or previous named number of a kind, 0 none
int chans_tg_set(int kind, uint32_t number, const char *name);	// 1.7: a name written on the radio (new, or renamed); 0 failed / full
int chans_tg_del(int kind, uint32_t number);			// 1.7: a name taken off on the radio
uint32_t chans_tg_at(int kind, int i);				// 1.7: the i-th named number of a kind (number order), 0 none
int chans_tg_count(int kind);					// 1.7: how many names a kind has
int chans_rxg_set(int n, const char *name, const uint32_t *tg, int count);	// 1.7: a receive list written on the radio
