// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#include "sgp4.h"
#define MAXSATS 10
typedef struct { const char *name, *l1, *l2; uint32_t down, up; uint16_t tone; const char *note; } satdef_t;
extern int nsats;
#define NSATS nsats
typedef struct { int state; double rise_jd, max_jd, set_jd; double max_el; int16_t rise_az, max_az, set_az; } pass_t;
// one pass search, a look() at a time: 2-minute steps, then the rise and the set to a couple of seconds and the peak to 30 s
typedef struct { const sat_t *s; pass_t *p; double t, lo, hi, limit, best; int16_t az; int8_t phase, it, above, first; } psearch_t;
void pass_begin(psearch_t *q, const sat_t *s, pass_t *p, double from_jd);
int pass_step(psearch_t *q, double lat, double lon);	// 1: done (p->state 2 found, 3 none in a day)
int sats_age_days(int i, double jd_now);			// how old the orbit data of a satellite is
extern satdef_t satdefs[MAXSATS];
extern sat_t sats[MAXSATS];
extern pass_t passes[MAXSATS];
int sats_from_web(void);		// 1: the list came from the website (My radio > Satellites)
void sats_init(void);
void sats_step(double jd_now, double lat, double lon, int budget);	// pass search, budget look() calls
void sats_reset(void);
uint32_t doppler(uint32_t hz, double rate_kms, int uplink);
