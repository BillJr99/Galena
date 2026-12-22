#!/usr/bin/env python3
# Copyright (C) 2026 Manuel - EA7JRS. SPDX-License-Identifier: GPL-3.0-or-later
# The Golay (23,12) syndrome table for p25.c: for each 11-bit syndrome, the error pattern of weight 3 or less that
# gives it (the code is perfect: 1 + 23 + 253 + 1771 = 2048, one pattern for every syndrome). Writes src/golay23_tab.h
from itertools import combinations
def par23(d):
    r = (d & 0xFFF) << 11
    for b in range(22, 10, -1):
        if r & (1 << b): r ^= 0xC75 << (b - 11)
    return r & 0x7FF
tab = [None] * 2048
for w in range(4):
    for bits in combinations(range(23), w):
        e = 0
        for b in bits: e |= 1 << b
        s = (e & 0x7FF) ^ par23(e >> 11)
        assert tab[s] is None
        tab[s] = e
assert all(t is not None for t in tab)
with open('src/golay23_tab.h', 'w') as f:
    f.write('// Copyright (C) 2026 Manuel - EA7JRS. SPDX-License-Identifier: GPL-3.0-or-later\n')
    f.write('// Golay (23,12): the error pattern (weight <= 3) of each syndrome. Made by tools/gen_golay23.py\n#pragma once\n#include <stdint.h>\n')
    f.write('static const uint32_t golay23_err[2048] = {\n')
    for i in range(0, 2048, 8):
        f.write('\t' + ', '.join('0x%06X' % t for t in tab[i:i + 8]) + ',\n')
    f.write('};\n')
