// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 1.7.1: the channel knob's two contacts (A, B) as a quadrature decoder. Until now every change of B was a
// step, its way told by A: a bounce of B (B there and back while A stays) gave a step and one back, and a change of A
// missed in a slow pass gave a step the wrong way. Here each change of one contact counts +1 or -1 by the other one's
// state, and a step comes with a change of B only once A has gone the same way first: a bounce cancels out (B there
// and back is +1 -1), and two contacts changed at once (a pass too slow) go on the way the knob was going. A step still comes where it
// did (on B), one a click
#pragma once
// The knob rests where both contacts read the same (00 or 11); a click is two changes. Counted from rest to rest,
// so the first click after turning back counts too (it was lost going up: up then down was fine, down then up not)
typedef struct { signed char a, b, acc, last; } knob_t;	// a < 0: not read yet; last: the way of the last single change
static inline void knob_init(knob_t *k) { k->a = k->b = -1; k->acc = 0; k->last = 0; }
// a, b: the contacts now (0 / 1). Returns +1 or -1 for a step, 0 for none
static inline int knob_feed(knob_t *k, int a, int b)
{
	if (k->a < 0) { k->a = (signed char)a; k->b = (signed char)b; return 0; }
	if (a == k->a && b == k->b) return 0;
	int d;
	if (a != k->a && b != k->b) d = 2 * k->last;	// both at once (a pass too slow): two changes the way it was going
	else { d = (b != k->b) == (a == b) ? -1 : 1; k->last = (signed char)d; }	// (B into rest or A out of it: down)
	k->a = (signed char)a; k->b = (signed char)b;
	k->acc = (signed char)(k->acc + d);
	if (a != b) return 0;				// between rests
	int s = k->acc >= 2 ? 1 : k->acc <= -2 ? -1 : 0;	// at rest: a whole click this way, or a bounce / half turn back (0)
	k->acc = 0;
	return s;
}
