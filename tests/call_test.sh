#!/bin/sh
# 1.5 (video: in a call, P2 started hands-free talk and then no key worked, the radio kept transmitting until it was
# switched off): the Call app keeps P2, P1, Back and OK while it transmits. "sig:R" rings from another radio, OK
# answers, "txst" prints 1 while transmitting. Needs build/sim.
sim=${SIM:-build/sim}; fails=0; n=0
P="v0=0,v1=4,x254=3"
run() { SIM_FLASH=/nonexistent SIM_POKE="$P" $sim "open:227 t:300 sig:R t:500 ok t:300 $1" build/call_test.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
if [ -n "$VOICE_DIR" ]; then
check "P2 talks hands-free, P2 again listens" "$(run "txst p2 t:300 txst p2 t:300 txst")" "0|1|0|"
check "Back while talking ends the call and the transmission" "$(run "p2 t:300 txst back t:300 txst")" "1|0|"
check "OK while talking ends it too" "$(run "p2 t:300 txst ok t:300 txst")" "1|0|"
check "P1 (mute) while talking keeps talking; P2 stops" "$(run "p2 t:300 txst p1 t:300 txst p2 t:300 txst")" "1|1|0|"
check "hands-free talk stops by itself after 3 minutes" "$(run "p2 t:300 txst t:179000 txst t:2000 txst")" "1|1|0|"
else	# no AMBE voice in this build: P2 and PTT are refused with the reason, nothing is sent, and the keys go on working
echo "     talking in the Call app: not run, it needs the voice source (make VOICE_DIR=... test)"
no="No AMBE voice in this build"
check "P2 is refused, P2 again too: nothing sent" "$(run "txst p2 t:300 txst why p2 t:300 txst why")" "0|0|$no|0|$no|"
check "PTT is refused" "$(run "PTT t:300 txst why")" "0|$no|"
check "Back still ends the call; FM transmits after it" "$(run "p2 t:300 txst back t:300 back back back t:300 vfo:146520000 vfomode:0 t:300 PTT t:300 txst")" "0|1|"
check "nothing is sent in the next 3 minutes" "$(run "p2 t:300 txst t:179000 txst t:2000 txst")" "0|0|0|"
fi
# A call recorded while transmitting must not ring on the air or in the mic path: no ring sounds until the
# key-up, then the first ring comes at once.
fmrun() { SIM_FLASH=/nonexistent SIM_POKE="$P" $sim "$1" build/call_test.rgb565 2>/dev/null | tr -d '\n'; }
check "a call during tx rings only after the key-up" "$(fmrun "vfo:146520000 vfomode:0 t:300 PTT t:300 txst clrings callin run:4 clrings PTTUP t:100 clrings")" "1|0|0|1|"
echo "$n checks, $fails failed"; [ $fails = 0 ]
