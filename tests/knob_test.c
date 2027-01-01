// SPDX-License-Identifier: GPL-3.0-or-later
// The channel knob's quadrature decoder (src/knob.h): a click is two contact changes from rest to rest, a bounce
// cancels out, a pass too slow for both contacts still counts the way it was going, and the first click the other
// way counts (it was lost before).
#include <stdio.h>
#include "knob.h"
static int fails, n;
static void step(knob_t *k, int a, int b, int want)
{
	int got = knob_feed(k, a, b);
	n++; printf("%s knob(%d,%d) = %d (want %d)\n", got == want ? "ok  " : "FAIL", a, b, got, want);
	if (got != want) fails++;
}
int main(void)
{
	knob_t k; knob_init(&k);
	step(&k, 0, 0, 0);		// the first reading only sets the rest position
	step(&k, 0, 1, 0);		// half a click clockwise
	step(&k, 1, 1, 1);		// the click: one step
	step(&k, 1, 0, 0);		// half a click more
	step(&k, 0, 0, 1);		// another step
	step(&k, 0, 1, 0);		// a bounce: B out and back while A stays
	step(&k, 0, 0, 0);		// cancelled, no step
	step(&k, 1, 0, 0);		// the first click the other way, half
	step(&k, 1, 1, -1);		// counts: one step back
	step(&k, 0, 1, 0);		// and on
	step(&k, 0, 0, -1);
	step(&k, 1, 1, -1);		// a pass too slow for both contacts: the way it was going
	printf("knob_test: %d checks, %d failed\n", n, fails);
	return fails != 0;
}
