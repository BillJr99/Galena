// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: voice frame repeat and mute (conceal.h). The rules are the P25 vocoder standard's (TIA-102.BABA):
//  full rate (IMBE): repeat if e0 >= 2 or eT >= 10 + 40 eR; eR = 0.95 eR + 0.000365 eT; mute while eR > 0.0875
// and mute after three repeats in a row until a good frame comes.
#include "conceal.h"
#include "mini.h"

void conceal_reset(conceal_t *c) { memset(c, 0, sizeof *c); }

static int decide(conceal_t *c, int bad, uint32_t mute_at, void *frame, int size)
{
	if (bad || c->rate > mute_at) {
		if (!bad) {			// a clean frame while the rate is still high: kept, but quiet
			memcpy(c->last, frame, (size_t)size); c->have = 1; c->reps = 0;
			c->mutes++;
			return CONCEAL_MUTE;
		}
		if (c->have && c->reps < 3 && c->rate <= mute_at) {
			c->reps++; c->repeats++;
			memcpy(frame, c->last, (size_t)size);
			return CONCEAL_REPEAT;
		}
		c->mutes++;
		return CONCEAL_MUTE;
	}
	memcpy(c->last, frame, (size_t)size); c->have = 1; c->reps = 0;
	return CONCEAL_PLAY;
}

int conceal_imbe(conceal_t *c, int16_t fv[8], int e0, int et)
{
	if (et < 0) et = 0;
	c->rate = (uint32_t)(((uint64_t)c->rate * 62259u) >> 16) + 24u * (uint32_t)et;	// 0.95, 0.000365 (Q16)
	int bad = e0 >= 2 || ((uint32_t)et << 16) >= 10u * 65536u + 40u * c->rate;
	return decide(c, bad, 5734u, fv, 16);		// 0.0875
}

#ifdef VOICE_AMBE
#include "conceal_voice.inc"	// the half-rate rule (the voice folder: digivoice.h)
#endif
