// SPDX-License-Identifier: GPL-3.0-or-later
// The IARU band-plan note (src/bandplan.c): a frequency maps to the right region's segment and the right kind mask,
// a narrowband segment refuses a wide FM signal, and a frequency outside the plan or a bad region gives no note.
//   cc -Isrc -o t tests/bandplan_test.c src/bandplan.c && ./t
#include <stdio.h>
#include <string.h>
#include "bandplan.h"
static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static const char *note(int region, uint32_t hz, int kind, int wide)
{
	static const char *n;
	n = bandplan_note(region, hz, kind, wide);
	return n ? n : "";
}

int main(void)
{
	// Region 2 (the Americas, a US frequency): 146.520 is the FM simplex channel and wide FM fits (no width limit).
	CHECK(bandplan_note(2, 146520000, BP_FM, 1) == 0, "146.520 wide FM: no note");
	// 144.390 is the APRS data segment: FM voice is not for it, and the note names the segment.
	const char *n = note(2, 144390000, BP_FM, 0);
	CHECK(strstr(n, "Data segment (APRS 144.390)"), "144.390 FM names the segment: '%s'", n);
	CHECK(strstr(n, "Not for FM voice in Region 2"), "144.390 FM: '%s'", n);
	// data there is fine; a tone is not.
	CHECK(bandplan_note(2, 144390000, BP_DATA, 0) == 0, "144.390 data: no note");
	CHECK(strstr(note(2, 144390000, BP_TONE, 0), "Not for FM tones in Region 2"), "144.390 tone");
	// 145.200 is a repeater output (voice), wide FM fits.
	CHECK(bandplan_note(2, 145200000, BP_FM, 1) == 0, "145.200 wide FM: no note");

	// Region 1: 144.100 is CW / SSB / beacons, so no FM voice, data or tone.
	CHECK(strstr(note(1, 144100000, BP_FM, 0), "Not for FM voice in Region 1"), "144.100 R1 FM");
	CHECK(strstr(note(1, 144100000, BP_DATA, 0), "Not a data frequency in Region 1"), "144.100 R1 data");
	// 145.000 is a 12 kHz repeater input: wide FM draws the width note.
	n = note(1, 145000000, BP_FM, 1);
	CHECK(strstr(n, "FM wide (25 kHz)"), "145.000 R1 wide: '%s'", n);
	CHECK(strstr(n, "12 kHz channels here in Region 1"), "145.000 R1 width: '%s'", n);
	// narrow FM there is fine.
	CHECK(bandplan_note(1, 145000000, BP_FM, 0) == 0, "145.000 R1 narrow: no note");

	// Region 3: 144.010 is the narrowband digimode slice, FM is not for it.
	CHECK(strstr(note(3, 144010000, BP_FM, 0), "Not for FM voice in Region 3"), "144.010 R3 FM");
	// 144.390 is inside Region 3's all-mode segment.
	CHECK(bandplan_note(3, 144390000, BP_FM, 0) == 0, "144.390 R3: no note");

	// Outside every plan, and a region the table does not know: no note.
	CHECK(bandplan_note(2, 100000000, BP_FM, 0) == 0, "100 MHz: no note");
	CHECK(bandplan_note(0, 146520000, BP_FM, 0) == 0, "region 0: no note");
	CHECK(bandplan_note(4, 146520000, BP_FM, 0) == 0, "region 4: no note");

	// A note one byte too long is cut and terminated: 60 + 1 + 34 + 1 + 1 would be 97.
	{
		char l1[61], l2[35], dst[BANDPLAN_NOTE_MAX];
		memset(l1, 'A', 60); l1[60] = 0;
		memset(l2, 'B', 34); l2[34] = 0;
		bandplan_note_join(dst, l1, l2, 2);
		CHECK(strlen(dst) == BANDPLAN_NOTE_MAX - 1, "one byte too long is cut: %u", (unsigned)strlen(dst));
		CHECK(dst[BANDPLAN_NOTE_MAX - 1] == 0, "the cut note is terminated");
		CHECK(memcmp(dst, l1, 60) == 0 && dst[60] == '\n', "the first line survives the cut");
		CHECK(memcmp(dst + 61, l2, 33) == 0 && dst[93] == 'B' && dst[94] == '2', "the cut keeps the head, not the tail");
	}
	// An exact fit keeps every byte: 60 + 1 + 33 + 1 + 1 is 96.
	{
		char l1[61], l2[34], dst[BANDPLAN_NOTE_MAX];
		memset(l1, 'A', 60); l1[60] = 0;
		memset(l2, 'B', 33); l2[33] = 0;
		bandplan_note_join(dst, l1, l2, 2);
		CHECK(strlen(dst) == BANDPLAN_NOTE_MAX - 1, "an exact fit keeps every byte");
		CHECK(memcmp(dst + 61, l2, 33) == 0 && dst[94] == '2' && dst[95] == 0, "the digit and the NUL end an exact fit");
	}

	printf("%d checks, %s\n", checks, fails ? "FAILED" : "all passed");
	return fails != 0;
}
