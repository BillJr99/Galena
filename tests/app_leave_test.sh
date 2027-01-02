#!/bin/sh
# App leave: Quick settings (back comes back to the same app with its state open), SK2 = Scan,
# the FM button's home branch and an incoming private call must leave the receiver as it was.
# Each exit is compared with the same exit on the same baseline without the app, so any leftover
# frequency, mode, decoder mask, SSDV baud or call target shows as a mismatch.
# Needs build/sim.
sim=${SIM:-build/sim}; fails=0; n=0; out=build/app_leave.rgb565
run() { SIM_FLASH=/nonexistent SIM_CODEC=1 "$sim" "$1" "$out" 2>/dev/null; }
lastf() { printf '%s\n' "$1" | awk -F'|' '{for (i=NF;i>0;i--) if ($i != "") {print $i; exit}}'; }
st() { lastf "$(run "$1 rstate")"; }
scr() { lastf "$(run "$1 scr")"; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got [$2], want [$3]"; fails=$((fails+1)); fi; }

P="vfomode:1"

while read -r name id setup; do
	[ -z "$name" ] && continue
	openst=$(st "$P $setup")
	# Quick settings comes back to the same app, and its receiver state is open again
	check "$name QS back returns to the app" "$(scr "$P $setup qset qback")" "4 $id"
	if [ "$name" = VOR ] || [ "$name" = GW ]; then
		qsexp=$(st "$P ${setup%% *} qset qback")	# a fresh entry of the app
	else
		qsexp=$openst
	fi
	check "$name QS state is open again" "$(st "$P $setup qset qback")" "$qsexp"
	# The other three exits leave nothing behind, next to the same exit without the app
	check "$name SK2 scan leaves no trace" "$(st "$P $setup sk2v:3")" "$(st "$P sk2v:3")"
	check "$name FM button home leaves no trace" "$(st "sk2 back $P $setup sk2")" "$(st "sk2 back $P sk2")"
	check "$name incoming call leaves no trace" "$(st "$P $setup callin run:1")" "$(st "$P callin run:1")"
done <<'APPS'
SSTV 43 open:243
SCOPE 1 open:201
PAGER 12 open:212
APRS 7 open:207
VOR 38 open:238 vortune:0
FCOUNT 39 open:239
SSDV 46 open:246
GW 45 open:245 gwparrot:1
APPS

# A private call while the keys are locked is recorded but does not tear down or take the screen;
# when the lock clears it takes the screen with the old app's state already put back.
check "locked call keeps the app and its state" "$(st "$P open:243 klock:1 callin run:1")" "$(st "$P open:243")"
check "locked call waits on the app screen" "$(scr "$P open:243 klock:1 callin run:1")" "4 43"
check "unlocked call takes the screen with the state back" "$(st "$P open:243 klock:1 callin run:1 klock:0 run:1")" "$(st "$P callin run:1")"
check "unlocked call shows the Call app" "$(scr "$P open:243 klock:1 callin run:1 klock:0 run:1")" "4 26"

echo "$n checks, $fails failed"
[ $fails = 0 ]
