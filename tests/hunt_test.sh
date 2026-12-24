#!/bin/sh
# Hunt owns its sweep (src/ui.c:1586): leaving the app must stop the scope. hunt_tick only runs while Hunt is open,
# but scope_start() leaves scope_on set and open_app() has no A_HUNT case, so switching straight from Hunt to another
# app (Settings > SK2 key, or the test hook open:<n>) leaves the receiver sweeping and muted. Back goes through
# app_leave(), which does stop it. "p25state" prints the frequency the receiver is tuned to as its second field.
# Needs build/sim.
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_FLASH=/nonexistent $sim "$1" build/hunt_test.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
tuned() { printf '%s' "$1" | awk -F'|' '{ for (i = 1; i < NF; i++) { split($i, a, " "); printf "%s", a[2]; if (i < NF - 1) printf " " } }'; }
HUNT=221; CALL=226		# ui_demo_open: an app by its number (21 Hunt, 26 Call)

# Back leaves through app_leave(), which stops the scope: the receiver is back on the VFO
check "Back stops the sweep" "$(tuned "$(run "t:100 vfo:146520000 open:$HUNT t:500 back t:500 p25state")")" "146520000"
# Switching straight to another app must stop it too: the tuned frequency is sampled twice, 500 ms apart
a=$(tuned "$(run "t:100 vfo:146520000 open:$HUNT t:500 open:$CALL t:500 p25state")")
b=$(tuned "$(run "t:100 vfo:146520000 open:$HUNT t:500 open:$CALL t:1000 p25state")")
check "switching to another app stops the sweep (now)" "$a" "146520000"
check "  and it stays there" "$b" "146520000"
echo "$n checks, $fails failed"; [ $fails = 0 ]
