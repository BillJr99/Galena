// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: IARU regions (region.h). The ITU lines B and C that bound Region 2, drawn with straight pieces
// between their corner points (the real ones are great circles; Iceland, which a straight piece would cut, is set
// apart), and a cautious Region 3.
#include "region.h"

// the longitude (1e-5 degrees) of a straight piece from (la0, lo0) to (la1, lo1) at latitude la; degrees in, la in 1e-5
static int32_t piece(int32_t la, int la0, int lo0, int la1, int lo1)
{
	return (int32_t)(lo0 * 100000LL + (int64_t)(la - la0 * 100000) * (lo1 - lo0) / (la1 - la0));
}
// Line B, the east side of Region 2: 10 W down to 72 N, then to 40 N 50 W, then to 10 S 20 W, then 20 W
static int32_t line_b(int32_t la)
{
	if (la >= 7200000) return -1000000;
	if (la >= 4000000) return piece(la, 72, -10, 40, -50);
	if (la >= -1000000) return piece(la, 40, -50, -10, -20);
	return -2000000;
}
// Line C, its west side, in longitudes that keep going west past 180 (165 E is -195): the Bering Strait down to
// 65.5 N, then to 50 N 165 E, then to 10 N 170 W, then along 10 N to 120 W and south
static int32_t line_c(int32_t la)
{
	if (la >= 6550000) return -16900000;
	if (la >= 5000000) return (int32_t)(-16900000 + (int64_t)(6550000 - la) * -2600000 / 1550000);
	if (la >= 1000000) return piece(la, 50, -195, 10, -170);
	return -12000000;
}
int region_of(int32_t la, int32_t lo)
{
	int32_t w = lo > 0 ? lo - 36000000 : lo;		// west of Greenwich, all the way round
	if (la >= 6200000 && la <= 6800000 && lo >= -2600000 && lo <= -1200000) return 1;	// Iceland
	if (w >= line_c(la) && w < line_b(la)) return 2;
	if (lo <= 0) return w < line_c(la) && la < 5000000 ? 3 : 1;	// the Pacific west of line C; north of 50 N it is Russia
	if (lo >= 8000000 && la < 4000000) return 3;			// India eastwards, China, south-east Asia, Oceania
	if (lo >= 6000000 && la < 3500000) return 3;			// Pakistan, the Indian Ocean
	if (lo >= 13950000 && lo <= 14600000 && la < 4560000) return 3;	// the north of Japan
	return 1;
}
int region_ham(int region, uint32_t hz)
{
	if (hz >= 144000000u && hz <= (region == 2 || region == 3 ? 148000000u : 146000000u)) return 1;
	if (region == 2) return (hz >= 222000000u && hz <= 225000000u) || (hz >= 420000000u && hz <= 450000000u);
	return hz >= 430000000u && hz <= 440000000u;
}
