#!/bin/sh
# Mode detection (src/ui.c:4175) owns SET_MODE while it runs: after Hunt finds a frequency and OK starts it, a mode,
# frequency or app change, or PTT, must cancel it. Otherwise detect_try() keeps rewriting the mode and detect_tick()
# reports its result on a frequency the user left, or during a transmission. "detstate" is the detection index (-1 idle).
# SIM_CODEC=1 turns the sim's made-up DMR call off, so detection runs through its modes instead of stopping at DMR.
# The station is 446.00625: Hunt's last settled 2500 Hz pass puts it within 1250 Hz, on 446.005000.
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_FLASH=/nonexistent SIM_CODEC=1 $sim "$1" build/hunt_test.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
HUNT=221; SET=998		# ui_demo_open: an app by its number (21 Hunt, 998 Settings)
start="t:100 vfo:446000000 open:$HUNT quiet st:0,446006250,-60 t:50000 ok"

# a mode change cancels detection: det_i goes idle, the mode stays the one the user picked
check "a manual mode change stops detection" "$(run "$start t:200 set:0,0 t:700 detstate rfhz")" "-1|446005000 0 0|"
# a frequency change cancels it: the mode stays as detection last tried it
check "a manual frequency change stops detection" "$(run "$start t:200 vfo:146520000 t:700 detstate rfhz")" "-1|146520000 1 0|"
# leaving home cancels it too (the user walked away from the detection)
check "leaving home stops detection" "$(run "$start t:200 open:$SET t:700 detstate rfhz")" "-1|446005000 1 0|"
# PTT cancels it, and the transmitter is let go again
check "PTT stops detection" "$(run "$start t:200 PTT t:700 detstate PTTUP t:100 txst rfhz")" "-1|0|446005000 1 0|"
# a station that sits on a 2500 Hz point is found exactly; 145.500000 is on Hunt's coarse grid
start2="t:100 vfo:146520000 open:$HUNT quiet st:0,145500000,-60 t:50000 ok"
check "Hunt finds a station on a 2500 Hz step" "$(run "$start2 detstate rfhz")" "0|145500000 1 0|"
echo "$n checks, $fails failed"; [ $fails = 0 ]
