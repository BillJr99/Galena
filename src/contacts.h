// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: your own DMR contacts (a name, a DMR ID or talk group, group or private call), made on the radio.
// Up to 255, kept in two flash sectors (flash.h FLASH_CONTACTS, FLASH_CONTACTS2) used in turn, as aprs.c does for its
// messages: a sector is erased and rewritten, so the other one keeps the last good list if the power goes. The first
// sector is WaveX's own single-sector layout, so a list WaveX wrote still loads.
// A sector: "WXCT", count (u16), record size (u16, 16), flags (byte 8: bit 0 = the built-in talk groups were put in),
// seq (u32 at 9), check (u16 at 13), spare; then the records sorted by name: ID (u24, little-endian), flags (bit 0:
// private call), name (12, zero padded). Read from the flash when needed: no RAM but the count and a one-entry cache.
#pragma once
#include <stdint.h>

#define CT_MAX 255		// two sectors hold 16 + 255 x 16 = 4096 bytes
#define CT_NAME 12
#define CT_ID_MAX 16777215u	// DMR addresses are 24 bits
typedef struct { uint32_t id; uint8_t priv; char name[CT_NAME + 1]; } contact_t;

int contacts_count(void);
int contacts_get(int i, contact_t *c);			// 1 when read
int contacts_put(int i, const contact_t *c);		// i < 0: a new one. Its place in the sorted list, -1 if not written
int contacts_del(int i);				// 1 when done
int contacts_find(uint32_t id, contact_t *c);		// its place, -1 if none
void contacts_reload(void);
typedef struct { uint32_t id; const char *name; } ct_default_t;
int contacts_seed(const ct_default_t *d, int n);	// the first time only: these talk groups added as contacts; 1 if written
