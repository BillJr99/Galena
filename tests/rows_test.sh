#!/bin/sh
# The Settings rows kept at x[151..] (1.3) and the one-time move from x[230..] (where the waypoints are). 1.5.1 adds a
# fourth one-time step (x[254] 4: the FM presets' new place cleared, tests/aprsf_test.sh) and 1.6 a fifth (x[254] 5: Beep level's bits in x[45] cleared), so every radio ends at 5.
# Needs build/sim (make sim). SIM_POKE sets saved bytes before the first screen, SIM_DUMP prints them at the end.
sim=${SIM:-build/sim}; fails=0; n=0
D="x151,x152,x153,x230,x231,x232,x233,x234,x235,x236,x237,x254"
run() { SIM_FLASH=/nonexistent SIM_POKE="$1" SIM_DUMP="$D" $sim "" build/rows_test.rgb565 | tr '\n' ' '; }
check() { n=$((n+1)); got=$(run "$2"); if [ "$got" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $got"; echo "  want $3"; fails=$((fails+1)); fi; }
check "a new radio: nothing to move, marked done" "" \
 "x151=0 x152=0 x153=0 x230=0 x231=0 x232=0 x233=0 x234=0 x235=0 x236=0 x237=0 x254=5 "
check "1.2: the APRS path (3) moves, waypoint 1 is empty again, transmit tone and code copied to receive" "v0=0,v5=12,v6=0,x254=1,x230=3" \
 "x151=3 x152=12 x153=0 x230=0 x231=0 x232=0 x233=0 x234=0 x235=0 x236=0 x237=0 x254=5 "
check "1.2 with waypoint 1 saved (40.71280 N, 74.00600 W): the waypoint stays as it is, the path is the first" "v0=0,x254=1,x230=112,x231=31,x232=62,x233=0,x234=104,x235=19,x236=143,x237=255" \
 "x151=0 x152=0 x153=0 x230=112 x231=31 x232=62 x233=0 x234=104 x235=19 x236=143 x237=255 x254=5 "
check "a 1.2.1 test build: path 2, receive tone 12, receive code 40 move; waypoint 1 empty again" "v0=0,v5=7,x254=2,x230=2,x231=12,x232=40" \
 "x151=2 x152=12 x153=40 x230=0 x231=0 x232=0 x233=0 x234=0 x235=0 x236=0 x237=0 x254=5 "
check "1.3 already: nothing moves, the waypoint and the rows stay" "v0=0,x254=3,x151=4,x152=9,x153=0,x230=112,x231=31,x232=62,x234=104,x235=19,x236=143,x237=255" \
 "x151=4 x152=9 x153=0 x230=112 x231=31 x232=62 x233=0 x234=104 x235=19 x236=143 x237=255 x254=5 "
check "1.0/1.1 (no marker), squelch on the old start: all three steps run" "v0=0,v1=2,v5=3,x230=0" \
 "x151=0 x152=3 x153=0 x230=0 x231=0 x232=0 x233=0 x234=0 x235=0 x236=0 x237=0 x254=5 "
echo "$n checks, $fails failed"; [ $fails = 0 ]
