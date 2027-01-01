#!/bin/sh
# Side A/B on the PC (needs build/sim). The * key swaps the two sides; each side keeps its own
# channel, mode and squelch (saved.x[140..150]). saved.x[150] bit 0 is "this side is B" and bits 1-4
# are the other side's squelch, so a reader must mask bit 0: an "== 1" test went wrong once the
# squelch shared that byte. "rvab" prints the two sides, "hname" the Home name line, "who" the
# channel name, and SIM_DUMP the saved bytes a reload would read. The checks that set a squelch on
# side B fail with the old "saved.x[150] == 1".
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_FLASH=/nonexistent SIM_POKE="$1" $sim "$2" build/side_ab_test.rgb565 | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }
# a VFO on each side with its own mode and squelch: to B, back to A, and to B again
check "a VFO side keeps its channel, mode and squelch" \
  "$(run "" "vfo:146520000 set:0,0 set:1,3 t:2500 tap:* t:100 vfo:446000000 set:0,1 set:1,5 t:2500 tap:* t:100 hname rvab tap:* t:100 hname rvab")" \
  "VFO-A|0 VFO 146520000 0 sq3 / VFO 446000000 1 t0|VFO-B|0 VFO 446000000 1 sq5 / VFO 146520000 0 t0|"
# a channel on each side: the same through the WaveX zone's channels
check "a channel side keeps its channel and squelch" \
  "$(run "" "sel:-3,0 set:1,3 t:2500 tap:* t:100 sel:-3,2 set:1,5 t:2500 tap:* t:100 who rvab tap:* t:100 who rvab")" \
  "2M CALL|0 2M CALL 146520000 0 sq3 / APRS 144390000 0 t0|APRS|0 APRS 144390000 0 sq5 / 2M CALL 146520000 0 t0|"
# the saved bytes a reload reads: the other side's VFO, mode and squelch, and bit 0 clear on A
check "the saved side bytes" \
  "$(SIM_FLASH=/nonexistent SIM_DUMP="x140,x141,x145,x146,x147,x148,x149,x150" $sim "vfo:146520000 set:0,0 set:1,3 t:2500 tap:* t:100 vfo:446000000 set:0,1 set:1,5 t:2500 tap:* t:100" build/side_ab_test.rgb565 | tr '\n' ' ' | sed 's/ $//')" \
  "x140=177 x141=1 x145=128 x146=107 x147=149 x148=26 x149=1 x150=12"
# a reload with those bytes: the other side is the VFO with its mode
check "a reload of the saved bytes restores the other side" \
  "$(run "x140=177,x141=1,x142=0,x143=1,x144=0,x145=128,x146=107,x147=149,x148=26,x149=1,x150=12" "rvab")" \
  "0 2M CALL 146520000 0 sq4 / VFO 446000000 1 t0|"
# an old saved value of plain 1 still means side B; the squelch bits do not change that
check "an old saved value of 1 still means side B" "$(run "x140=177,x150=1" "vfo:146520000 hname")" "VFO-B|"
check "bit 0 with the squelch bits set still means side B" "$(run "x140=177,x150=9" "vfo:146520000 hname")" "VFO-B|"
check "the squelch bits alone do not mean side B" "$(run "x140=177,x150=8" "vfo:146520000 hname")" "VFO-A|"
echo "$n checks, $fails failed"; [ $fails = 0 ]
