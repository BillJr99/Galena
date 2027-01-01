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
echo "$n checks, $fails failed"; [ $fails -eq 0 ]
