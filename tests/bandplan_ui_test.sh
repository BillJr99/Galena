#!/bin/sh
# The band-plan note on the home screen (src/ui.c plan_note; src/bandplan.c): a frequency and mode that
# do not fit their IARU Region 2 segment show the two lines, one that fits shows none, and the text fits
# the screen. Region 2 is the default (no GPS, time zone 0). Needs build/sim (make sim).
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_FLASH=/nonexistent $sim "$1" build/bandplan_ui_test.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }

# 146.520 FM simplex is the Region 2 simplex channel: it fits, so no note.
check "a fitting FM simplex shows no note" \
  "$(run "vfo:146520000 set:0,0 t:100 plannote")" "|"
# 144.100 is the Region 2 CW / SSB / weak-signal segment: FM voice does not fit, two lines.
check "a non-fitting FM frequency shows the two lines" \
  "$(run "vfo:144100000 set:0,0 t:100 plannote")" \
  "CW / SSB / weak signal segment|Not for FM voice in Region 2|"
# 144.390 is the Region 2 data segment: digital voice does not fit.
check "a non-fitting digital mode shows the two lines" \
  "$(run "vfo:144390000 set:0,1 t:100 plannote")" \
  "Data segment (APRS 144.390)|Not for digital voice in Region 2|"
# The note text fits the 240-pixel screen, including the widest segment name in the table
# (Region 3's narrowband digimode slice).
w=$(run "vfo:144100000 set:0,0 t:100 planfit" | tr -dc '0-9')
check "the note text fits the screen" "$([ "$w" -le 240 ] && echo yes || echo no)" "yes"
w3=$(run "set:70,3 vfo:144010000 set:0,0 t:100 planfit" | tr -dc '0-9')
check "the widest segment name fits the screen" "$([ "$w3" -le 240 ] && echo yes || echo no)" "yes"
echo "$n checks, $fails failed"; [ $fails = 0 ]
