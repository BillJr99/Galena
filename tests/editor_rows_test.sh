#!/bin/sh
# The channel editor's per-mode rows (WaveX 1.7): the rows a channel shows depend on its mode, and stepping Mode
# rebuilds them. A YSF channel made by ysfch: is opened with # from the Channels app; "rows" prints each row as
# label=value|. Mode is stepped with P2 (next) and read again, so the walk needs no channel per mode.
sim=${SIM:-build/sim}; fails=0; n=0
P="v0=0,v1=4,x254=3"
run() { SIM_FLASH=/nonexistent SIM_POKE="$P" $sim "$1" build/editor_rows_test.rgb565 | tr -d '\n'; }
labels() { run "$1" | tr '|' '\n' | sed 's/=.*//' | tr '\n' ' ' | sed 's/ $//'; }
val() { run "$1" | tr '|' '\n' | grep "^$2=" | head -1 | cut -d= -f2-; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }

E="ysfch:YSF1,146520000,31 open:205 #"
M="down down down"	# Name, Receive, Transmit, Mode: the field P2 steps
# the channel starts in YSF: its own rows
check "YSF rows" "$(labels "$E rows")" "Name Receive Transmit Mode Voice DG-ID TX DG-ID RX Room Power Scan"
# P2 steps Mode round the ring; the rows are rebuilt each step
check "M17 rows" "$(labels "$E $M p2 rows")" "Name Receive Transmit Mode CAN Hear Talk to Reflector Power Scan"
check "D-STAR rows" "$(labels "$E $M p2 p2 rows")" "Name Receive Transmit Mode Route To (UR) Reflector Power Scan"
check "FM rows" "$(labels "$E $M p2 p2 p2 rows")" "Name Receive Transmit Mode Width RX tone TX tone Squelch Power Scan"
check "AM (RX) rows" "$(labels "$E $M p2 p2 p2 p2 rows")" "Name Receive Mode Width Squelch Scan"
check "SSB (RX) rows" "$(labels "$E $M p2 p2 p2 p2 p2 rows")" "Name Receive Mode Width Squelch Scan"
check "DMR rows" "$(labels "$E $M p2 p2 p2 p2 p2 p2 rows")" "Name Receive Transmit Mode Color code Timeslot Talk group Call RX list My ID Power Scan"
check "NXDN rows" "$(labels "$E $M p2 p2 p2 p2 p2 p2 p2 rows")" "Name Receive Transmit Mode RAN TX RAN Talk group Call RX list Hear My ID Power Scan"
check "P25 rows" "$(labels "$E $M p2 p2 p2 p2 p2 p2 p2 p2 rows")" "Name Receive Transmit Mode NAC TX NAC Talk group Call RX list Hear My ID Power Scan"
check "NXDN96 rows" "$(labels "$E $M p2 p2 p2 p2 p2 p2 p2 p2 p2 rows")" "Name Receive Transmit Mode RAN TX RAN Talk group Call RX list Hear My ID Power Scan"
check "dPMR rows" "$(labels "$E $M p2 p2 p2 p2 p2 p2 p2 p2 p2 p2 rows")" "Name Receive Transmit Mode Color code Talk to Call RX list Hear My ID Power Scan"
check "back to YSF" "$(labels "$E $M p2 p2 p2 p2 p2 p2 p2 p2 p2 p2 p2 rows")" "Name Receive Transmit Mode Voice DG-ID TX DG-ID RX Room Power Scan"
# the Mode row's own value follows the step
check "Mode value after one step" "$(val "$E $M p2 rows" Mode)" "M17"
check "Mode value at D-STAR" "$(val "$E $M p2 p2 rows" Mode)" "D-STAR"
# a typed value: P25's NAC (step to P25, Down to NAC, type 293 in hex)
check "typed NAC" "$(val "$E $M p2 p2 p2 p2 p2 p2 p2 p2 down ok 2 9 3 ok rows" NAC)" "293"
echo "$n checks, $fails failed"
[ $fails = 0 ]
