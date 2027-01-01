#!/bin/sh
# 1.7: the 10 Hz digits a 6.25 kHz channel has (446.10625, 446.103125) shown whole on the home frequency
# line, small after the fourth decimal, where "MHz" goes. Needs build/sim.
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_FLASH=/nonexistent $sim "$1" build/home_freq_test.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
check "a 6.25 kHz channel shows its 10 Hz digits" "$(run "vfo:446106250 homehz")" "446.10625|"
check "a 6.25 kHz channel with 1 Hz digits shows them too" "$(run "vfo:446103125 homehz")" "446.103125|"
check "a 100 Hz channel is unchanged" "$(run "vfo:146520000 homehz")" "146.5200|"
check "a 100 kHz channel is unchanged" "$(run "vfo:146500000 homehz")" "146.5000|"
echo "$n checks, $fails failed"; [ $fails = 0 ]
