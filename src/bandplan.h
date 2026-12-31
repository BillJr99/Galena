// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: what goes where in the 2 m and 70 cm amateur bands by the IARU band plan of the region (Region 1:
// VHF Handbook 10.03, February 2026; Region 2: its band plan of 2016; Region 3: R3-004 rev. 2, 2019), as a note on the
// screen. The radio's own kinds of transmission.
// Ported to Galena from WaveX v1.7 (e57b8ac), M16 slice S5f.
#pragma once
#include <stdint.h>
enum { BP_FM = 1, BP_DV = 2, BP_DATA = 4, BP_TONE = 8 };	// FM voice, digital voice, data (APRS), FM tones (CW beacon, fox)
// A note, not a refusal: where the band plan says this kind does not go, two lines, the segment and what it is not
// for ("CW / SSB / beacons segment\nNot for FM voice in Region 1"); 0 when it goes there or the frequency is outside
// the plan. Nothing is stopped by it: in the United States the IARU band plan is a voluntary guideline, not a legal requirement
#define BANDPLAN_NOTE_MAX 96	// a two-line note plus the NUL; every copy of a note is cut here
void bandplan_note_join(char *dst, const char *l1, const char *l2, int region);	// join the two lines, cut and terminated (tests)
const char *bandplan_note(int region, uint32_t hz, int kind, int wide);
