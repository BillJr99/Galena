#!/bin/sh
# 1.5.1: Settings > APRS gets Custom (GitHub #111), a frequency typed from 144.000 to 148.000 MHz, kept in x[102..103];
# and the FM presets move to x[169..177] (1.5 kept them in x[166..177], where its last three Settings rows are kept
# too: Roger level, DMR replies and Text format at x[166..168]). Needs build/sim (make sim).
sim=${SIM:-build/sim}; fails=0; n=0
NAV="t:200 open:998 down down down down down down down ok down down down down"	# Settings > Zones & region > APRS
run() { SIM_FLASH=/nonexistent SIM_POKE="$1" SIM_DUMP="$3" $sim "$2" build/aprsf_test.rgb565 2>/dev/null | tr '\n' ' ' | sed 's/ $//'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }

check "a new radio: 144.390, nothing typed" "$(run "" "t:200 aprshz" "x102,x103,x254")" "144390000|x102=0 x103=0 x254=5"
check "Custom kept (144.630): in use after power-on" "$(run "v0=0,x254=4,x225=11,x102=119,x103=2" "t:200 aprshz" "")" "144630000|"
check "#, then 144630 and OK: saved and in use" "$(run "v0=0,x254=4" "$NAV # t:100 1 4 4 6 3 0 ok t:100 aprshz" "x102,x103,x225")" "144630000|x102=119 x103=2 x225=11"
check "four digits are the rest zero: 1452 = 145.200" "$(run "v0=0,x254=4" "$NAV # t:100 1 4 5 2 ok t:100 aprshz" "x102,x103")" "145200000|x102=177 x103=4"
check "outside 144-148 MHz: not saved, the entry stays; Back leaves it" "$(run "v0=0,x254=4,x225=1" "$NAV # t:100 1 4 9 0 0 0 ok t:100 aprshz back back back back back back back t:100 aprshz" "x102,x103,x225")" "144800000|144800000|x102=0 x103=0 x225=1"
check "Custom left with no frequency: back to the list's (144.800)" "$(run "v0=0,x254=4,x225=1" "$NAV # t:100 back back back back back back back t:100 aprshz" "x225")" "144800000|x225=1"
check "OK through the list onto Custom opens the entry with the one kept; Back keeps it" "$(run "v0=0,x254=4,x225=10,x102=185,x103=11" "$NAV ok t:100 back t:100 aprshz" "x225")" "147000000|x225=11"
check "a list frequency again after Custom: the typed one stays kept" "$(run "v0=0,x254=4,x225=11,x102=119,x103=2" "$NAV ok t:100 aprshz" "x102,x103,x225")" "144390000|x102=119 x103=2 x225=0"
check "a value 1.5 never had (12 and up) is not taken" "$(run "v0=0,x254=4,x225=12" "t:200 aprshz" "")" "144390000|"
# the FM presets and the three rows each keep their own bytes now
check "FM presets (101.1, 99.9) and Roger level Low / DMR replies Off / Text format Motorola: all kept" \
 "$(run "v0=0,x254=4,x166=2,x167=1,x168=2,x169=106,x170=189,x171=2" "t:200 fmp" "x166,x167,x168,x169,x170,x171")" "2:1011:999|x166=2 x167=1 x168=2 x169=106 x170=189 x171=2"
check "eight presets fill x[169..177], the weather codes after them untouched" \
 "$(run "v0=0,x254=4,x169=232,x170=252,x171=81,x172=84,x173=9,x174=212,x175=42,x176=91,x177=193,x178=77" "t:200 fmp" "x178")" "8:881:903:925:947:969:991:1013:1035|x178=77"
check "from 1.5 (x[254] 3): its leftovers in x[169..177] and x[102..103] cleared once, the rows kept" \
 "$(run "v0=0,x254=3,x166=1,x167=0,x168=1,x169=55,x177=9,x102=7,x103=1" "t:200 fmp aprshz" "x166,x167,x168,x169,x177,x102,x103,x254")" "0|144390000|x166=1 x167=0 x168=1 x169=0 x177=0 x102=0 x103=0 x254=5"
echo "$n checks, $fails failed"; [ $fails = 0 ]
