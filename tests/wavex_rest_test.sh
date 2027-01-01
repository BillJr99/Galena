#!/bin/sh
# WaveX 1.7 rest (pi-tmp4-wavex-rest): the version, the VFO-A / VFO-B name line, and an M17
# radio's GNSS position on the APRS list. Needs build/sim (make sim).
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_FLASH=/nonexistent $sim "$1" build/wavex_rest_test.rgb565 | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }

check "the Galena version line stays ours" "$(run "quiet ver")" "1.6|"
check "the Home name line says VFO-A on the VFO" "$(run "quiet vfo:146520000 hname")" "VFO-A|"
check "the Home name line keeps the channel name on a channel" "$(run "quiet sel:0,0 hname")" "2M CALL|"
check "an M17 GNSS position is an APRS station" "$(run "quiet aprsm17:1 aprslist")" "1|N7WAV:M17:40000000:-74000000:M17 test|"
echo "$n checks, $fails failed"; [ $fails = 0 ]
