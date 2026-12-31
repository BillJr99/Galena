// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the DMR ID database (RadioID's user list, put in by the PC page): callsign and name by DMR ID
#pragma once
#include <stdint.h>
uint32_t iddb_count(void);			// entries, 0 if none loaded
void iddb_reset(void);			// after an upload: read the header again
int iddb_find(uint32_t id, char call[8], char name[16]);	// 1 if found (call and name filled)
int iddb_mdc_find(uint16_t unit, char label[8]);
int iddb_mdc_name(uint16_t unit, char label[8]);	// 1 with the cached name; 0 when the caller shows hex
