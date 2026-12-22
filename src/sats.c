// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: FM satellites. Orbit data: AMSAT's current elements, 5 December 2026 (nasabare.txt). Elements age:
// passes stay good to a minute or so for a few weeks; new ones come with each WaveX build (later: from the website).
#include "sats.h"
#include "fmath.h"
#include "flash.h"
#include "mini.h"

#define NBUILT 8
static const satdef_t builtin[NBUILT] = {
	{ "ISS", "1 25544U 98067A   26339.00491399  .00008056  00000-0  15037-3 0  9996",
		 "2 25544  51.6302 174.7198 0007324  96.2338 263.9486 15.49722988598233", 145800000, 145800000, 0, "Voice / SSTV" },
	{ "ISS rptr", "1 25544U 98067A   26339.00491399  .00008056  00000-0  15037-3 0  9996",
		 "2 25544  51.6302 174.7198 0007324  96.2338 263.9486 15.49722988598233", 437800000, 145990000, 670, "Cross-band FM" },
	{ "SO-50", "1 27607U 02058C   26338.94303169  .00001003  00000-0  13563-3 0  9999",
		 "2 27607  64.5525 320.5445 0066259 230.7916 128.7296 14.83382634289781", 436795000, 145850000, 670, "74.4 Hz arms it" },
	{ "PO-101", "1 43678U 18084H   26339.25948186  .00002101  00000-0  16954-3 0  9997",
		 "2 43678  98.1189 183.0023 0011252 330.4461  29.6125 15.01011202441877", 145900000, 437500000, 1413, "Scheduled" },
	{ "AO-91", "1 43017U 17073E   26339.07183263  .00007280  00000-0  30019-3 0  9999",
		 "2 43017  97.4435 202.7955 0145667  97.1336 264.6484 15.15085647491243", 145960000, 435250000, 670, "In sunlight" },
	{ "AO-123", "1 61781U 24199AY  26339.27878581  .00011946  00000-0  31959-3 0  9998",
		 "2 61781  97.2728 206.4013 0014707  56.9299 303.3357 15.38085779160201", 435400000, 145850000, 670, "FM repeater" },
	{ "AO-27", "1 22825U 93061C   26339.17126561  .00000070  00000-0  43631-4 0  9998",
		 "2 22825  98.6694  46.3441 0007645 324.6885  35.3791 14.30979064731454", 436795000, 145850000, 0, "When on" },
	{ "LilacSat-2", "1 40908U 15049K   26339.27350713  .00026516  00000-0  36450-3 0  9992",
		 "2 40908  97.4429  23.0897 0005729   1.5262 358.6009 15.57259087622321", 437200000, 144350000, 0, "FM repeater" },
};
satdef_t satdefs[MAXSATS];
sat_t sats[MAXSATS];
pass_t passes[MAXSATS];
int nsats;
static int web;
static int s_cur, s_busy;		// the pass search of sats_step
static psearch_t s_q;
int sats_from_web(void) { return web; }
// The website's list (FLASH_TLE): "WXTL", count (u16), record size 176 at byte 8, records from byte 16. A record: name 0-15,
// TLE line 1 16-85, line 2 86-155, down 156, up 160 (u32 Hz), tone 164 (u16, 0.1 Hz), note 166-175. Lines are parsed, then dropped.
static char names[MAXSATS][16], notes[MAXSATS][12];
void sats_init(void)
{
	uint8_t h[12]; static uint8_t r[176];
	const char *l1 = (const char *)r + 16, *l2 = (const char *)r + 86;	// (the lines are read by column: no copies)
	nsats = 0; web = 0; s_busy = 0;
	if (flash_read(FLASH_TLE, h, sizeof h) && !memcmp(h, "WXTL", 4) && h[8] == 176) {
		int n = h[4] | h[5] << 8; if (n > MAXSATS) n = MAXSATS;
		for (int i = 0; i < n; i++) {
			if (!flash_read(FLASH_TLE + 16 + 176u * (uint32_t)i, r, sizeof r)) break;
			memcpy(names[nsats], r, 15); names[nsats][15] = 0;
			memcpy(notes[nsats], r + 166, 10); notes[nsats][10] = 0;
			satdef_t *d = &satdefs[nsats];
			d->name = names[nsats]; d->note = notes[nsats]; d->l1 = d->l2 = 0;
			d->down = (uint32_t)(r[156] | r[157] << 8 | r[158] << 16) | (uint32_t)r[159] << 24;
			d->up = (uint32_t)(r[160] | r[161] << 8 | r[162] << 16) | (uint32_t)r[163] << 24;
			d->tone = (uint16_t)(r[164] | r[165] << 8);
			if (l1[0] != '1' || l2[0] != '2' || !sgp4_init(&sats[nsats], l1, l2)) continue;
			passes[nsats].state = 0; nsats++;
		}
		web = nsats > 0;
	}
	if (!nsats) for (int i = 0; i < NBUILT; i++) { satdefs[i] = builtin[i]; sgp4_init(&sats[i], builtin[i].l1, builtin[i].l2); passes[i].state = 0; nsats++; }
}

// Next pass search, a little at a time: 2-minute steps forward (up to a day), then the rise and the set by halving
// (to 2 s) and the peak every 30 s around the best step. state 0 = start, 1 = searching, 2 = found, 3 = none in a day
#define PSTEP (2.0 / 1440.0)
static int16_t az_of(const look_t *L) { int a = (int)(L->az + 0.5); return (int16_t)(a >= 360 ? a - 360 : a < 0 ? a + 360 : a); }
void pass_begin(psearch_t *q, const sat_t *s, pass_t *p, double from_jd)
{
	q->s = s; q->p = p; q->t = from_jd; q->limit = from_jd + 1.0; q->phase = 0; q->above = 0; q->first = 1;
	p->state = 1; p->rise_jd = 0;
}
int pass_step(psearch_t *q, double lat, double lon)
{
	pass_t *p = q->p;
	look_t L;
	if (q->phase == 0) {
		look(q->s, q->t, lat, lon, 0.05, &L);
		if (L.el > 0) {
			if (!q->above) {
				q->above = 1; q->best = -90; p->rise_jd = q->t; p->rise_az = az_of(&L);
				q->lo = q->first ? q->t : q->t - PSTEP;		// (first: already up, the rise is now)
			}
			if (L.el > q->best) { q->best = L.el; p->max_el = L.el; p->max_jd = q->t; p->max_az = az_of(&L); }
			q->az = az_of(&L);
		} else if (q->above) {
			p->set_jd = q->t; p->set_az = q->az;
			q->hi = p->rise_jd; q->phase = 1; q->it = 0;
			if (q->lo == q->hi) { q->phase = 2; q->lo = p->set_jd - PSTEP; q->hi = p->set_jd; }
			q->first = 0;
			return 0;
		}
		q->first = 0;
		q->t += PSTEP;
		if (!q->above && q->t > q->limit) { p->state = 3; return 1; }
		return 0;
	}
	if (q->phase == 1 || q->phase == 2) {		// lo .. hi holds the horizon crossing
		double mid = (q->lo + q->hi) / 2;
		look(q->s, mid, lat, lon, 0.05, &L);
		int up = L.el > 0;
		if (q->phase == 1) { if (up) { q->hi = mid; p->rise_az = az_of(&L); } else q->lo = mid; }
		else { if (up) { q->lo = mid; p->set_az = az_of(&L); } else q->hi = mid; }
		if (++q->it < 6) return 0;
		if (q->phase == 1) { p->rise_jd = q->hi; q->phase = 2; q->it = 0; q->lo = p->set_jd - PSTEP; q->hi = p->set_jd; return 0; }
		p->set_jd = q->lo; q->phase = 3; q->it = 0; q->t = p->max_jd;
		return 0;
	}
	// the peak: 30 s apart, from a step before the best one to a step after it
	static const int8_t off[6] = { -3, -2, -1, 1, 2, 3 };
	double t = q->t + off[q->it] * (PSTEP / 4);
	if (t > p->rise_jd && t < p->set_jd) {
		look(q->s, t, lat, lon, 0.05, &L);
		if (L.el > p->max_el) { p->max_el = L.el; p->max_jd = t; p->max_az = az_of(&L); }
	}
	if (++q->it < 6) return 0;
	p->state = 2;
	return 1;
}
void sats_step(double jd_now, double lat, double lon, int budget)
{
	while (budget-- > 0 && NSATS) {
		if (s_cur >= NSATS) { s_cur = 0; s_busy = 0; }
		pass_t *p = &passes[s_cur];
		if (!s_busy) {
			if (p->state == 2 && p->set_jd > jd_now) { s_cur = (s_cur + 1) % NSATS; continue; }
			pass_begin(&s_q, &sats[s_cur], p, jd_now); s_busy = 1;
		}
		if (pass_step(&s_q, lat, lon)) { s_busy = 0; s_cur = (s_cur + 1) % NSATS; }
	}
}
int sats_age_days(int i, double jd_now)
{
	double d = jd_now - sats[i].epoch_jd;
	return d < 0 ? 0 : d > 9999 ? 9999 : (int)d;
}
void sats_reset(void) { for (int i = 0; i < NSATS; i++) passes[i].state = 0; s_busy = 0; }

uint32_t doppler(uint32_t hz, double rate_kms, int uplink)	// what to tune: down = f(1 - v/c), up = f(1 + v/c)
{
	double k = rate_kms / 299792.458;
	return (uint32_t)((double)hz * (uplink ? 1 + k : 1 - k) + 0.5);
}
