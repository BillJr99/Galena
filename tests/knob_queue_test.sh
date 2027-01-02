#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 1.8 (#214, PR #245): clicks that arrive while a step is handled wait and are handed over together: on the VFO the
# first click steps as usual, the rest go with one retune. Needs build/sim (make sim).
sim=${SIM:-build/sim}; fails=0
run() { SIM_FLASH=/nonexistent $sim "$1" build/knob_queue_test.rgb565 | tr '\n' ' '; }
check() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
# "tunes" counts the receiver retunes; the first click in ui_knob_n retunes, the queued rest retune once more
check "five clicks on the VFO: two retunes, the frequency all the way" "$(run 'vfo:145500000 t:50 tunes knob:5 tunes')" "2|145562500|4|"
check "one click: one retune" "$(run 'vfo:145500000 t:50 knob:1 tunes')" "145512500|3|"
check "three clicks back: two retunes, the frequency all the way" "$(run 'vfo:145500000 t:50 knob:-3 tunes')" "145462500|4|"
[ $fails -eq 0 ] && echo "knob_queue_test: all passed" || { echo "knob_queue_test: $fails failed"; exit 1; }
