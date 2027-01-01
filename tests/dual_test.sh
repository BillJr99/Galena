#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Manuel - EA7JRS
# Dual watch on the PC (needs build/sim; GitHub bugs 25 and 29, point 31): when side B is heard, B's whole state goes
# on the receiver (its decoder, tone and squelch), also with a DMR side in use or a DMR B; B is kept 5 s after it goes
# quiet; PTT and any key bring side A back. "rvab" prints dual watch (0 off, 1 on, 2 B on the receiver), the side on
# the receiver (name, Hz, mode, squelch) and the other one (name, Hz, mode, receive tone); "rfhz" the receiver's
# frequency, the mode and transmitting.
sim=${SIM:-build/sim}; fails=0
run() { SIM_FLASH=/nonexistent $sim "$1" build/dual_test.rgb565 | tr -d '\n'; }
runc() { SIM_CODEC=1 SIM_FLASH=/nonexistent $sim "$1" build/dual_test.rgb565 | tr -d '\n'; }	# DMR: no call made up
check() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
last() { echo "$1" | awk -F'|' '{ print $(NF-1) "|" }'; }
DUAL="open:213 ok open:-1"	# the DUAL app, OK: dual watch on, home
B=446000000			# side B to start: 70CM CALL

check "B heard: B's state on the receiver"          "$(run "t:100 vfo:145500000 $DUAL st:0,$B,-60 t:1000 rvab")" "2 70CM CALL $B 0 sq4 / VFO 145500000 0 t0|"
check "  B kept 5 s after it goes quiet"            "$(last "$(run "t:100 vfo:145500000 $DUAL st:0,$B,-60 t:1000 st:0,$B,-128 t:4000 rvab")")" "2 70CM CALL $B 0 sq4 / VFO 145500000 0 t0|"
check "  then side A again"                         "$(last "$(run "t:100 vfo:145500000 $DUAL st:0,$B,-60 t:1000 st:0,$B,-128 t:5500 rvab")")" "1 VFO 145500000 0 sq4 / 70CM CALL $B 0 t0|"
check "  a key: side A again, and the key acts there" "$(run "t:100 vfo:145500000 $DUAL st:0,$B,-60 t:500 up t:20 rvab")" "1 VFO 145512500 0 sq4 / 70CM CALL $B 0 t0|"
check "  PTT: talks on side A"                      "$(run "t:100 vfo:145500000 $DUAL st:0,$B,-60 t:500 PTT t:200 rfhz")" "145500000 0 1|"
check "DMR in use, quiet: B (FM) looked at and heard (bug 25)" "$(runc "t:100 vfo:145500000 vfomode:1 $DUAL t:2000 st:0,$B,-60 t:1500 rvab")" "2 70CM CALL $B 0 sq4 / VFO 145500000 1 t0|"
check "  a DMR call on side A: B left alone"        "$(run "t:100 vfo:145500000 vfomode:1 $DUAL t:2000 st:0,$B,-60 t:1500 rvab")" "1 VFO 145500000 1 sq4 / 70CM CALL $B 0 t0|"
check "B on DMR: a call there, B's DMR decoder on it" "$(run "t:100 vfo:145500000 tap:* t:100 vfo:438000000 set:0,1 tap:* t:100 $DUAL st:0,438000000,-60 t:1500 rfhz")" "438000000 1 0|"
check "B on DMR: a carrier, no call: side A after 1.5 s" "$(last "$(runc "t:100 vfo:145500000 tap:* t:100 vfo:438000000 set:0,1 tap:* t:100 $DUAL st:0,438000000,-60 t:1000 rvab t:1000 rvab")")" "1 VFO 145500000 0 sq4 / VFO 438000000 1 t0|"
# DM32-nxdn-p25 e4456f9b3e docs/fm-rx-continuity.md: an FM reply that starts just before the scheduled look at B is not cut by it
# the receiver's frequency is sampled every 10 ms over the whole 1500 ms, so a short look at B and back to A (a clipped
# reply) is caught too, not only a visit still going at the end
SAMPLES=$(i=0; while [ $i -lt 150 ]; do printf 't:10 rfhz '; i=$((i+1)); done)
# the whole trace must be exactly 150 complete records "hz mode tx|", each on A (145500000) or on B; anything else (empty,
# cut off, another frequency) prints "bad" and so fails the checks below. Otherwise: the number of records on B.
bvisits() { rec="(145500000|$B) -?[0-9]+ [0-9]+\|"
  if printf '%s' "$1" | grep -Eq "^($rec){150}\$"; then printf '%s' "$1" | grep -o "$B [^|]*|" | wc -l; else echo bad; fi; }
for lead in 200 260 280 290 299; do
  check "an FM reply $lead ms into the wait: side A kept, no look at B" "$(run "t:100 vfo:145500000 $DUAL t:$lead st:0,145500000,-60 t:1500 rvab")" "1 VFO 145500000 0 sq4 / 70CM CALL $B 0 t0|"
  v=$(bvisits "$(run "t:100 vfo:145500000 $DUAL t:$lead st:0,145500000,-60 $SAMPLES")")
  # 299 ms: the reply starts 1 ms before the look, less than the 10 ms the receiver takes to notice it, so one 60 ms look
  # (6 samples at most) is the most that can happen; every earlier start must have none
  if [ "$lead" -lt 299 ]; then check "  no visit to B over the whole reply ($lead)" "$v" "0"
  else check "  at most one 60 ms look at B ($lead)" "$([ "$v" -le 6 ] 2>/dev/null && echo ok)" "ok"; fi
done
# 1.7 (#159 BUG 03): a side B that listens for a tone or code gets a longer look while its carrier is there,
# 400 ms for CTCSS and 600 ms for DCS; silence takes 60 ms and an open squelch keeps B. The receiver's frequency is sampled
# every 10 ms across the first look, which starts 300 ms after dual watch goes on.
lookb() { rec="(145500000|446000000) -?[0-9]+ [0-9]+\|"
  if printf '%s' "$1" | grep -Eq "^($rec){$2}\$"; then printf '%s' "$1" | grep -o "446000000 [^|]*|" | wc -l; else echo bad; fi; }
for spec in "ctcss 885 -60 50 40" "dcs 32791 -60 70 60" "quiet 885 -128 20 6" "plain 0 -60 20 20"; do
  set -- $spec; nm=$1; rt=$2; db=$3; n=$4; expected=$5
  S=$(i=0; while [ $i -lt $n ]; do printf 't:10 rfhz '; i=$((i+1)); done)
  v=$(lookb "$(run "t:100 vfo:145500000 $DUAL bchan:446000000,$rt st:0,446000000,$db t:290 $S")" $n)
  check "  side B look $nm: samples of $n" "$v" "$expected"
done
check "SSTV left: the channel it was on (bug 29)"   "$(run "t:100 zone:0 open:243 t:100 back t:100 rvab")" "0 2M CALL 146520000 0 sq4 / 70CM CALL $B 0 t0|"
# 1.8 (#188): APRS is decoded with dual watch on while the radio sits on the APRS frequency (side A busy, so no look at B)
check "APRS decoder route with dual watch on APRS" "$(run "t:200 vfo:144390000 $DUAL st:0,144390000,-60 t:1500 route")" "1|"
# 1.8 (#188): and the battery saver does not nap while APRS packets are listened for on the APRS frequency
check "no nap with APRS listened for" "$(run "t:200 set:48,1 vfo:144390000 t:12000 nap")" "0|"
[ $fails -eq 0 ] && echo "dual_test: all passed" || echo "dual_test: $fails failed"
exit $fails
