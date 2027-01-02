#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# The WIRES-X room list and the shared dvmem owner (needs build/sim).
# SIM_DV_OWNER (or the dvo:<name>@<tick> token) sets another owner; dvr prints
# "<owner> <sum of the room-list bytes>" so a test can see that nothing was
# written into another owner's RAM.
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_FLASH=/nonexistent $sim "$1" build/wxlist_owner_test.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }
YSF="mycall ysfch:YXSF,434600000,0"
# another owner before opening: the app takes the shared RAM and works
check "M17 owner before open: the list opens" "$(run "$YSF dvo:m17@0 open:106 dvr")" "5 0|"
check "P25 owner before open: the list opens" "$(run "$YSF dvo:p25@0 open:106 dvr")" "5 0|"
check "DSTAR owner before open: the list opens" "$(run "$YSF dvo:dstar@0 open:106 dvr")" "5 0|"
# the owner is taken while the list is on screen: the bytes must be the same 20 ticks later
REF=$(SIM_FLASH=/nonexistent $sim "$YSF open:106 tap:p1 t:5000 dvo:m17@5 dvr" build/w.rgb565 2>/dev/null | tr -d '\n')
NOW=$(SIM_FLASH=/nonexistent $sim "$YSF open:106 tap:p1 t:5000 dvo:m17@5 ticks:20 dvr" build/w.rgb565 2>/dev/null | tr -d '\n')
check "owner taken: no byte written after the switch" "$NOW" "$REF"
# loss, then one P2 (leaves the list), then P1 from the node page retakes it
check "P2 leaves the list, the next P1 retakes from room 1" \
  "$(run "$YSF open:106 tap:p1 t:5000 dvo:m17@0 tap:p2 t:300 dvr tap:p1 t:5000 dvr")" "1 1|5 1|"
check "TETRA: wiresx_open refuses, bytes unchanged" "$(run "$YSF open:106 wopen:tetra dvr")" "4|4 0|"
check "empty list drawn once while the answer is pending" "$(run "$YSF open:106 tap:p1 t:500 wxd ticks:20 wxd")" "1|2|"
echo "$n checks, $fails failed"
exit $fails
