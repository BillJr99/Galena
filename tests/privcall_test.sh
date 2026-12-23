#!/bin/sh
# 1.6 (GitHub bug 44, OE1PNN): the Call app's P2 with an ID typed: a standard DMR private call on the DMR channel or VFO
# in use, so another make (an AnyTone through a hotspot) hears it. OK stays WaveX's own ringing call on the call channel.
# P2 with nothing typed redials, as before. Needs build/sim. "gwtx" prints the last DMR destination (p: private).
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_CODEC=1 SIM_FLASH=/nonexistent $sim "$1" build/privcall_test.rgb565 2>/dev/null | tr '\n' ' ' | sed 's/ $//'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }
DIAL="open:226 t:100 2 t:20 3 t:20 2 t:20 9 t:20 9 t:20 9 t:20 9 t:20"
if [ -n "$VOICE_DIR" ]; then
check "DMR VFO: P2 calls 2329999 privately, PTT sends to it" "$(run "t:200 myid:2321234 vfo:438000000 vfomode:1 t:300 $DIAL p2 t:300 PTT t:300 gwtx")" "|2329999p|"
check "  a talk group (P1) after it: a group call again" "$(run "t:200 myid:2321234 vfo:438000000 vfomode:1 t:300 $DIAL p2 t:300 open:226 t:100 9 t:20 1 t:20 p1 t:300 PTT t:300 gwtx")" "|91|"
else	# no AMBE voice in this build: the call is set up, PTT is refused and nothing is sent
echo "     the destination on the air: not run, it needs the voice source (make VOICE_DIR=... test)"
check "DMR VFO: P2 sets up the private call, PTT is refused" "$(run "t:200 myid:2321234 vfo:438000000 vfomode:1 t:300 $DIAL p2 t:300 PTT t:300 txst gwtx why")" "0||0p|No AMBE voice in this build|"
fi
check "FM VFO: P2 says a DMR channel is needed, no call" "$(run "t:200 myid:2321234 vfo:145500000 t:300 $DIAL p2 t:300 txst")" "0|"
echo "$n checks, $fails failed"; [ $fails = 0 ]
