#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# multimon-ng "-a FLEX --flex-no-ts" output (stdin) -> "capcode|text" lines (stdout), as tests/flex_test.c reads them:
# an F fragment and the C that follows it for the same capcode are one message; a group call gives its first member.
import sys
pend = {}
for l in sys.stdin:
    if not l.startswith('FLEX|'): continue
    p = l.rstrip('\n').split('|', 5)
    if len(p) < 6 or p[4] != 'ALN': continue
    k = p[1].split('/')[2]; caps = [int(c) for c in p[3].split()]
    cap = caps[1] if len(caps) > 1 and caps[0] >= 2029568 else caps[0]
    if k == 'F': pend[cap] = p[5]; continue
    t = (pend.pop(cap, '<...>') if k == 'C' else '') + p[5]
    print('%09d|%s' % (cap, t))
