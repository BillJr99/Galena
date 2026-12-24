#!/bin/sh
# A SAME header for you while an alert already plays (src/weather.inc:297): the alert screen must come back, not just
# be painted over whatever screen is open. wxalert_draw() paints but sets no screen or app_id, and wxalert_tick only
# enters the alert on its off->on edge, so after the user leaves the alert screen a new matching header leaves the
# radio on the old app while alerting. "wxastate" is the screen, the app on it, and whether an alert plays.
# The 13 s wait is the decoder's own "a new alert" window: three copies within 12 s are one header.
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_FLASH=/nonexistent $sim "$1" build/hunt_test.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
TOR="same:ZCZC-WXR-TOR-036047-036081+0030-3451405-KOKX/NWS-"
SVR="same:ZCZC-WXR-SVR-036047-036081+0030-3451405-KOKX/NWS-"

# a matching header opens the alert screen (S_APP, A_WXALERT, alert on)
check "a matching SAME header raises the alert screen" "$(run "$TOR t:200 wxastate")" "4 41 1|"
# leaving it with SK2 held (its hold job opens the Text app) keeps the alert playing
check "leaving the alert screen keeps the alert" "$(run "$TOR t:200 set:56,12 hold:sk2 t:200 wxastate")" "4 16 1|"
# a new alert after the decoder's repeat window puts the alert screen back, not a paint behind the Text app
check "a new alert re-enters the alert screen" "$(run "$TOR t:200 set:56,12 hold:sk2 t:200 samequiet:20 $SVR t:200 wxastate")" "4 41 1|"
echo "$n checks, $fails failed"; [ $fails = 0 ]
