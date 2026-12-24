#!/bin/sh
# A text banner covers the top of Home, where the name card lives. While it is up, the tick that keeps the meter and
# its line following the signal must not draw the name card over the banner's words. Needs build/sim (make sim).
sim=${SIM:-build/sim}; fails=0
out=build/banner_fit_test.rgb565
SIM_FLASH=/nonexistent SIM_POKE="v1=4,m0=146520000,m1=446000000" $sim "banner t:1500" "$out" >/dev/null 2>&1 ||
	{ echo "FAIL banner: the simulator run failed"; exit 1; }
n=$(python3 - "$out" <<'PY'
import sys
raw = open(sys.argv[1], 'rb').read()
W = 240
# The banner is gfx_round(2, 2, SAFE_W - 4, 76) in screen coordinates, at SAFE_X 10, SAFE_Y 5.
# C_CARD in the WaveX theme is RGB(28, 28, 30), so 3, 7, 3 in the five and six bit channels.
card = (3 << 11) | (7 << 5) | 3
n = 0
for y in range(5 + 2, 5 + 2 + 76):
    for x in range(10 + 2, 10 + 2 + 216):
        i = y * W + x
        if raw[2 * i] | (raw[2 * i + 1] << 8) == card:
            n += 1
print(n)
PY
)
[ "$n" = "0" ] || { echo "FAIL banner: $n name-card pixels drawn under the banner"; fails=$((fails + 1)); }
echo "$fails failed"
[ $fails = 0 ]
