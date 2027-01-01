#!/bin/sh
# 1.7 (Eric, PR #157): the radio's battery-backed clock (RTC) at power-on, and the GPS taking over.
# The RTC registers are binary: sec min hour day-lo day-hi control valid (day = days from 1 Jan 1970,
# control bits 1-2 = 2 running, valid bit 0). Needs build/sim.
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_FLASH=/nonexistent $sim "$1" build/clock_rtc_test.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
# 2026-01-01 00:00:00 local (Pacific, TZ 2) = 08:00:00 UTC; day 20454 = 0x4FE6
check "no battery clock: the seed refuses" "$(run "rtcok:0 rtcseed")" "0|"
check "a valid RTC: the seed takes it" "$(run "rtc:000000E64F0201 rtcseed rtcinfo")" "1|src=4 08:00:00 2026-01-01|"
check "a wrong date (2023) is refused" "$(run "rtc:3B3B17CF4A0201 rtcseed")" "0|"
check "a stopped clock (control bits) is refused" "$(run "rtc:000000E64F0001 rtcseed")" "0|"
check "an invalid clock (valid bit) is refused" "$(run "rtc:000000E64F0200 rtcseed")" "0|"
check "the GPS takes over when it has the time" "$(run "rtc:000000E64F0201 rtcseed gps t:3000 rtcinfo")" "1|src=1 08:30:15 2026-12-06|"
# 2025-12-31 23:59:59 local -> 2026-01-01 07:59:59 UTC; three seconds later the date has rolled over
check "midnight rolls the RTC's day over" "$(run "rtc:3B3B17E54F0201 rtcseed run:3 rtcinfo")" "1|src=4 08:00:02 2026-01-01|"
# The write path (sim rtcw): Clock, Up, OK with the GPS time writes the radio's clock once, the source stays GPS.
check "Up then OK with the GPS time writes the radio's clock once" \
  "$(run "gps t:3000 open:214 up ok rtcw rtcinfo cttoast")" \
  "20793 0 30 15 1|src=1 08:30:15 2026-12-06|Radio's clock set|"
check "OK without the GPS time writes nothing and says so" \
  "$(run "open:214 up ok rtcw cttoast")" "0 0 0 0 0|Wait for the GPS time|"
check "Back writes nothing" \
  "$(run "gps t:3000 open:214 up back rtcw cttoast")" "0 0 0 0 0||"
echo "$n checks, $fails failed"; [ $fails = 0 ]
