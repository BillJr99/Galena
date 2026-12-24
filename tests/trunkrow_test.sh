#!/bin/sh
# Settings > Trunking (src/ui.c:494) on a channel that is not a control channel: radio_trunk() refuses, so the row
# must go off and stay off, and no talk-group filter may be left behind. The old code stored the captured value
# (the row the user picked) and set the filter before asking the radio. "trunk" is the live row, the stored row,
# and whether a TG filter is set, packed. A DMR channel gives rv.tg a value, then FM makes radio_trunk() refuse.
# Needs build/sim.
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_FLASH=/nonexistent $sim "$1" build/hunt_test.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
DMR_FM="t:100 set:0,1 t:200 set:0,0 t:200"		# a DMR channel (rv.tg set), then FM (not a control channel)

# All calls refused: the row goes off, and the stored row is off too (it used to stay 1)
check "a refused All calls stores off" "$(run "$DMR_FM set:24,1 t:200 tg trunk")" "91/1|0|"
# My group refused: the row goes off and the TG filter is cleared (it used to stay set)
check "a refused My group clears the filter" "$(run "$DMR_FM set:24,2 t:200 tg trunk")" "91/1|0|"
# Off still works
check "Trunking off stores off" "$(run "$DMR_FM set:24,0 t:200 tg trunk")" "91/1|0|"
echo "$n checks, $fails failed"; [ $fails = 0 ]
