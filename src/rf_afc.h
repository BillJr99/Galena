// SPDX-License-Identifier: GPL-3.0-or-later
// The FD6818's frequency control (AFC) word, register 0x73, in each receive mode.
// Intent and the A-section words taken from RadioFoundry #1958 (commit 7cdaf075cc, "DM-32UV: FD6818 AFC off in FM
// receive", MIT, The RadioFoundry Authors): with the AFC on in FM receive, a carrier with CTCSS makes the AFC follow
// the tone in steps (about 2 s after a receiver restart), which puts lines at the tone's harmonics on the audio, and
// later it walks to a limit and loses the carrier. Bit 4 turns it off. FM receive has it off; DMR, AM and SSB keep it
// on, as before.
// Ported from RadioFoundry drivers/rf/fd6818/fd6818.c (MIT, The RadioFoundry Authors).
// Galena changes: Copyright the Galena contributors, SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#define AFC_OFF_BIT	0x0010		// 0x73 bit 4: the AFC off
#define A_AFC_ON	0x4682		// the classic section's power-on word; single-sourced from the pinned upstream commit, checked by the bench steps in docs/BENCH-TESTS.md
#define A_AFC_OFF	(A_AFC_ON | AFC_OFF_BIT)
#define B_AFC_ON	0x6681		// the newer section's power-on word (the stock firmware's)
#define B_AFC_OFF	(B_AFC_ON | AFC_OFF_BIT)
