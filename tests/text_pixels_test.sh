#!/bin/sh
# Machine check for the three screens whose text was clipped or overlapped:
# render each text alone with the same font on the same background and require the
# count of text-coloured pixels to equal the count inside its box in the screenshot.
# Needs build/sim (make sim) and build/text_render (this Makefile target builds both).
set -eu

sim=${SIM:-build/sim}
render=build/text_render
out=build/text_pixels_test.rgb565
fails=0

# The app enum and tool tiles, exactly as tools/galena/screenshots/mkshots.sh reads them.
SRC=src/ui.c
ENUM_BLOCK=$(sed -n '/^enum { A_P25/,/A_NONE };/p' "$SRC")
enum_index() { echo "$ENUM_BLOCK" | tr -d '\n' | sed 's/.*enum { //' | tr ',' '\n' | sed 's/^[^A-Za-z0-9_]*//; s/[^A-Za-z0-9_].*$//' | grep -n "^$1$" | cut -d: -f1 | awk '{print $1 - 1}'; }
DMRCHK_ID=$((200 + $(enum_index A_DMRCHK)))
WAYPT_ID=104
NET_ID=107

width() { TP_TEXT="$1" "$render" tiny 0 0 C_DIM C_CARD ++width -; }

check() { # name, open-id, text, safe-x, safe-y, bg, band-above (0/1)
	name="$1"; id="$2"; text="$3"; sx="$4"; sy="$5"; bg="$6"; band_ok="${7:-0}"
	w=$(width "$text")
	SIM_FLASH=/nonexistent SIM_POKE="v1=4,m0=146520000" $sim "open:$id t:1200" "$out" >/dev/null 2>&1 ||
		{ echo "FAIL $name: the simulator run failed"; fails=$((fails + 1)); return; }
	"$render" tiny "$sx" "$sy" C_DIM "$bg" "$text" build/tp_solo.rgb565
	python3 - "$out" build/tp_solo.rgb565 "$text" "$w" "$sx" "$sy" "$bg" "$name" "$band_ok" <<'PY'
import sys
shot_p, solo_p, text, w, sx, sy, bg, name, band_ok = sys.argv[1:10]
W, H, OX, OY = 240, 320, 10, 5
w, sx, sy = int(w), int(sx), int(sy)
shot = open(shot_p, 'rb').read()
solo = open(solo_p, 'rb').read()
def px(buf, x, y):
    o = (y * W + x) * 2
    return buf[o] | (buf[o + 1] << 8)
bgc = px(solo, OX + sx, OY + sy)
solo_n = sum(1 for i in range(0, len(solo), 2) if (solo[i] | (solo[i + 1] << 8)) != bgc)
shot_n = 0
for y in range(OY + sy, OY + sy + 15):
    for x in range(OX + sx, OX + sx + w):
        if px(shot, x, y) != bgc:
            shot_n += 1
if solo_n == 0 or solo_n != shot_n:
    print(f"FAIL {name}: {solo_n} text pixels alone vs {shot_n} in the screen ({text})")
    sys.exit(1)
# a cleared band above the box proves the row above does not cut the first text row
band = 0
if band_ok == "1":
    for yy in range(OY + sy - 4, OY + sy):
        for xx in range(OX + sx, OX + sx + w):
            if px(shot, xx, yy) != bgc:
                band += 1
    if band:
        print(f"FAIL {name}: {band} pixels of the row above touch the text band")
        sys.exit(1)
print(f"ok   {name}: {solo_n} text pixels")
PY
	[ $? -eq 0 ] || fails=$((fails + 1))
}

# dmrchk hint 1 is centered; its left edge follows the text width.
W1=$(TP_TEXT="5 CC 1/3 gain 7 pol 9 set" "$render" tiny 0 0 C_DIM C_CARD ++width -)
check "DMR check hint" "$DMRCHK_ID" "5 CC 1/3 gain 7 pol 9 set" $((110 - W1 / 2)) 278 C_CARD 1
check "Network Hamlib hint" "$NET_ID" "Hamlib: rigctl 10.73.0.1:4532" 14 216 C_CARD
W3=$(TP_TEXT="Empty: OK saves where you are" "$render" tiny 0 0 C_DIM C_CARD ++width -)
check "Waypoints empty line" "$WAYPT_ID" "Empty: OK saves where you are" $((8 + (204 - W3) / 2)) 86 C_CARD

echo "$fails failed"
[ "$fails" = 0 ]
