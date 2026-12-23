#!/bin/sh
# 1.6 (GitHub bugs 41 and 42, OE1PNN): a received DMR text and an unanswered DMR private call to this radio's ID are
# announced (a banner, the screen lit) and stay on the top bar ("TXT n", "CALL n") until the Text app / Recent calls or
# the Call app is opened. A private call answered within 20 s, or a group call, is not missed. Needs build/sim.
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_FLASH=/nonexistent SIM_POKE="$1" $sim "$2" build/notes_test.rgb565 2>/dev/null | tr '\n' ' ' | sed 's/ $//'; }
runp() { SIM_DMRPRIV=$1 SIM_FLASH=/nonexistent $sim "$2" build/notes_test.rgb565 2>/dev/null | tr '\n' ' ' | sed 's/ $//'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }
check "nothing yet" "$(run "" "t:200 notes")" "txt=0 call=0|"
check "a DMR text: TXT 1 (it went unnoticed before)" "$(run "" "t:1200 myid:2321234 dmrtext:2329999 t:1200 notes")" "txt=1 call=0|"
check "two texts: TXT 2; home again: still 2; the Text app opened: none" "$(run "" "t:1200 myid:2321234 dmrtext:2329999 t:1200 dmrtext:2328888 t:1200 notes open:-1 t:100 notes open:216 t:100 notes")" "txt=2 call=0|txt=2 call=0|txt=0 call=0|"
check "a text while the Text app is open: not counted" "$(run "" "t:1200 myid:2321234 open:216 t:100 dmrtext:2329999 t:1200 notes")" "txt=0 call=0|"
check "a private call to my ID, not answered in 20 s: CALL 1; Recent calls opened: none" "$(runp 2321234 "t:200 myid:2321234 vfo:438000000 vfomode:1 t:2500 callend t:22000 notes open:206 t:100 notes")" "txt=0 call=1|txt=0 call=0|"
if [ -n "$VOICE_DIR" ]; then
check "  answered (PTT) within 20 s: not missed" "$(runp 2321234 "t:200 myid:2321234 vfo:438000000 vfomode:1 t:2500 callend t:3000 PTT t:2000 PTT t:20000 notes")" "txt=0 call=0|"
else	# no AMBE voice in this build: PTT is refused, nothing is sent, so the call stays unanswered
check "  PTT refused within 20 s: nothing was sent, still missed" "$(runp 2321234 "t:200 myid:2321234 vfo:438000000 vfomode:1 t:2500 callend t:3000 PTT t:2000 PTT t:20000 notes")" "txt=0 call=1|"
fi
check "a private call to another ID: nothing" "$(runp 2325555 "t:200 myid:2321234 vfo:438000000 vfomode:1 t:2500 callend t:22000 notes")" "txt=0 call=0|"
check "a group call: nothing" "$(run "" "t:200 myid:2321234 vfo:438000000 vfomode:1 t:2500 callend t:22000 notes")" "txt=0 call=0|"
echo "$n checks, $fails failed"; [ $fails = 0 ]
