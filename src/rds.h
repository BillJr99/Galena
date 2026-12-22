// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: RDS (RBDS in the US) groups into the station's name, radio text and PI code. The RDA5807 (bcast.c)
// hands over each group it decodes; kept apart from the chip so the PC tests can feed it groups (tests/rds_test.c).
#pragma once
#include <stdint.h>

void rds_reset(void);			// a new station
// One group as the RDA5807 gives it: blk its register 0x0B (BLERA bits 3-2, BLERB bits 1-0, block E bit 4), then
// blocks A to D. 1 if something shown changed
int rds_group(uint16_t blk, uint16_t A, uint16_t B, uint16_t C, uint16_t D);
const char *rds_name(void);		// the name to show, "" none yet
const char *rds_text(void);		// the radio text (up to 64 characters), "" none
uint16_t rds_pi(void);			// the PI code, 0 until known
const char *rds_call(void);		// the US call letters from the PI code, "" until known (or not a K / W code)
void rds_counts(uint16_t *groups, uint16_t *clean);	// groups heard since the tune, and those with a usable block B
