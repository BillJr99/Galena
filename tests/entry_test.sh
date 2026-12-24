#!/bin/sh
# A 7-digit frequency entry multiplies by 1000 in the wide-receive (entry_big) case (src/ui.c:4246).
# v is a uint32_t and the product is not range-checked before the compare, so a value whose product
# wraps lands on a wrong but in-range frequency instead of the "Out of range" toast. "5000000" is
# 5,000,000,000, which wraps to 705,032,704; with Wide receive on (rf_rx_max 1300 MHz) that passes
# hz >= 16000000 && hz <= rf_rx_max(), so the receiver tunes to 705.032704 MHz. The correct outcome is
# the toast and the VFO unchanged. "p25state" prints the tuned frequency as its second field.
# Needs build/sim.
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_FLASH=/nonexistent $sim "$1" build/entry_test.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
tuned() { printf '%s' "$1" | awk -F'|' '{ for (i = 1; i < NF; i++) { split($i, a, " "); printf "%s", a[2]; if (i < NF - 1) printf " " } }'; }

# Wide receive on, VFO at 146.520; type "5", toggle MHz with *, then "000000": 5000000 -> out of range
check "a wrapping 7-digit entry stays on the VFO" \
  "$(tuned "$(run "t:100 vfo:146520000 set:39,1 t:500 tap:5 tap:* tap:0 tap:0 tap:0 tap:0 tap:0 tap:0 t:500 p25state")")" \
  "146520000"
# A normal wide-receive entry still tunes: "1296" then * then "000" -> 1296.000 MHz
check "a normal wide-receive entry tunes" \
  "$(tuned "$(run "t:100 vfo:146520000 set:39,1 t:500 tap:1 tap:2 tap:9 tap:6 tap:* tap:0 tap:0 tap:0 t:500 p25state")")" \
  "1296000000"
echo "$n checks, $fails failed"; [ $fails = 0 ]
