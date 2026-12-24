#!/bin/sh
# The Pager app tunes the receiver to a pager frequency and takes the flat audio (src/ui.c:2805). Back goes through
# app_leave(), which restores the channel and stops the decoder (src/ui.c:3356). Switching straight to another app
# goes through open_app(), which has no A_PAGER case, so the receiver stays on the pager frequency with the pager
# decoder running. "p25state" prints the frequency the receiver is tuned to as its second field.
# Needs build/sim.
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_FLASH=/nonexistent $sim "$1" build/pager_test.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
tuned() { printf '%s' "$1" | awk -F'|' '{ for (i = 1; i < NF; i++) { split($i, a, " "); printf "%s", a[2]; if (i < NF - 1) printf " " } }'; }
PAGER=212; CALL=226		# ui_demo_open: an app by its number (12 Pager, 26 Call)

# Back leaves through app_leave(), which restores the channel: the receiver is back on the VFO
check "Back restores the channel" "$(tuned "$(run "t:100 vfo:146520000 open:$PAGER t:500 back t:500 p25state")")" "146520000"
# Switching straight to another app must restore it too: the tuned frequency is sampled twice, 500 ms apart
a=$(tuned "$(run "t:100 vfo:146520000 open:$PAGER t:500 open:$CALL t:500 p25state")")
b=$(tuned "$(run "t:100 vfo:146520000 open:$PAGER t:500 open:$CALL t:1000 p25state")")
check "switching to another app restores the channel (now)" "$a" "146520000"
check "  and it stays there" "$b" "146520000"
echo "$n checks, $fails failed"; [ $fails = 0 ]
