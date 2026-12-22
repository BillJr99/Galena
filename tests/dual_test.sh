#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Manuel - EA7JRS
# Dual watch on the PC (needs build/sim; GitHub bugs 25 and 29, point 31): when side B is heard, B's whole state goes
# on the receiver (its decoder, tone and squelch), also with a DMR side in use or a DMR B; B is kept 5 s after it goes
# quiet; PTT and any key bring side A back. "rvab" prints dual watch (0 off, 1 on, 2 B on the receiver), the side on
# the receiver (name, Hz, mode, squelch) and the other one (name, Hz, mode, receive tone); "rfhz" the receiver's
# frequency, the mode and transmitting.
sim=${SIM:-build/sim}; fails=0
run() { SIM_FLASH=/nonexistent $sim "$1" /tmp/dual_test.rgb565 | tr -d '\n'; }
runc() { SIM_CODEC=1 SIM_FLASH=/nonexistent $sim "$1" /tmp/dual_test.rgb565 | tr -d '\n'; }	# DMR: no call made up
check() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
last() { echo "$1" | awk -F'|' '{ print $(NF-1) "|" }'; }
DUAL="open:213 ok open:-1"	# the DUAL app, OK: dual watch on, home
B=462562500			# side B to start: GMRS 1

check "B heard: B's state on the receiver"          "$(run "t:100 vfo:145500000 $DUAL st:0,$B,-60 t:1000 rvab")" "2 GMRS 1 $B 0 sq4 / VFO 145500000 0 t0|"
check "  B kept 5 s after it goes quiet"            "$(last "$(run "t:100 vfo:145500000 $DUAL st:0,$B,-60 t:1000 st:0,$B,-128 t:4000 rvab")")" "2 GMRS 1 $B 0 sq4 / VFO 145500000 0 t0|"
check "  then side A again"                         "$(last "$(run "t:100 vfo:145500000 $DUAL st:0,$B,-60 t:1000 st:0,$B,-128 t:5500 rvab")")" "1 VFO 145500000 0 sq4 / GMRS 1 $B 0 t0|"
check "  a key: side A again, and the key acts there" "$(run "t:100 vfo:145500000 $DUAL st:0,$B,-60 t:500 up t:20 rvab")" "1 VFO 145512500 0 sq4 / GMRS 1 $B 0 t0|"
check "  PTT: talks on side A"                      "$(run "t:100 vfo:145500000 $DUAL st:0,$B,-60 t:500 PTT t:200 rfhz")" "145500000 0 1|"
check "DMR in use, quiet: B (FM) looked at and heard (bug 25)" "$(runc "t:100 vfo:145500000 vfomode:1 $DUAL t:2000 st:0,$B,-60 t:1500 rvab")" "2 GMRS 1 $B 0 sq4 / VFO 145500000 1 t0|"
check "  a DMR call on side A: B left alone"        "$(run "t:100 vfo:145500000 vfomode:1 $DUAL t:2000 st:0,$B,-60 t:1500 rvab")" "1 VFO 145500000 1 sq4 / GMRS 1 $B 0 t0|"
check "B on DMR: a call there, B's DMR decoder on it" "$(run "t:100 vfo:145500000 tap:* t:100 vfo:438000000 set:0,1 tap:* t:100 $DUAL st:0,438000000,-60 t:1500 rfhz")" "438000000 1 0|"
check "B on DMR: a carrier, no call: side A after 1.5 s" "$(last "$(runc "t:100 vfo:145500000 tap:* t:100 vfo:438000000 set:0,1 tap:* t:100 $DUAL st:0,438000000,-60 t:1000 rvab t:1000 rvab")")" "1 VFO 145500000 0 sq4 / VFO 438000000 1 t0|"
check "SSTV left: the channel it was on (bug 29)"   "$(run "t:100 zone:0 open:243 t:100 back t:100 rvab")" "0 2M CALL 146520000 0 sq4 / GMRS 1 $B 0 t0|"
[ $fails -eq 0 ] && echo "dual_test: all passed" || echo "dual_test: $fails failed"
exit $fails
