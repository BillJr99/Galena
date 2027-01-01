// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: everything kept across power-off, in one block in the data flash
#pragma once
#include <stdint.h>

#define NMEM 64
typedef struct {
	char name[12];
	uint32_t rx, tx;
	uint16_t rx_tone, tx_tone;	// 0 none; CTCSS 0.1 Hz (1..3000); DCS: 0x8000 | octal code (0x4000 inverted)
	uint8_t wide, used;
} mem_t;

typedef struct {
	uint32_t magic;
	uint8_t v[24];			// the Settings rows' values (ui.c SET_*)
	uint8_t vfo, zone, idx, b_idx;
	uint32_t vfo_hz, fm_khz;
	mem_t mem[NMEM];		// your own channels (the Memories zone)
	char call[10];			// your callsign (APRS)
	uint8_t ssid, beacon;		// APRS SSID, beacon interval index
	uint32_t dmr_id;		// your DMR ID
	int32_t last_lat, last_lon;	// the last GPS fix (1e-5 degrees), 0x7FFFFFFF none yet
	// layout 5
	uint16_t nxdn_id, nxdn_tg;	// NXDN: your unit ID, the group you call (0: defaults)
	uint8_t nxdn_ran;
	uint8_t x[255];			// later settings: reserved, zero = default ([60..63]: the SSTV app's frequency, ui.c)
	uint32_t check;
} saved_t;

extern saved_t saved;
extern int settings_pc_session;		// a PC settings session is open: hold settings_flush
extern int settings_pc_write;		// the session is writing the live block: no key-up, no beacon/scan/dual
void settings_load(void);		// from flash, or the defaults
void settings_dirty(void);		// something changed: saved a few seconds later
void settings_tick(uint32_t ms);
void settings_flush(void);		// now (power off)
#ifdef WASM
int settings_block_ok(const saved_t *s);	// the magic and check settings_load accepts
#endif
void settings_seal(void);			// rewrite the check over the live block
int settings_state(uint32_t *count);	// -1 nothing saved since power-on, 1 the last save read back right, 0 it didn't; count: good saves
