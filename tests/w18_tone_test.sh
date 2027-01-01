#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# WaveX 1.8 piece 13 (#220's tone finder): CTCSS and DCS are named, and leaving the Tone app puts the channel
# back (#241). The finder's detector unit cases are in tests/tonefind_test.c. Needs build/sim (make sim).
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_FLASH=/nonexistent $sim "$1" build/w18_tone_test.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
check "the tone finder names 88.5 Hz" "$(run 'open:224 tone:885 t:2500 tonest')" "1 9 885 0|"
check "the tone finder names DCS 023" "$(run 'open:224 dcs:023 t:2500 tonest')" "2 0 19 0|"
check "section B also names DCS 023" "$(run 'rfsec:B open:224 dcs:023 t:2500 tonest')" "2 0 19 0|"
before=$(run 'sel:0,0 rvab')
check "leaving Tone puts the channel back ($before)" "$(run 'sel:0,0 open:224 back rvab')" "$before"
check "section A turns DCS over" "$(run 'rfsec:A open:224 toneswap')" "1|"
check "section B reads DCS as it comes" "$(run 'rfsec:B open:224 toneswap')" "0|"
check "PTT leaves Tone and puts the channel back ($before)" "$(run 'sel:0,0 open:224 toneptt rvab')" "$before"
check "screen dark leaves Tone and puts the channel back ($before)" "$(run 'sel:0,0 open:224 tonesleep rvab')" "$before"
check "a cable write leaves Tone and puts the channel back ($before)" "$(run 'sel:0,0 open:224 tonepc rvab')" "$before"
echo "$n checks, $fails failed"; [ $fails -eq 0 ]
