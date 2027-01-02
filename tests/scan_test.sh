#!/bin/sh
# The scan on the PC (needs build/sim): which channels it visits, in which order. "quiet": nothing on the air, so it
# moves on every 20 ms; "who" prints the channel the radio is on. SIM_POKE: v1 squelch 4, x211 the Scan setting
# (0 this zone, 1 my zones, 2 all zones), x227 the WaveX zone hidden, m<slot> a memory.
sim=${SIM:-build/sim}; fails=0; n=0
steps() { s=""; i=0; while [ $i -lt $1 ]; do s="$s t:20 who"; i=$((i+1)); done; echo "$s"; }
P="v0=0,v1=4,x254=3"; M="m0=146520000,m5=446000000,m9=147000000"
run() { SIM_FLASH=/nonexistent SIM_POKE="$1" $sim "$2" build/scan_test.rgb565; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }
W="2M CALL|70CM CALL|APRS|ISS VOICE|MURS 1|MURS 2|MURS 3|MURS 4|MURS 5|MARINE 16|AIR GUARD|"
check "Back stops a searching scan back on the channel it started on" "$(run "$P" "quiet # t:80 hz back t:80 hz")" "151820000s|146520000|"
check "# stops a searching scan back on the channel it started on" "$(run "$P" "quiet # t:80 # t:80 hz")" "146520000|"
check "Back with no scan running changes nothing" "$(run "$P" "quiet t:80 hz back t:80 hz")" "146520000|146520000|"
check "this zone: the WaveX zone round, its NOAA channels left out" "$(run "$P" "quiet # who $(steps 12)")" "${W}2M CALL|70CM CALL|"
check "my zones: on from the WaveX zone into the Memories, and round them" "$(run "$P,x211=1,$M" "quiet # $(steps 16)" | cut -d'|' -f9-)" "MARINE 16|AIR GUARD|M0|M5|M9|M0|M5|M9|"
check "my zones with nothing of yours: the zone you are in" "$(run "$P,x211=1" "quiet # $(steps 13)" | cut -d'|' -f9-)" "MARINE 16|AIR GUARD|2M CALL|70CM CALL|APRS|"
check "all zones: the WaveX zone, the Memories, and round again" "$(run "$P,x211=2,$M" "quiet # $(steps 16)" | cut -d'|' -f9-)" "MARINE 16|AIR GUARD|M0|M5|M9|2M CALL|70CM CALL|APRS|"
check "all zones, the WaveX zone hidden: not gone back into" "$(run "$P,x211=2,x227=1,$M" "quiet # $(steps 16)" | cut -d'|' -f9-)" "MARINE 16|AIR GUARD|M0|M5|M9|M0|M5|M9|"
check "downwards: the last channel of the last zone first" "$(run "$P,x211=1,$M" "quiet # down who t:20 who t:20 who t:20 who")" "M9|M5|M0|M9|"
check "* once: out until the radio is switched off; the others go on" "$(run "$P,x211=1,$M" "quiet # down who t:20 who * who t:20 who t:20 who")" "M9|M5|M0|M9|M0|"
check "* twice: out for good (still out after the scan is stopped and started)" "$(run "$P,x211=1,$M" "quiet # down who t:20 who * * # # who t:20 who t:20 who t:20 who")" "M9|M5|2M CALL|M9|M0|M9|"
check "the scan holds a channel for 20 ms, not longer" "$(run "$P" "quiet # who t:10 who t:20 who")" "2M CALL|2M CALL|70CM CALL|"
check "Back while held on a signal stays there" "$(run "$P" "quiet st:0,446000000,-60 # t:20 t:20 who back t:20 who")" "70CM CALL|70CM CALL|"
check "4 in the channel list puts a NOAA channel back in" "$(run "$P" "quiet open:5 down down down down 4 back back back # who $(steps 5)")" "2M CALL|70CM CALL|APRS|ISS VOICE|NOAA 1|MURS 1|"
# 1.5 (Discord: encrypted P25 traffic): a P25 call that turns out encrypted doesn't hold the scan; one in the clear does.
# The VFO in P25 on a signal; "hz" prints its frequency (s: scanning); p25enc:<algorithm> as the call's sync gives it
V="vfo:156000000 vfomode:3 quiet st:0,156000000,-60 t:500 # t:500 hz p25call:100 t:500 hz"
check "P25 scan: an encrypted call is passed over" "$(run "$P" "$V p25enc:132 t:40 hz")" "156000000s|156000000s|156002500s|"
check "P25 scan: a call in the clear holds it" "$(run "$P" "$V p25enc:128 t:40 hz t:4000 hz")" "156000000s|156000000s|156000000s|156000000s|"
# 1.7 (#178): a new frequency forgets a finished protected call. The simulator stub must clear p25.prot like src/p25.c.
check "P25 reset: a protected call is forgotten on a new frequency" "$(run "$P" "vfo:156000000 vfomode:3 quiet p25prot")" "0 0|"
check "P25 scan: no call found, on after 3 s (as before)" "$(run "$P" "vfo:156000000 vfomode:3 quiet st:0,156000000,-60 t:500 # t:500 hz t:2000 hz t:1000 hz")" "156000000s|156000000s|156002500s|"
CC="vfo:146520000 vfomode:3 quiet t:500 open:200"
check "P25 follow still takes a grant" "$(run "$P" "$CC 0 p25grant t:100 p25state")" "1 146600000 1 0 0|"
check "P25 monitor stays put through a grant and loss, then recovers" "$(run "$P" "$CC 6 p25grant t:100 p25state t:4000 p25state p25grant t:100 p25state")" "1 146520000 1 0 0|1 146520000 1 0 1|1 146520000 2 0 0|"
check "P25 follow rotates between systems" "$(run "$P" "$CC 0 p25systems t:6000 p25state")" "1 146700000 0 0 1|"
check "P25 monitor ignores system rotation and exits" "$(run "$P" "$CC 6 p25systems t:6000 p25state 6 t:100 p25state")" "1 146520000 0 0 1|0 146520000 0 0 0|"
check "P25 monitor leaves no grant for the next session" "$(run "$P" "$CC 6 p25grant t:100 6 0 t:100 p25state")" "1 146520000 0 0 0|"
check "P25 monitor cannot interrupt a call being followed" "$(run "$P" "$CC 0 p25grant t:100 6 t:100 p25state")" "1 146600000 1 0 0|"
# Con+ (experimental): P25 "My group" must not become the P25 monitor, and Con+ needs a DMR control channel.
check "P25 My group is not monitor" "$(run "$P" "$CC set:24,2 p25mon")" "0|"
check "P25 monitor is monitor" "$(run "$P" "$CC 6 p25mon")" "1|"
check "Con+ refused on P25" "$(run "$P" "$CC set:24,3 trunk")" "0|"
check "Con+ refused on NXDN" "$(run "$P" "vfo:146520000 vfomode:2 quiet t:500 set:24,3 trunk")" "0|"
# M2: both Con+ modes carry the channel's talk group into the filter (the packed row reads row|stored|filter).
check "Con+ listen keeps the group filter" "$(run "$P" "t:100 set:0,1 t:200 set:24,3 trunk")" "66307|"
check "Con+ follow keeps the group filter" "$(run "$P" "t:100 set:0,1 t:200 set:24,4 trunk")" "66564|"
# Capacity Plus and XPT: same DMR-only rule, and both keep the channel's talk group in the filter.
check "CP refused on P25" "$(run "$P" "$CC set:24,5 trunk")" "0|"
check "XPT refused on P25" "$(run "$P" "$CC set:24,7 trunk")" "0|"
check "CP listen keeps the group filter" "$(run "$P" "t:100 set:0,1 t:200 set:24,5 trunk")" "66821|"
check "CP follow keeps the group filter" "$(run "$P" "t:100 set:0,1 t:200 set:24,6 trunk")" "67078|"
check "XPT listen keeps the group filter" "$(run "$P" "t:100 set:0,1 t:200 set:24,7 trunk")" "67335|"
check "XPT follow keeps the group filter" "$(run "$P" "t:100 set:0,1 t:200 set:24,8 trunk")" "67592|"
# M1: learned[] holds one mode class's repeater table; switching classes forgets it.
check "CP's repeaters are forgotten when Tier III starts" "$(run "$P" "vfomode:1 t:100 set:24,6 t:200 set:24,1 t:200 learn")" "0|"
check "CP's repeaters are forgotten when Con+ starts" "$(run "$P" "vfomode:1 t:100 set:24,6 t:200 set:24,3 t:200 learn")" "0|"
# M2: a listener stays on its tuned repeater; hunting would judge another repeater's colour code.
check "CP listen stays on the tuned repeater" "$(run "$P" "vfomode:1 set:24,5 t:6000 captune")" "0|"
check "XPT listen stays on the tuned repeater" "$(run "$P" "vfomode:1 set:24,7 t:21000 captune")" "0|"
# H3: a follow mode must take the talk-group filter with it from the first moment.
check "Con+ follow sets the filter before it starts" "$(run "$P" "t:100 set:0,1 t:200 set:24,4 tfltok")" "1|"
check "CP follow sets the filter before it starts" "$(run "$P" "t:100 set:0,1 t:200 set:24,6 tfltok")" "1|"
check "XPT follow sets the filter before it starts" "$(run "$P" "t:100 set:0,1 t:200 set:24,8 tfltok")" "1|"
echo "$n checks, $fails failed"; [ $fails = 0 ]
