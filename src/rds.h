// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: RDS (RBDS in the US) groups into the station's name, radio text and PI code. The RDA5807 (bcast.c)
// hands over each group it decodes; kept apart from the chip so the PC tests can feed it groups (tests/rds_test.c).
#pragma once
#include <stdint.h>

#define RDS_NAF 25			// EA7JRS: alternative frequencies kept
#define RDS_NON 4			// EA7JRS: other networks (EON) kept
typedef struct { uint16_t pi; char ps[8]; uint8_t have, af, tn, mapped, pty, ta; } rds_on_t;	// an other network: its PI, name, AF / mapped frequency codes, PTY, TA

void rds_reset(void);			// a new station
// One group as the RDA5807 gives it: blk its register 0x0B (BLERA bits 3-2, BLERB bits 1-0, block E bit 4), then
// blocks A to D. 1 if something shown changed
int rds_group(uint16_t blk, uint16_t A, uint16_t B, uint16_t C, uint16_t D);
const char *rds_name(void);		// the name to show, "" none yet
const char *rds_text(void);		// the radio text (up to 64 characters), "" none
uint16_t rds_pi(void);			// the PI code, 0 until known
const char *rds_call(void);		// the US call letters from the PI code, "" until known (or not a K / W code)
void rds_counts(uint16_t *groups, uint16_t *clean);	// groups heard since the tune, and those with a usable block B
// EA7JRS (Copyright (C) 2026 Manuel - EA7JRS): the rest of RDS
void rds_retuned(void);			// an AF of the same station tried: its name and lists stay
uint16_t rds_pi_now(void);		// the PI read clean since then (0 none yet)
int rds_pty(void);			// the programme type 0-31, -1 not known yet
int rds_tp(void);			// the station carries traffic news
int rds_ta(void);			// a traffic announcement is on now
int rds_af(uint32_t *khz, int max);	// the alternative frequencies (kHz), how many
int rds_ct(int *y, int *mo, int *d, int *h, int *mi, int *off_halfh);	// 1 once per clock time taken (UTC, offset in half hours)
int rds_rtplus(int type, char *out, int max);	// RT+: 1 title, 4 artist, 2 album; 1 if out holds it
const rds_on_t *rds_on(int i);		// the other network i with its whole name, else 0
int rds_on_traffic(void);		// which other network's traffic just came on, -1 none
