#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Manuel - EA7JRS
# ARS, the automatic repeater shift, on the PC (needs build/sim): a frequency typed in the VFO takes the usual split of
# the band plan of its region. "offs" prints the Offset row as its index: 0 Off, 1 +600k, 2 -600k, 3 +5M, 6 -7.6M,
# 4 -5M, 7 +1.6M. Up / Down on the VFO: ARS follows. SIM_POKE: v4 the Offset row, x198 ARS (the automatic repeater shift), x156 the Region row (0 Auto, 1-3).
sim=${SIM:-build/sim}; fails=0
run() { SIM_FLASH=/nonexistent SIM_POKE="v0=0,x198=1,x156=$1" $sim "vfo:145000000 $2 # t:300 offs" build/autooffs_test.rgb565 | tr -d '\n'; }
raw() { SIM_FLASH=/nonexistent SIM_POKE="v0=0,x198=1,$1" $sim "$2" build/autooffs_test.rgb565 | tr -d '\n'; }
check() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
check "Region 1, 145.650: -600 kHz"           "$(run 1 '1 4 5 6 5 0')"   "2|"
check "Region 1, 145.7875: -600 kHz"          "$(run 1 '1 4 5 7 8 7 5')" "2|"
check "Region 1, 145.500 (simplex): none"     "$(run 1 '1 4 5 5 0 0')"   "0|"
check "Region 1, 438.800: -7.6 MHz"           "$(run 1 '4 3 8 8 0 0')"   "6|"
check "Region 1, 430.200: +1.6 MHz"           "$(run 1 '4 3 0 2 0 0')"   "7|"
check "Region 1, 433.500 (simplex): none"     "$(run 1 '4 3 3 5 0 0')"   "0|"
check "Region 1, 147.000 (not a repeater): none" "$(run 1 '1 4 7 0 0 0')" "0|"
check "Region 2, 146.940: -600 kHz"           "$(run 2 '1 4 6 9 4 0')"   "2|"
check "Region 2, 147.120: +600 kHz"           "$(run 2 '1 4 7 1 2 0')"   "1|"
check "Region 2, 443.000: +5 MHz"             "$(run 2 '4 4 3 0 0 0')"   "3|"
check "Region 2, 145.650: none"               "$(run 2 '1 4 5 6 5 0')"   "0|"
check "Region 2, 448.500: -5 MHz"             "$(run 2 '4 4 8 5 0 0')"   "4|"
check "Region 3, 146.940: -600 kHz"           "$(run 3 '1 4 6 9 4 0')"   "2|"
check "Region 3, 145.300 (US only): none"     "$(run 3 '1 4 5 3 0 0')"   "0|"
check "Region 3, 439.500 (70 cm differs): none" "$(run 3 '4 3 9 5 0 0')" "0|"
check "Up / Down: out of the repeater range and back" "$(raw x156=1 'vfo:145000000 1 4 5 6 0 0 # t:300 offs down t:300 offs up t:300 offs')" "2|0|2|"
check "Up / Down: into the range from below"   "$(raw x156=1 'vfo:145597500 offs up t:300 offs')" "0|2|"
check "Up / Down: an offset set by hand stays" "$(raw x156=1,v4=1 'vfo:146000000 offs up t:300 offs')" "1|1|"
check "Up / Down with ARS off: nothing"        "$(raw x156=1,x198=0 'vfo:145597500 up t:300 offs')" "0|"
[ $fails = 0 ] && echo "autooffs_test: all passed" || { echo "autooffs_test: $fails failed"; exit 1; }
