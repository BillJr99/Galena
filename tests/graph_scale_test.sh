#!/bin/sh
# The Signal graph's dB scale sits in the left margin of its card, and the sweep clears a column ahead of the trace.
# The scale must be put back over the cleared columns: a moment comes in every sweep where it is gone or half gone.
# Needs build/sim (make sim).
sim=${SIM:-build/sim}; fails=0
out=build/graph_scale_test.rgb565
for t in 2000 3000; do
	SIM_FLASH=/nonexistent SIM_POKE="gps v1=4,m0=146520000" $sim "open:223 t:$t" "$out" >/dev/null 2>&1 ||
		{ echo "FAIL graph scale: the simulator run failed"; exit 1; }
	n=$(python3 - "$out" <<'PY'
import sys
raw = open(sys.argv[1], 'rb').read()
W = 240
# C_DIM in the WaveX theme is RGB(142, 142, 147), so 17, 35, 18 in the five and six bit channels.
dim = (17 << 11) | (35 << 5) | 18
print(sum(1 for y in range(90, 250) for x in range(10, 45)
          if raw[(y * W + x) * 2] | (raw[(y * W + x) * 2 + 1] << 8) == dim))
PY
)
	# A whole scale is four labels, about 130 of these pixels; an erased one leaves almost none.
	[ "$n" -ge 100 ] || { echo "FAIL graph scale: $n scale pixels at t=$t (the sweep erased the labels)"; fails=$((fails + 1)); }
done
echo "$fails failed"
[ $fails = 0 ]
