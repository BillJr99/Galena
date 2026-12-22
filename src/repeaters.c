// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: built-in repeater list (empty in the public build).
#include "repeaters.h"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"	// the demo table leaves the newer channel fields at 0
// The public build has none built in: each owner loads the
// repeaters for their own area from the website (wavexradio.com/dm32/repeaters). The web emulator gets a made-up list.
#if defined(WASM)
const rpt_t rpt[] = {		// made-up callsigns around New York, for the demo only
	{ { "N0DEMO Midtown", 146940000, 146340000, 1000, 1000, 0, 1, 0, 1, 1, 0 }, 4075500, -7398400 },
	{ { "W2DEMO Bronx", 147060000, 147660000, 1148, 1148, 0, 1, 0, 1, 1, 0 }, 4084400, -7386500 },
	{ { "K2DEMO Brooklyn", 443200000, 448200000, 1273, 1273, 0, 1, 0, 1, 1, 0 }, 4067800, -7394400 },
	{ { "N2DEMO Queens", 145330000, 144730000, 1365, 1365, 0, 1, 0, 1, 1, 0 }, 4072800, -7379400 },
	{ { "W2TEST Jersey C", 442050000, 447050000, 1413, 1413, 0, 1, 0, 1, 1, 0 }, 4072800, -7407800 },
	{ { "K2TEST Yonkers", 147270000, 147870000, 1514, 1514, 0, 1, 0, 1, 1, 0 }, 4093100, -7389900 },
	{ { "N2TEST Newark", 146790000, 146190000, 1035, 1035, 0, 1, 0, 1, 1, 0 }, 4073600, -7417200 },
	{ { "W2SAMP Staten I", 444350000, 449350000, 1567, 1567, 0, 1, 0, 1, 1, 0 }, 4057900, -7415000 },
};
#endif
#if defined(WASM)
const int nrpt = (int)(sizeof rpt / sizeof rpt[0]);
#else
const rpt_t rpt[1];
const int nrpt = 0;
#endif
