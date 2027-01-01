#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Manuel - EA7JRS
# DMR in Tools > Reflectors (src/gw.inc), as G4KLX's DMRGateway takes it, on the PC (needs build/sim): what a short
# private call goes to. "gwtx" prints the last destination sent, p for a private call. Rows on a DMR VFO: 0 DMR+
# reflector (1.7, PR #105), 1 Unlink (4000), 2 Link status (5000), 3 Parrot, 4 XLX reflector, 5 XLX module, 6 XLX
# status, 7 XLX unlink, 8 Gateway prefix. XLX:
# DMRGateway.ini's Base=64000 (Base+4000+nnn links XLXnnn, Base+1..26 module A..Z, Base unlinks, Base+1000 status).
sim=${SIM:-build/sim}; fails=0
dn() { i=0; s=""; while [ $i -lt $1 ]; do s="$s down"; i=$((i+1)); done; echo "$s"; }
run() { SIM_FLASH=/nonexistent SIM_POKE="v0=1,f=1,d=3136001" $sim "vfo:438500000 open:245 $1 gwtx" build/xlx_test.rgb565 | grep -o '|[0-9]*p*|' | tr -d '\n'; }
check() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
if [ -z "$VOICE_DIR" ]; then	# no AMBE voice in this build: the call that carries the command is refused
	echo "     the numbers sent: not run, they need the voice source (make VOICE_DIR=... test)"
	why() { SIM_FLASH=/nonexistent SIM_POKE="v0=1,f=1,d=3136001" $sim "vfo:438500000 open:245 $1 t:300 txst gwtx why" build/xlx_test.rgb565 | tr -d '\n'; }
	for r in 1 2 6 7; do check "row $r: refused, nothing sent" "$(why "$(dn $r) ok")" "0||0p|No AMBE voice in this build|"; done
	[ $fails = 0 ] && echo "xlx_test: all passed" || { echo "xlx_test: $fails failed"; exit 1; }
	exit 0
fi
check "unlink: 4000"                       "$(run "$(dn 1) ok")"             "|4000p|"
check "link status: 5000"                  "$(run "$(dn 2) ok")"             "|5000p|"
check "XLX950: 64000 + 4000 + 950 = 68950" "$(run "$(dn 4) ok 9 5 0 ok")"    "|68950p|"
check "XLX module B: 64002"                "$(run "$(dn 5) ok 2 2 ok")"      "|64002p|"
check "XLX module Z: 64026"                "$(run "$(dn 5) ok 9 9 9 9 ok")"  "|64026p|"
check "XLX status: 65000"                  "$(run "$(dn 6) ok")"             "|65000p|"
check "XLX unlink: 64000"                  "$(run "$(dn 7) ok")"             "|64000p|"
[ $fails = 0 ] && echo "xlx_test: all passed" || { echo "xlx_test: $fails failed"; exit 1; }
