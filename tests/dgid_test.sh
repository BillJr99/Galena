#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Manuel - EA7JRS
# Each YSF channel its own DG-ID: a channel's talk group field (1-99) is the DG-ID sent when that channel is selected.
# Order: a DG-ID typed in Tools > Reflectors on this channel, then the channel's, then the one set in Reflectors, then as
# heard. "dgid" prints the DG-ID sent, where it comes from (0 as heard, 1 Reflectors, 2 the channel, 3 typed here) and the
# DG-ID of a WIRES-X command: 00 on a channel with its own (DGIdGateway keeps YSFGateway, WIRES-X, on DG-ID 0).
sim=${SIM:-build/sim}; fails=0
run() { SIM_FLASH=/nonexistent $sim "$1" build/dgid_test.rgb565 | tr -d '\n'; }
check() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
CH="ysfch:DA-CH,439500000,20 ysfch:Wien,438000000,91 ysfch:Local,438100000,0"
r=$(run "$CH sel:0,0 dgid"); check "DA-CH selected: its DG-ID 20" "$r" "20 2 0|"
r=$(run "$CH sel:0,0 sel:0,1 dgid"); check "then Wien: 91" "$r" "91 2 0|"
r=$(run "$CH sel:0,2 dgid"); check "a channel with none: as heard" "$r" "0 0 0|"
r=$(run "$CH xs:40,8 sel:0,2 dgid"); check "  or the one set in Reflectors (07)" "$r" "7 1 7|"
r=$(run "$CH xs:40,8 sel:0,0 dgid"); check "the channel's beats Reflectors" "$r" "20 2 0|"
r=$(run "$CH sel:0,0 dgtype:33 dgid"); check "typed on this channel: it wins" "$r" "33 3 33|"
r=$(run "$CH sel:0,0 dgtype:33 sel:0,1 dgid"); check "  another channel: its own again" "$r" "91 2 0|"
r=$(run "$CH sel:0,0 dgtype:33 sel:0,1 sel:0,0 dgid"); check "  and back: the channel's, the typed one gone" "$r" "20 2 0|"
r=$(run "$CH sel:0,0 vfo:438500000 dgid"); check "the VFO: as before (as heard)" "$r" "0 0 0|"
[ $fails = 0 ] && echo "DG-ID: all passed" || { echo "DG-ID: $fails failed"; exit 1; }
