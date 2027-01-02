#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# PTT in every digital mode (needs build/sim). As published, this repository has no AMBE voice code: DMR, NXDN, YSF and
# D-STAR refuse to transmit and say why, nothing is keyed; P25, M17 and FM transmit as always. In a build with
# VOICE_DIR every one of them transmits. (The first DMR moment lets SIM_CODEC take effect.) dPMR is receive only in both. "txst": transmitting; "why": the refusal.
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_CODEC=1 SIM_FLASH=/nonexistent $sim "t:200 myid:2321234 mycall vfo:438000000 vfomode:1 t:100 $1" build/novoice_test.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }
if [ -n "$VOICE_DIR" ]; then amb="1||"; say="transmits"; else amb="0|No AMBE voice in this build|"; say="refused, with the reason"; fi
ptt="t:300 PTT t:300 txst why"
for m in "1 DMR" "2 NXDN" "4 NXDN96" "6 YSF" "8 D-STAR"; do
	check "${m#* }: PTT $say" "$(run "vfomode:${m%% *} $ptt")" "$amb"
done
for m in "0 FM" "3 P25" "7 M17"; do
	check "${m#* }: PTT transmits" "$(run "vfomode:${m%% *} $ptt")" "1||"
done
check "dPMR: receive only" "$(run "vfomode:5 $ptt")" "0|dPMR: receive only|"
check "after a refusal FM still transmits" "$(run "vfomode:1 t:300 PTT t:200 PTTUP t:200 vfomode:0 $ptt")" "1||"
# Listen-only trunking (Tier III, Con+, Capacity Plus, XPT): every transmit road refuses with the same words,
# whatever the voice build, and nothing keys. The text, call, position, gateway and beacon roads go through
# the same check; an APRS or emergency beacon is refused while trunking and goes out once it is off.
ref="0|Trunking: listen only|"
check "Tier III: PTT refused" "$(run "vfomode:1 set:24,1 $ptt")" "$ref"
check "Con+: PTT refused" "$(run "vfomode:1 set:24,3 $ptt")" "$ref"
check "Capacity Plus: PTT refused" "$(run "vfomode:1 set:24,6 $ptt")" "$ref"
check "XPT: PTT refused" "$(run "vfomode:1 set:24,8 $ptt")" "$ref"
check "Capacity Plus: a text is refused" "$(run "vfomode:1 set:24,6 trunktext")" "$ref"
check "Capacity Plus: a call alert is refused" "$(run "vfomode:1 set:24,6 trunkcall")" "$ref"
check "Capacity Plus: Share GPS is refused" "$(run "gpsat:36.5,-6.2 vfomode:1 set:24,6 trunkpos")" "$ref"
check "Capacity Plus: a gateway command is refused" "$(run "vfomode:1 set:24,6 trunkgw")" "$ref"
check "Capacity Plus: an APRS beacon is refused" "$(run "gpsat:36.5,-6.2 vfomode:1 set:24,6 trunkbeacon")" "Trunking: listen only|"
check "Capacity Plus: an emergency beacon is refused" "$(run "gpsat:36.5,-6.2 vfomode:1 set:24,6 emerg trunkbeacon")" "Trunking: listen only|"
check "the beacon goes once trunking is off" "$(run "gpsat:36.5,-6.2 vfomode:1 set:24,6 trunkbeacon set:24,0 trunkbeacon")" "Trunking: listen only|Position sent over DMR|"
check "trunking off: PTT transmits again" "$(run "vfomode:1 set:24,6 trunkptt set:24,0 $ptt")" "$ref$amb"

# F1: every road, in every listen-only mode, shows the reason and never keys; the primitives are
# barriers too, so a later road cannot forget the check.
R="0|Trunking: listen only|"
for m in "Tier III:1" "Con+:3" "Capacity Plus:6" "XPT:8"; do
	name=${m%:*}; row=${m#*:}
	check "$name: every transmit road refused" "$(run "gpsat:36.5,-6.2 set:24,$row trunkptt trunktext trunkcall trunkpos trunkgw trunkbeacon emerg trunkbeacon")" "${R}${R}${R}${R}${R}Trunking: listen only|Trunking: listen only|"
	check "$name: the primitives refuse directly" "$(run "set:24,$row barriers")" "0|"
done
echo "$n checks, $fails failed"; [ $fails = 0 ]
