#!/bin/sh
# 1.5 (test8/test9: DMR stopped working, P25 got bad): the duty-cycle count asked phy_busy() every tick, and with the
# physical layer off that call turns the modem's interrupts off (DMR's, VOX's). Receiving, nothing may ask it: the
# sim counts the times it is asked with the layer off ("phyoff" prints the count and clears it). Needs build/sim.
sim=${SIM:-build/sim}; fails=0; n=0
P="v0=0,v1=4,x254=3"
run() { SIM_FLASH=/nonexistent SIM_POKE="$P" $sim "$1" build/irq_test.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
check "FM, DMR, P25 and NXDN receive, 3 s each: never asked" "$(run "phyoff t:3000 phyoff vfomode:1 t:3000 phyoff vfomode:3 t:3000 phyoff vfomode:2 t:3000 phyoff")" "0|0|0|0|0|"
check "a DMR signal heard for 2 s: never asked" "$(run "vfomode:1 t:500 phyoff st:0,441000000,-60 t:2000 phyoff")" "0|0|"
echo "$n checks, $fails failed"; [ $fails = 0 ]
