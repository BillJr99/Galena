// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: MOTOTRBO Connect Plus (Con+) control-channel CSBK layouts, receive only.
// The offsets are the two-source facts recorded in conplus.h; nothing here keys a transmitter.
#include "conplus.h"

int conplus_parse_grant(const uint8_t *b, conplus_grant_t *g)
{
	g->src = ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 8) | b[4];
	g->grp = ((uint32_t)b[5] << 16) | ((uint32_t)b[6] << 8) | b[7];
	g->lcn = (uint8_t)(b[8] >> 4);
	g->ts = (uint8_t)((b[8] >> 3) & 1);
	g->opt = b[9];					// DSD-FME: 2 = group, 3 = private (single source)
	return 1;
}

int conplus_parse_neighbour(const uint8_t *b, conplus_neighbour_t *nb)
{
	for (int i = 0; i < 5; i++) nb->nb[i] = (uint8_t)(b[2 + i] & 0x3F);
	return 1;
}
