#!/bin/sh
# 1.6 (PR #140, EA7JRS; GitHub bug 33): Settings > Display & sound > Beep level (Mid, Low, High). No byte is left for
# another row, so it is kept in x[45] bits 1-2 (bit 0: Tools > Tone finder's DCS read upside down); a one-time step
# (x[254] 5) clears those bits on a radio coming from an older version. Needs build/sim (make sim).
sim=${SIM:-build/sim}; fails=0; n=0
NAV="t:200 open:998 down down down ok down down down down down down down down down"	# Settings > Display & sound > Beep level
run() { SIM_FLASH=/nonexistent SIM_POKE="$1" SIM_DUMP="x45,x254" $sim "$2" build/beeplvl_test.rgb565 2>/dev/null | tr '\n' ' ' | sed 's/ $//'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }
check "a new radio: Mid (bits 0), step 5 done" "$(run "" "t:200")" "x45=0 x254=5"
check "from 1.5 with other bits set: only the DCS bit stays" "$(run "v0=0,x254=4,x45=7" "t:200")" "x45=1 x254=5"
check "already 1.6 (High, DCS upside down): left alone" "$(run "v0=0,x254=5,x45=5" "t:200")" "x45=5 x254=5"
check "OK on the row: Mid to Low, the DCS bit kept" "$(run "v0=0,x254=5,x45=1" "$NAV ok t:100")" "x45=3 x254=5"
check "Low, High, then round to Mid" "$(run "v0=0,x254=5,x45=0" "$NAV ok t:50 ok t:50 ok t:100")" "x45=0 x254=5"
check "the row starts from what is kept: High (4) + OK = Mid" "$(run "v0=0,x254=5,x45=4" "$NAV ok t:100")" "x45=0 x254=5"
echo "$n checks, $fails failed"; [ $fails = 0 ]
