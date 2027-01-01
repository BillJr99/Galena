// SPDX-License-Identifier: GPL-3.0-or-later
// The erasable-area list and its exact edges, including the N6 street map gap.
#include <stdio.h>
#include "../src/flash_area.h"

int main(void)
{
	const struct { uint32_t addr; int ok; } v[] = {
		{ 0x71FFFFu, 0 }, { 0x720000u, 1 }, { 0x747FFFu, 0 }, { 0x748000u, 1 },
		{ 0x7F7FFFu, 1 }, { 0x7F8000u, 0 }, { 0x800000u, 1 },
	};
	for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++)
		if (flash_area_ok(v[i].addr) != v[i].ok) {
			printf("FAIL flash area 0x%06X: got %d want %d\n", v[i].addr, flash_area_ok(v[i].addr), v[i].ok);
			return 1;
		}
	printf("all passed\n");
	return 0;
}
