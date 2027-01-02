// SPDX-License-Identifier: GPL-3.0-or-later
// Placeholder for the TETRA traffic-slot channel decoder: no channel-code tables ship in Galena.
// Every slot is flagged bad, so the speech decoder stays silent and nothing plays.
#include "tetra_air.h"

void tetra_air_slot(const uint8_t in[54], int stolen, uint8_t out[274], uint8_t bfi[2],
		    tetra_air_work *w)
{
	(void)in;
	(void)stolen;
	(void)w;
	for (unsigned i = 0; i < 274; i++)
		out[i] = 0;
	bfi[0] = bfi[1] = 1;
}
