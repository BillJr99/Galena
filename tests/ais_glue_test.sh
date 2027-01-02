#!/bin/sh
# Tools > Ships AIS glue: the app opens the receiver on the right channel, the wide tap stays up, a ship
# heard is kept in the list, P1/P2 switch the channels, Both retunes itself, another receiver's bytes in
# the shared RAM do not poison it, every sender is refused while the screen is open, and leaving puts the
# receiver back. Needs build/sim, build/ais_gen and build/ais_capture.bin.
sim=${SIM:-build/sim}; fails=0; n=0; out=build/ais_glue.rgb565
run() { SIM_FLASH=/nonexistent SIM_CODEC=1 "$sim" "$1" "$out" 2>/dev/null; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got [$2], want [$3]"; fails=$((fails+1)); fi; }

# 1. the fake tap off: the app opens, says so, nothing listens
check "tap off: the app opens and refuses" "$(run "aisfake:0 aisopen aistap")" "|0 1 0|"

# 2. tap on: the app opens and the tap is opened last, after the retune closed it
r=$(run "aisfake:1 aisopen aistap")
check "tap on: listening" "$r" "OCO|1 0 0|"

# 3. a made-up ship arrives and joins the list by MMSI and name
r=$(run "aisfake:1 aisopen aisfeed:build/ais_capture.bin aisrun:2000 aistap aislist")
check "a ship heard: one held" "$(echo "$r" | cut -d'|' -f2)" "1 0 1"
check "a ship heard: its MMSI and name" "$(echo "$r" | cut -d'|' -f3)" "366444444 TEST SHIP 1"

# 3b. a redraw (a toast expiring, any full draw) only draws: the ships stay; P1/P2 keeps them too
r=$(run "aisfake:1 aisopen aisfeed:build/ais_capture.bin aisrun:2000 run:3 aistap aislist")
check "redraw: still listening and the list survives" "$(echo "$r" | cut -d'|' -f2)" "1 0 1"
check "redraw: the ship is still there" "$(echo "$r" | cut -d'|' -f3)" "366444444 TEST SHIP 1"
r=$(run "aisfake:1 aisopen aisfeed:build/ais_capture.bin aisrun:2000 p1 aistap aislist")
check "P1: a channel change keeps the receiver and the ship" "$(echo "$r" | cut -d'|' -f2)" "1 0 1"
check "P1: the ship is still there" "$(echo "$r" | cut -d'|' -f3)" "366444444 TEST SHIP 1"

# 3c. a motion message's speed, course and heading stay with the ship
r=$(run "aisfake:1 aisopen aisfeed:build/ais_wide.bin aisrun:3000 aisfields")
check "motion: speed, course and heading kept" "$r" "1022 3599 200|"

# 4. P1 steps A -> B -> both -> A; Both retunes itself after the dwell
r=$(run "aisfake:1 aisopen p1 aishz p1 aishz p1 aishz")
check "P1: B, B (both on the one now on), A" "$r" "162025000|162025000|161975000|"
r=$(run "aisfake:1 aisopen p1 p1 aisrun:32000 aishz")
check "Both: the dwell retunes to the other channel" "$r" "161975000|"

# 5. another receiver's bytes left in dvmem: cleared on open, the ship still parses
r=$(run "aisdirty aisfake:1 aisopen aisfeed:build/ais_capture.bin aisrun:2000 aistap aislist")
check "dirty dvmem: cleared and listening" "$(echo "$r" | cut -d'|' -f2)" "1 0 1"
check "dirty dvmem: the ship is there" "$(echo "$r" | cut -d'|' -f3)" "366444444 TEST SHIP 1"

# 6. while the app is open, no sender keys
r=$(run "aisfake:1 aisopen aisblock")
check "app open: nothing keyed by any sender" "$(echo "$r" | cut -d'|' -f6)" "0"
check "app open: PTT refused" "$(echo "$r" | cut -d'|' -f1)" "0"
check "app open: the beacon refused" "$(echo "$r" | cut -d'|' -f2)" "Ships AIS receive only"
check "app open: a text and a position share refused" "$(echo "$r" | cut -d'|' -f4)-$(echo "$r" | cut -d'|' -f5)" "0-0"
r=$(run "aisfake:0 aisopen aisblock")
check "tap refused: PTT still refused" "$(echo "$r" | cut -d'|' -f1)" "0"
check "tap refused: the beacon still refused" "$(echo "$r" | cut -d'|' -f2)" "Ships AIS receive only"
r=$(run "aisfake:0 aisopen back aisown")
check "tap refused: leaving frees dvmem" "$r" "0|"

# 7. leaving puts the receiver back on what it found
r=$(run "vfo:146520000 aisfake:1 aisopen back aistap aishz")
check "leave: the tap is closed" "$(echo "$r" | cut -d'|' -f1)" "OCOC"
check "leave: nothing listens" "$(echo "$r" | cut -d'|' -f2)" "0 0 0"
check "leave: the receiver is as it was" "$(echo "$r" | cut -d'|' -f3)" "146520000"

# 7b. a scan that was running when the app opened comes back when it is left
r=$(run "vfo:146520000 scanon aisfake:1 aisopen back hz")
check "scan: the scan comes back on leaving" "$r" "146520000s|"

# 8. the AIS channels themselves are never transmitted, whatever the policy
for hz in 161975000 162025000 161970000 162030000; do
	check "$hz Hz is refused" "$(run "txhz:$hz")" "AIS channel: never transmitted|"
done

# 9. a screen change closes the app (Quick settings on SK2 hold, or a tool key): the tap goes down,
# nothing listens and the receiver comes back as it was
r=$(run "vfo:146520000 aisfake:1 aisopen aisfeed:build/ais_capture.bin aisrun:2000 open:998 run:1 aistap aishz aisown")
check "screen change: the tap is closed" "$(echo "$r" | cut -d'|' -f1)" "OCOC"
check "screen change: nothing listens" "$(echo "$r" | cut -d'|' -f2)" "0 0 0"
check "screen change: the frequency is back" "$(echo "$r" | cut -d'|' -f3)" "146520000"
check "screen change: dvmem is free" "$(echo "$r" | cut -d'|' -f4)" "0"

# 10. leaving puts the RF set-up back: an FM channel keeps its own bandwidth and AFC
r=$(run "vfo:146520000 aisfake:1 aisopen back rfdmr")
check "close: rf_dmr is off again" "$r" "0 0|"

# 11. the MMDVM hotspot cannot take the receiver while the app is open: it would key
r=$(run "aisfake:1 aisopen aishot:1,438800000")
check "hotspot: refused while AIS is open" "$r" "0|"
r=$(run "aishot:1,438800000")
check "hotspot: allowed with no app" "$r" "1|"

echo "$n checks, $fails failed"
[ $fails = 0 ]
