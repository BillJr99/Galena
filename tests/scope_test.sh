#!/bin/sh
# Apps that own the receiver must give it back when the user leaves them by any path, not only Back.
# Scope owns its sweep (like Hunt) and the APRS app owns its frequency and decoder. open_app() had no
# leave case for them, so switching straight to another app (Settings > SK2 key, or open:<n>) left the
# receiver sweeping or on the APRS frequency. Back goes through app_leave(), which always did.
# "p25state" prints the frequency the receiver is tuned to as its second field.
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_FLASH=/nonexistent $sim "$1" build/scope_test.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
tuned() { printf '%s' "$1" | awk -F'|' '{ for (i = 1; i < NF; i++) { split($i, a, " "); printf "%s", a[2]; if (i < NF - 1) printf " " } }'; }
SCOPE=201; APRS=207; CALL=226		# ui_demo_open: an app by its number (1 Scope, 7 APRS, 26 Call)

check "Scope: Back stops the sweep" "$(tuned "$(run "t:100 vfo:146520000 open:$SCOPE t:500 back t:500 p25state")")" "146520000"
a=$(tuned "$(run "t:100 vfo:146520000 open:$SCOPE t:500 open:$CALL t:500 p25state")")
b=$(tuned "$(run "t:100 vfo:146520000 open:$SCOPE t:500 open:$CALL t:1000 p25state")")
check "Scope: switching to another app stops the sweep (now)" "$a" "146520000"
check "  and it stays there" "$b" "146520000"
check "APRS: Back restores the VFO" "$(tuned "$(run "t:100 vfo:146520000 open:$APRS t:500 back t:500 p25state")")" "146520000"
check "APRS: switching to another app restores the VFO" "$(tuned "$(run "t:100 vfo:146520000 open:$APRS t:500 open:$CALL t:500 p25state")")" "146520000"
echo "$n checks, $fails failed"; [ $fails = 0 ]
