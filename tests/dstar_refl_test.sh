#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Manuel - EA7JRS
# Tools > Reflectors on a D-STAR channel through a gateway: the reflector list (src/dstar_refl.h, DStarGateway's names
# and PA7LIM's BlueDV host lists) and the URCALL each pick sends ("REF030CL": six letters, the module, L).
# Rows: 0 Route (OK: Gateway), 4 Link reflector; in the list P2 steps REF > XRF > DCS, digits jump, OK picks, OK links.
sim=${SIM:-build/sim}; fails=0
dn() { i=0; s=""; while [ $i -lt $1 ]; do s="$s down"; i=$((i+1)); done; echo "$s"; }
run() { SIM_FLASH=/nonexistent SIM_POKE="v0=8,f=1" $sim "mycall vfo:438500000 open:245 t:300 ok t:200 $(dn 4) ok t:300 $1 ok t:300 ok t:300 dstartx" build/dstar_refl_test.rgb565 | tail -c 40 | grep -o '|[A-Z0-9 ]*|$' | tr -d '|'; }
check() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2', want '$3'"; fails=$((fails+1)); fi; }
if [ -z "$VOICE_DIR" ]; then	# no AMBE voice in this build: the transmission that carries the command is refused
	echo "     the URCALL sent: not run, it needs the voice source (make VOICE_DIR=... test)"
	got=$(SIM_FLASH=/nonexistent SIM_POKE="v0=8,f=1" $sim "mycall vfo:438500000 open:245 t:300 ok t:200 $(dn 4) ok t:300 0 3 0 ok t:300 ok t:300 txst dstartx why" build/dstar_refl_test.rgb565 | tr -d '\n')
	check "REF030 module C: refused, nothing sent" "$got" "0|||No AMBE voice in this build|"
	[ $fails -eq 0 ] && echo "dstar_refl_test: all passed" || { echo "dstar_refl_test: $fails failed"; exit 1; }
	exit 0
fi
check "REF030 module C: digits jump to it"            "$(run '0 3 0')"                "REF030CL"
check "XRF117 (only in PA7LIM's DExtra list)"          "$(run 'p2 1 1 7')"             "XRF117CL"
check "DCSARR: a lettered DCS reflector, after DCS999" "$(run "p2 p2 9 9 $(dn 13)")"   "DCSARRCL"
[ $fails -eq 0 ] && echo "dstar_refl_test: all passed" || { echo "dstar_refl_test: $fails failed"; exit 1; }
