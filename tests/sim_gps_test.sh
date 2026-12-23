#!/bin/sh
# The hosted sim must refuse an out-of-range gpsat fix instead of overflowing its NMEA
# buffer (sweep item 7). Before the fix `(int)1e300` and the oversized field corrupt the
# stack; after it the sim prints the refusal and carries on.
sim=${SIM:-build/sim}
tmp=$(mktemp /tmp/sim_gps.XXXXXX.rgb565)
trap 'rm -f "$tmp"' EXIT INT TERM
out=$("$sim" "gpsat:1e300,0" "$tmp" 2>&1) || { echo "FAIL the sim exited non-zero: $out"; exit 1; }
case "$out" in
  *"latitude -90..90"*) echo "ok   gpsat refuses an out-of-range fix" ;;
  *) echo "FAIL gpsat did not refuse the fix: [$out]"; exit 1 ;;
esac
