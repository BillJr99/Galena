#!/bin/sh
# The Signal graph's dB scale sits in the left margin of its card (x 2..29, the plot starts at 30), and the sweep clears
# a column ahead of the trace. The scale must stay there: a moment comes in every sweep where it is gone or half gone.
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
print(sum(1 for y in range(90, 250) for x in range(12, 42)
          if raw[(y * W + x) * 2] | (raw[(y * W + x) * 2 + 1] << 8) == dim))
PY
)
	# A whole scale is four labels, about 130 of these pixels; an erased one leaves almost none.
	[ "$n" -ge 100 ] || { echo "FAIL graph scale: $n scale pixels at t=$t (the sweep erased the labels)"; fails=$((fails + 1)); }
done
# The sweep must also fill the card: with a steady signal, one sweep draws the trace in every column once.
SIM_FLASH=/nonexistent SIM_POKE="v1=4,m0=146520000" $sim "open:223 st:0,146520000,-60 t:22000" "$out" >/dev/null 2>&1 ||
	{ echo "FAIL graph sweep: the simulator run failed"; exit 1; }
n=$(python3 - "$out" <<'PY'
import sys
raw = open(sys.argv[1], 'rb').read()
W = 240
# C_GREEN in the WaveX theme is RGB(48, 209, 88). Inside the graph's card the only green is the trace.
# The screen origin is SAFE_X 10, SAFE_Y 5, so GR_X 30, GR_Y 96 land at 40, 101.
green = (6 << 11) | (52 << 5) | 11
print(sum(1 for x in range(40, 40 + 186) if any(raw[(y * W + x) * 2] | (raw[(y * W + x) * 2 + 1] << 8) == green
          for y in range(101, 101 + 150))))
PY
)
# A full sweep covers all 186 columns; a gr_x that steps twice a tick leaves every other one empty.
[ "$n" -ge 176 ] || { echo "FAIL graph sweep: $n of 186 columns carry the trace (gr_x stepped twice a tick?)"; fails=$((fails + 1)); }
echo "$fails failed"
[ $fails = 0 ]
