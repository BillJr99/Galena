#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# WaveX 1.8 piece 11: the ham quick texts (Q codes) and MY POSITION from the GPS (#233, #189).
# Needs build/sim (make sim). The Text app is 200 + A_TEXT = 216.
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_FLASH=/nonexistent $sim "$1" build/w18_text_test.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
P10="p2 p2 p2 p2 p2 p2 p2 p2 p2 p2"
P18="$P10 p2 p2 p2 p2 p2 p2 p2 p2"
check "QRZ? among the ham quick texts"        "$(run "open:216 $P10 text")"            "QRZ?|"
check "MY POSITION with a GPS fix"           "$(run "gps open:216 $P18 text")"         "POS FN20XR 40.7128N 74.0060W|"
check "no GPS fix: nothing typed, says why"  "$(run "open:216 $P18 text cttoast")"     "|My position: needs a GPS fix|"
# the beacon list: 7, 8 and 9 all send every 120 s, so none may say less than 2 min; an unknown index is Off
check "beacon 7 says 2 min"  "$(run "beaconset:7 beaconlabel")"  "2 min|"
check "beacon 8 says 2 min"  "$(run "beaconset:8 beaconlabel")"  "2 min|"
check "beacon 9 says 2 min"  "$(run "beaconset:9 beaconlabel")"  "2 min|"
check "an unknown beacon index is Off" "$(run "beaconset:14 beaconlabel")" "Off|"

# Setup and # walk one order list, forward and back: from every stored value, never EMERGENCY (6)
bad=0
for v in $(seq 0 13); do
  f=$(run "beaconset:$v beaconstep:1" | tr -d '|')
  b=$(run "beaconset:$v beaconstep:-1" | tr -d '|')
  if [ "$f" = 6 ] || [ "$b" = 6 ]; then bad=1; fi
done
n=$((n+1)); if [ $bad = 0 ]; then echo "ok   every beacon step, forward and back, skips EMERGENCY"; else echo "FAIL a beacon step landed on EMERGENCY"; fails=$((fails+1)); fi

# the longest MY POSITION (S, W, 180 degrees) fits tx_comp (50 typed) and the DMR text limit (60)
pos=$(run "fix:-9000000,-18000000 open:216 $P18 text"); pos=${pos%|}
check "the longest MY POSITION (S, W, 180)" "$pos" "POS AA00AA 90.0000S 180.0000W"
n=$((n+1)); if [ "${#pos}" -le 50 ] && [ "${#pos}" -le 60 ]; then echo "ok   it fits tx_comp and the DMR text limit (${#pos} of 50/60)"; else echo "FAIL too long: ${#pos}"; fails=$((fails+1)); fi
echo "$n checks, $fails failed"; [ $fails -eq 0 ]
