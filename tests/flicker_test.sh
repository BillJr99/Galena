#!/bin/sh
# Copyright (C) 2026 Manuel - EA7JRS. SPDX-License-Identifier: GPL-3.0-or-later
# Issue #74: the screens that change by themselves (each second or so) must not clear a part before drawing it again;
# the panel has no frame buffer, so a cleared part shows as a blink. SIM_FLICKER counts the pixels a redraw sets to a
# colour they had neither before nor after. Needs build/sim (make sim).
sim=${SIM:-build/sim}; fails=0; n=0
check() { n=$((n+1)); got=$(SIM_FLASH=/nonexistent SIM_FLICKER=1 SIM_POKE="${3:-}" $sim "$2" build/flicker_test.rgb565 | tail -1)
	case "$got" in "flicker: 0 pixels"*) echo "ok   $1";; *) echo "FAIL $1: $got"; fails=$((fails+1));; esac; }
check "home, no GPS" "t:4000"
scroll="watchkeys up down down down down down down up up up up up"
check "Settings, scroll and wrap" "open:998 $scroll"
check "Settings submenu" "open:998 ok $scroll"
check "Tools, scroll and wrap" "open:18 $scroll"
check "Channels, scroll and wrap" "open:5 $scroll"
check "Zones, checked and unchecked" "open:4 watchkeys down up" "x26=1,m0=145500000"
check "home with a fix (the GPS card each second)" "gps t:4000"
check "home, transmitting and back" "PTT t:2000 PTTUP t:1500"
check "home, scanning" "# t:3000"
check "Radio check" "open:109 t:4000"
check "GPS, searching" "open:217 t:4000"
check "GPS with a fix" "gps open:217 t:4000"
check "P25 app" "gps open:200 t:3000"
check "Clock and stopwatch" "gps open:214 ok t:3000"
check "DMR check" "open:110 t:3000"
# 1.5: the compass page, Waypoints (a point saved 1 km away) and APRS My beacon
check "Compass" "gps open:217 down t:4000"
check "Waypoints with a point" "gps open:104 t:6000" "x230=64,x231=34,x232=62,x233=0,x234=180,x235=23,x236=143,x237=255"
check "APRS My beacon" "gps mycall open:207 t:1500 tap:2 t:4000"
check "Weather (NOAA)" "gps open:209 t:4000"
check "Hunt" "gps open:221 t:4000"
check "Hunt, fox mode" "gps open:221 t:300 tap:# t:3000"
check "Hunt with its list of finds" "gps open:221 t:16000 quiet st:0,446006250,-60 t:16000 st:0,462562500,-75 t:16000"
check "Signal graph" "gps open:223 t:4000"
check "S-meter" "gps open:231 t:4000"
check "Freq counter" "gps open:239 t:4000"
echo "$n checks, $fails failed"; [ $fails = 0 ]
