#!/bin/sh
# WaveX 1.8 test10 (wavex-uv32 #203): the unattended transmitters work on FM only. The APRS emergency signal
# (beeps, Morse and the open microphone), the Morse app's send, the CW beacon, the fox and ARTS could key a
# digital talk group (DMR, P25, YSF, M17, D-STAR). Now each is refused with a reason on screen; FM still keys.
sim=${SIM:-build/sim}; fails=0; n=0; out=build/app_fm_only.rgb565
run() { SIM_FLASH=/nonexistent SIM_CODEC=1 "$sim" "$1" "$out" 2>/dev/null; }
onof() { echo "$1" | cut -d'|' -f1 | cut -d'/' -f1; }	# the key-up count: the first number of "on/off" or "on/off/final"
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got [$2], want [$3]"; fails=$((fails+1)); fi; }

for m in 0 1 3 6 7 8; do
	name=FM; [ "$m" = 1 ] && name=DMR; [ "$m" = 3 ] && name=P25; [ "$m" = 6 ] && name=YSF; [ "$m" = 7 ] && name=M17; [ "$m" = 8 ] && name=DSTAR
	fm=0; [ "$m" = 0 ] && fm=1

	# the APRS emergency signal (beeps, Morse and the open microphone); the position over DMR still goes out
	k=$(onof "$(run "vfo:146520000 vfomode:$m eaikey:4000")")
	if [ "$fm" = 1 ]; then check "$name: the emergency signal keys" "$([ "$k" -ge 1 ] && echo yes || echo no)" "yes"
	else check "$name: the emergency signal is refused" "$k" "0"; fi
	ts=$(run "vfo:146520000 vfomode:$m eaikey:300 cttoast")
	if [ "$fm" = 1 ]; then check "$name: no FM-only refusal on FM" "$(echo "$ts" | grep -c 'Emergency signal: FM only')" "0"
	else check "$name: the emergency refusal says why" "$(echo "$ts" | grep -c 'Emergency signal: FM only')" "1"; fi

	# the Morse app's send (#)
	k=$(onof "$(run "vfo:146520000 vfomode:$m mycall open:102 tap:5 tap:# t:500 txcount")")
	if [ "$fm" = 1 ]; then check "$name: the Morse send keys" "$([ "$k" -ge 1 ] && echo yes || echo no)" "yes"
	else check "$name: the Morse send is refused" "$k" "0"; fi
	ts=$(run "vfo:146520000 vfomode:$m mycall open:102 tap:5 tap:# cttoast")
	if [ "$fm" = 1 ]; then check "$name: no Morse refusal on FM" "$(echo "$ts" | grep -c 'Morse needs an FM channel')" "0"
	else check "$name: the Morse refusal says why" "$(echo "$ts" | grep -c 'Morse needs an FM channel')" "1"; fi

	# the CW beacon (the Morse app's second page)
	r=$(run "vfo:146520000 vfomode:$m mycall xs:41,1 quiet t:12000 txcount cwbnote")
	k=$(onof "$r"); note=$(echo "$r" | cut -d'|' -f2)
	if [ "$fm" = 1 ]; then check "$name: the CW beacon keys" "$([ "$k" -ge 1 ] && echo yes || echo no)" "yes"
	else check "$name: the CW beacon is refused" "$k" "0"; check "$name: the CW beacon refusal says why" "$note" "Needs an FM channel"; fi

	# ARTS (the Morse app's second page, with a DCS code both ways)
	r=$(run "vfo:146520000 vfomode:$m vfodcs mycall xs:41,3 quiet t:26000 txcount cwbnote")
	k=$(onof "$r"); note=$(echo "$r" | cut -d'|' -f2)
	if [ "$fm" = 1 ]; then check "$name: ARTS keys" "$([ "$k" -ge 1 ] && echo yes || echo no)" "yes"
	else check "$name: ARTS is refused" "$k" "0"; check "$name: the ARTS refusal says why" "$note" "Needs an FM channel"; fi
done
echo "$n checks, $fails failed"
[ $fails = 0 ]
