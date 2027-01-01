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
# Capacity Plus and XPT are receive only: the mode starts on a DMR channel, and PTT is refused with the reason.
check "Capacity Plus: PTT $say" "$(run "vfomode:1 set:24,6 $ptt")" "$amb"
check "XPT: PTT $say" "$(run "vfomode:1 set:24,8 $ptt")" "$amb"
echo "$n checks, $fails failed"; [ $fails = 0 ]
