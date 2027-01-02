#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# WaveX 1.8 piece 8: the zone name over the channel name (#212), the S-meter's held peak and its digital-call
# reading (#242, #218), and Hunt's coarse step of 50 kHz on round frequencies (#201). Needs build/sim (make sim).
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_FLASH=/nonexistent $sim "$1" build/w18_ui_test.rgb565 | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }

# F20: the zone name line shows on a channel when the row is on, and not on the VFO
check "zone name off by default on a channel"     "$(run 'sel:0,0 zcard')"                "0|"
check "zone name on: shown over a channel"        "$(run 'sel:0,0 set:86,1 t:20 zcard')" "3|"
check "zone name on: not on the VFO"              "$(run 'vfo:145500000 set:86,1 t:20 zcard')" "1|"

# F21: the S-meter holds its peak for 2 s after the signal drops, then lets go
pk=$(run 'st:0,146520000,-60 t:300 peak' | tr -d '|')
n=$((n+1)); if [ "$pk" -gt 0 ] 2>/dev/null; then echo "ok   the peak holds while a signal is there ($pk)"; else echo "FAIL the peak holds while a signal is there: $pk"; fails=$((fails+1)); fi
pk2=$(run 'st:0,146520000,-60 t:300 quiet t:2500 peak' | tr -d '|')
n=$((n+1)); if [ "$pk2" = 0 ]; then echo "ok   the peak is let go 2 s after the signal"; else echo "FAIL the peak is let go 2 s after the signal: $pk2"; fails=$((fails+1)); fi

# F22: Hunt's coarse step, and its windows on multiples of 50 kHz
check "Hunt coarse step 50 kHz"        "$(run 'huntstep')"          "50000|"
check "the first VHF window is round"  "$(run 'hunthz:0')"         "137000000|"
check "the second is 2.05 MHz on"      "$(run 'hunthz:1')"         "139050000|"
echo "$n checks, $fails failed"; [ $fails -eq 0 ]
