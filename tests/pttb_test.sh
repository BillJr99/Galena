#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# PTT side B on the PC (needs build/sim). SK1/SK2 held with Settings > SK1 hold / SK2 hold = 17 talk on
# side B for as long as the key is held (src/wx11.inc pttb_*, src/radio.c radio_ptt_other, ptt_b_done).
# "pttb" prints pttb_hold and the receiver side (radio_on_b, the side-B-in-use flag that ptt_keep_b drives:
# the sim has no access to the static ptt_keep_b, so the receiver side stands in for it). "down:"/"rel" press
# and let go without the 0.9 s the "hold:" token uses, so a key can be held while something else happens.
# The mode endings drive the real radio.c state machine; the sim stubs the mode's own TX stop
# (sim/sim_hw.c p25tx_stop, ysftx_stop, nxdntx_stop, m17tx_stop, dstartx_stop, dmr_tx), so the over-the-air
# ending of a digital mode is not modelled here, only radio.c's part in it.
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_FLASH=/nonexistent $sim "$1" build/pttb_test.rgb565 2>/dev/null | tr -d '\n'; }
runp() { SIM_FLASH=/nonexistent SIM_POKE="$1" $sim "$2" build/pttb_test.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }
# side B an FM channel, side A in use (x140 0xB1 set, x150 bit 0 clear)
SBA="bchan:146520000,0 xs:140,177 xs:150,0"

# hold and release on SK1 and SK2, side A in use: key side B, give it back on release
check "SK1 held keys side B and release ends it" \
  "$(run "set:55,17 $SBA t:200 down:sk1 t:900 pttb txst rel t:400 pttb txst rvab")" \
  "1 1|1|0 0|0|0 2M CALL 146520000 0 sq4 / TONEB 146520000 0 t0|"
check "SK2 held keys side B and release ends it" \
  "$(run "set:56,17 $SBA t:200 down:sk2 t:900 pttb txst rel t:400 pttb txst rvab")" \
  "1 1|1|0 0|0|0 2M CALL 146520000 0 sq4 / TONEB 146520000 0 t0|"
# side B in use: the same key talks on the receiver's side and the receiver stays there
check "side B in use: SK1 talks on B and stays on B" \
  "$(run "set:55,17 tap:* t:200 down:sk1 t:900 pttb txst rel t:400 pttb txst rvab")" \
  "1 0|1|0 0|0|0 70CM CALL 446000000 0 sq4 / 2M CALL 146520000 0 t0|"

# 17 saved on P1 hold, P2 hold or SK1 key: a press does nothing (key_action 17 is a no-op; only SK1/SK2
# hold reaches pttb_begin). Red on a3fa6ff3d, where key_action 17 was pttb_begin().
check "17 on P1, P2, SK1 key: taps do nothing" \
  "$(run "set:57,17 set:58,17 set:54,17 $SBA t:200 tap:p1 t:200 tap:p2 t:200 tap:sk1 t:200 pttb txst")" \
  "0 0|0|"
check "17 on P1, P2, SK1 key: holds do nothing" \
  "$(run "set:57,17 set:58,17 set:54,17 $SBA t:200 hold:p1 t:200 hold:p2 t:200 hold:sk1 t:200 pttb txst")" \
  "0 0|0|"

# a screen change while held ends it (the fail-safe sees the held key gone); a setting change does not
check "a screen change while held ends it" \
  "$(run "set:55,17 $SBA t:200 down:sk1 t:900 pttb txst tap:ok t:200 pttb txst rvab")" \
  "1 1|1|0 0|0|0 2M CALL 146520000 0 sq4 / TONEB 146520000 0 t0|"
check "a setting change while held does not end it" \
  "$(run "set:55,17 $SBA t:200 down:sk1 t:900 pttb txst set:55,0 t:200 pttb txst rel t:300 pttb txst")" \
  "1 1|1|1 1|1|0 0|0|"

# the power-on PIN screen while held: nothing (pttb_begin refuses on S_PIN with no new PIN)
check "the power-on PIN screen while held does nothing" \
  "$(runp "x190=1,x200=165,x220=17" "set:55,17 t:200 down:sk1 t:900 pttb txst lock")" \
  "0 0|0|0|"

# the TX limit fires while the key is still held; the release then clears the hold
check "the TX limit fires while held, then release" \
  "$(run "set:55,17 set:11,1 $SBA t:200 down:sk1 t:900 pttb txst t:31000 pttb txst rel t:300 pttb txst")" \
  "1 1|1|1 0|0|0 0|0|"

# refusals: busy lock, receive only, out of band, side B not set
check "busy lock refuses side B" \
  "$(run "set:55,17 set:13,1 st:0,146520000,-20 t:300 $SBA t:200 down:sk1 t:900 pttb txst why")" \
  "0 0|0|Channel busy|"
check "SSB is receive only" \
  "$(run "set:55,17 set:0,9 vfo:146520000 t:200 tap:* xs:150,0 t:200 down:sk1 t:900 pttb txst why")" \
  "0 0|0|SSB is receive only|"
check "out of band refuses with the reason" \
  "$(run "set:55,17 bchan:100000000,0 xs:140,177 xs:150,0 t:200 down:sk1 t:900 pttb txst why")" \
  "0 0|0|No transmitter below 136 MHzTX: 136-174, 400-470 MHz|"
check "side B not set: nothing happens" \
  "$(run "set:55,17 xs:140,0 t:200 down:sk1 t:900 pttb txst why")" \
  "0 0|0||"

# every mode's ending gives side A back: rv.tx 0, pttb_hold 0, the receiver on the side it started on
check "FM ending returns to side A" \
  "$(run "set:55,17 bchan:146520000,0 xs:140,177 xs:150,0 t:200 rvab down:sk1 t:900 pttb txst rel t:800 pttb txst rvab")" \
  "0 2M CALL 146520000 0 sq4 / TONEB 146520000 0 t0|1 1|1|0 0|0|0 2M CALL 146520000 0 sq4 / TONEB 146520000 0 t0|"
check "DMR ending returns to side A" \
  "$(run "set:55,17 gate:0,0,1,0,0,0,0,0,0,0,0,0,1 t:200 tap:* xs:150,0 t:200 rvab down:sk1 t:900 pttb txst rel t:800 pttb txst rvab")" \
  "1 0|0 70CM CALL 446000000 0 sq4 / 2M CALL 146520000 0 t0|1 1|1|0 0|0|0 70CM CALL 446000000 0 sq4 / 2M CALL 146520000 0 t0|"
check "P25 ending returns to side A" \
  "$(run "set:55,17 gate:0,0,3,0,0,0,0,0,0,0,0,0,1 t:200 tap:* xs:150,0 t:200 rvab down:sk1 t:900 pttb txst rel t:800 pttb txst rvab")" \
  "1 0|0 70CM CALL 446000000 0 sq4 / 2M CALL 146520000 0 t0|1 1|1|0 0|0|0 70CM CALL 446000000 0 sq4 / 2M CALL 146520000 0 t0|"
check "NXDN ending returns to side A" \
  "$(run "set:55,17 gate:0,0,2,0,0,0,0,0,0,0,0,0,1 t:200 tap:* xs:150,0 t:200 rvab down:sk1 t:900 pttb txst rel t:800 pttb txst rvab")" \
  "1 0|0 70CM CALL 446000000 0 sq4 / 2M CALL 146520000 0 t0|1 1|1|0 0|0|0 70CM CALL 446000000 0 sq4 / 2M CALL 146520000 0 t0|"
check "YSF ending returns to side A" \
  "$(run "set:55,17 gate:0,0,6,0,0,0,0,0,0,0,0,0,1 t:200 tap:* xs:150,0 t:200 rvab down:sk1 t:900 pttb txst rel t:800 pttb txst rvab")" \
  "1 0|0 70CM CALL 446000000 0 sq4 / 2M CALL 146520000 0 t0|1 1|1|0 0|0|0 70CM CALL 446000000 0 sq4 / 2M CALL 146520000 0 t0|"
check "M17 ending returns to side A" \
  "$(run "set:55,17 gate:0,0,7,0,0,0,0,0,0,0,0,0,1 t:200 tap:* xs:150,0 t:200 rvab down:sk1 t:900 pttb txst rel t:800 pttb txst rvab")" \
  "1 0|0 70CM CALL 446000000 0 sq4 / 2M CALL 146520000 0 t0|1 1|1|0 0|0|0 70CM CALL 446000000 0 sq4 / 2M CALL 146520000 0 t0|"
check "D-STAR ending returns to side A" \
  "$(run "set:55,17 gate:0,0,8,0,0,0,0,0,0,0,0,0,1 t:200 tap:* xs:150,0 t:200 rvab down:sk1 t:900 pttb txst rel t:800 pttb txst rvab")" \
  "1 0|0 70CM CALL 446000000 0 sq4 / 2M CALL 146520000 0 t0|1 1|1|0 0|0|0 70CM CALL 446000000 0 sq4 / 2M CALL 146520000 0 t0|"

# dual watch on and off: PTT B works either way
check "dual watch on: PTT B works" \
  "$(run "set:55,17 open:213 ok open:-1 t:300 $SBA t:200 down:sk1 t:900 pttb txst rel t:400 pttb txst rvab")" \
  "1 1|1|0 0|0|1 2M CALL 146520000 0 sq4 / TONEB 146520000 0 t0|"
check "dual watch off: PTT B works" \
  "$(run "set:55,17 $SBA t:200 down:sk1 t:900 pttb txst rel t:400 pttb txst rvab")" \
  "1 1|1|0 0|0|0 2M CALL 146520000 0 sq4 / TONEB 146520000 0 t0|"

# the main PTT during side B is swallowed and its release ends it; during the ending it starts a new over
check "main PTT during side B is swallowed; its release ends it" \
  "$(run "set:55,17 $SBA t:200 down:sk1 t:900 pttb txst PTT t:200 pttb txst PTTUP t:300 pttb txst")" \
  "1 1|1|1 1|1|0 0|0|"
check "main PTT during the ending starts a new over and ends it" \
  "$(run "set:55,17 gate:0,0,3,0,0,0,0,0,0,0,0,0,1 t:200 tap:* xs:150,0 t:200 down:sk1 t:900 rel t:100 PTT t:200 txst PTTUP t:800 pttb txst rvab")" \
  "1 0|1|0 0|0|0 70CM CALL 446000000 0 sq4 / 2M CALL 146520000 0 t0|"

# key lock on: the side key does nothing
check "key lock on: the side key does nothing" \
  "$(run "set:54,10 set:55,17 $SBA t:200 tap:sk1 t:200 down:sk1 t:900 pttb txst")" \
  "0 0|0|"

echo "$n checks, $fails failed"; [ $fails -eq 0 ]
