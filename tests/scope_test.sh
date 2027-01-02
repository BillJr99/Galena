#!/bin/sh
# Apps that own the receiver must give it back when the user leaves them. Back goes through
# app_leave(), which always did. Leaving by a key that jumps straight to Home (SK2 = Scan, the FM
# button's home branch) is pi-tmp11's app_state_leave, branch pi-tmp11/app-leave, not covered here.
# A transmission stops the sweep: it must stay stopped, not look live afterwards.
# "p25state" prints the frequency the receiver is tuned to as its second field.
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_FLASH=/nonexistent $sim "$1" build/scope_test.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
tuned() { printf '%s' "$1" | awk -F'|' '{ for (i = 1; i < NF; i++) { split($i, a, " "); printf "%s", a[2]; if (i < NF - 1) printf " " } }'; }
SCOPE=201; APRS=207; CALL=226		# ui_demo_open: an app by its number (1 Scope, 7 APRS, 26 Call)

check "Scope: Back stops the sweep" "$(tuned "$(run "t:100 vfo:146520000 open:$SCOPE t:500 back t:500 p25state")")" "146520000"
check "APRS: Back restores the VFO" "$(tuned "$(run "t:100 vfo:146520000 open:$APRS t:500 back t:500 p25state")")" "146520000"
frozen() { run "t:100 vfo:146520000 open:$SCOPE t:500 scopepass pttdirect t:500 scopepass pttupdirect t:500 scopepass scopelive" | awk -F'|' '{ print ($1 == $2 && $2 == $3 && $4 == 0) ? "stopped" : "live" }'; }
check "Scope: a transmission stops the sweep and it stays stopped" "$(frozen)" "stopped"
echo "$n checks, $fails failed"; [ $fails = 0 ]
