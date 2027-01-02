#!/bin/bash
# Galena screenshots from the firmware simulator, one command for every screen.
# Usage: mkshots.sh [SIMBIN] [OUTDIR]
# Defaults: ./build/sim and ./docs/screenshots (run from the repo root).
# Needs build/sim first (make sim). Needs only python3, no extra packages.
#
# Every picture here comes from the repository's own simulator: no photos, no
# hand edits, no other project's images. The radio state is invented: made-up
# callsigns and round coordinates far from any home.
set -e
SIMBIN="${1:-build/sim}"
OUTDIR="${2:-docs/screenshots}"
HERE="$(dirname "$0")"
TOP="$(cd "$HERE/../../.." && pwd)"
SRC="$TOP/src/ui.c"
mkdir -p "$OUTDIR"
SHOT_TMP="$(mktemp -d "${TMPDIR:-/tmp}/galena-shots-XXXXXX")" || exit 1
trap 'rm -rf "$SHOT_TMP"' EXIT
STAGE="$SHOT_TMP/stage"
mkdir -p "$STAGE"
EXPECTED="$SHOT_TMP/expected.txt"
: > "$EXPECTED"

# Two memories and squelch 4, so the home and channel screens look alive.
BASE_POKE="v1=4,m0=146520000,m1=446000000"
VFO_POKE="v1=4,f=1,m0=146520000"

shot() { # name, poke, script...
    name="$1"; poke="$2"; script="$3"
    echo "$name" >> "$EXPECTED"
    SIM_FLASH=/nonexistent SIM_POKE="$poke" SIM_DMRID=1234567 "$SIMBIN" "$script" "$STAGE/$name.rgb565" >/dev/null
    [ -s "$STAGE/$name.rgb565" ] || { echo "MISSING: sim wrote no framebuffer for $name" >&2; exit 1; }
    python3 "$HERE/rgb2png.py" "$STAGE/$name.rgb565" "$STAGE/$name.png"
    [ -s "$STAGE/$name.png" ] || { echo "MISSING: no png written for $name" >&2; exit 1; }
}

# The app enum and the tile/dock tables in src/ui.c, so the pictures always follow the code.
ENUM_BLOCK=$(sed -n '/^enum { A_P25/,/A_NONE };/p' "$SRC")
enum_index() { echo "$ENUM_BLOCK" | tr -d '\n' | sed 's/.*enum { //' | tr ',' '\n' | sed 's/^[^A-Za-z0-9_]*//; s/[^A-Za-z0-9_].*$//' | grep -n "^$1$" | cut -d: -f1 | awk '{print $1 - 1}'; }
tile_ids() { sed -n '/static const app_t apps\[\]/,/};/p' "$SRC" | grep -o 'A_[A-Z0-9_]*'; }
dock_ids() { sed -n '/static const app_t dock\[\]/,/};/p' "$SRC" | grep -o 'A_[A-Z0-9_]*'; }

# ---- the main screens -------------------------------------------------------
shot home "$BASE_POKE" ""
shot home_vfo "$VFO_POKE" "vfo:146520000 t:1500"
shot apps "$BASE_POKE" "ok"
shot settings "$BASE_POKE" "open:998 t:800"
shot about "$BASE_POKE" "open:999 t:800"

# ---- every app in the enum --------------------------------------------------
for id in $(echo "$ENUM_BLOCK" | sed 's/^enum { //' | tr ',' '\n' | sed 's/^[^A-Za-z0-9_]*//; s/[^A-Za-z0-9_].*$//'); do
    case "$id" in A_*) ;; *) continue ;; esac	# the enum's first token reads "enum", not an app
    [ "$id" = A_NONE ] && continue
    [ "$id" = A_CHEDIT ] && continue	# the editor needs a channel picked; its tile draws another app's screen
    ix=$(enum_index "$id")
    [ -n "$ix" ] || { echo "no enum index for $id" >&2; continue; }
    name=$(echo "$id" | tr 'A-Z_' 'a-z-')
    poke="$BASE_POKE"; extra=""
    shot "app-$name" "$poke" "$extra open:$((200 + ix)) t:1200"
done

# ---- the tools --------------------------------------------------------------
tool_names=(graph tonescan morse smeter waypoints dtmf wiresx network reference radio-check dmr-check)
for i in $(seq 0 10); do
    shot "tool-${tool_names[$i]}" "$BASE_POKE" "open:$((100 + i)) t:1200"
done

# ---- every theme on the home screen ----------------------------------------
theme_names=(wavex night-red black-orange light deep-sea graphite contrast pink auto green aprs-auto aprs-light aprs-dark aprs-amber aprs-red aprs-green aprs-blue outdoor)
for i in $(seq 0 17); do
    shot "theme-${theme_names[$i]}" "$BASE_POKE" "theme:$i t:1200"
done

# ---- digital modes: receive and transmit views ------------------------------
# Modes: 0 FM, 1 DMR, 2 P25, 3 NXDN, 4 NXDN96, 5 dPMR, 6 YSF, 7 M17, 8 D-STAR, 9 SSB.
# The transmit views key up on a signal so the mode shows its TX state; dPMR and SSB are receive only.
# The firmware numbers the VFO modes in src/radio.c (vfo_dmr): 0 FM, 1 DMR, 2 NXDN,
# 3 P25, 4 NXDN96, 5 dPMR, 6 YSF, 7 M17, 8 D-STAR, 9 SSB. Keep this order with that file.
dig_modes=(fm dmr nxdn p25 nxdn96 dpmr ysf m17 dstar ssb)
for i in $(seq 0 9); do
    poke="v1=4,m0=146520000"
    shot "mode-${dig_modes[$i]}-rx" "$poke" "quiet vfo:438800000 vfomode:$i t:1500 rx:9"
    if [ "$i" != 5 ] && [ "$i" != 9 ]; then
        shot "mode-${dig_modes[$i]}-tx" "$poke" "quiet vfo:438800000 vfomode:$i mycall myid:1234567 t:500 st:0,438800000,-60 t:300 PTT t:600"
    fi
done

# ---- states the brief asks for ---------------------------------------------
shot scan-pill "$BASE_POKE" "quiet sel:0,0 t:300 # t:1500"
shot dual-on "$BASE_POKE" "open:213 ok t:600 open:-1 t:1500"
shot gps-fix "$BASE_POKE" "gps t:50 open:19 t:1200"      # A_GPS
SIM_APRS="N0CALL-1>APMI06,WIDE2-1:!4000.00NS07300.00W#PHG5130 Digipeater NT1|N0CALL-9>APDR16,WIDE1-1:=4010.00N/07350.00W>000/000/A=000100 Tracker T1|N0CALL-7>T2SP0W,WIDE1-1:\`c0ol!O[/>Monitoring 145.500=|EOC>APRS:!4000.00N/07300.00W_000/000g000t000r000p000P000h00b00000 Net control" \
    shot aprs-stations "$BASE_POKE" "aprsenv t:800 open:$((200 + $(enum_index A_APRS))) t:1200"
shot satellite "$BASE_POKE" "gps utc:261223190000 open:$((200 + $(enum_index A_SAT))) t:800 down ok t:800"
SIM_APRS="EOC>APZWVX:=4010.00N/07350.00W>EMERGENCY drill" shot emergency-banner "$BASE_POKE" "aprsenv t:800"
shot warning-banner "$BASE_POKE" "banner t:800"
shot home-625 "$BASE_POKE" "vfo:446106250 t:1200"	# 1.7: the 6.25 kHz digits on Home
# 1.8 (#212): the zone name over a channel name, the widest built-in zone name, and three themes.
shot home-zone "$BASE_POKE" "sel:0,0 set:86,1 t:1200"
shot home-zone-wide "$BASE_POKE" "zone:1 t:200 set:86,1 t:1200"
shot home-zone-wavex "$BASE_POKE" "sel:0,0 set:86,1 theme:0 t:1200"
shot home-zone-night-red "$BASE_POKE" "sel:0,0 set:86,1 theme:1 t:1200"
shot home-zone-light "$BASE_POKE" "sel:0,0 set:86,1 theme:3 t:1200"
shot app-clock-rtc "$BASE_POKE" "open:214 up t:1200"	# 1.7: the radio's clock screen (Up on CLOCK)

# ---- drop duplicates --------------------------------------------------------
# An app reached from its tile and from the Tools menu draws the same screen; keep one file.
python3 - "$STAGE" "$EXPECTED" <<'PY'
import os, sys, zlib
d = sys.argv[1]
exp = sys.argv[2]
crc = {}
for f in sorted(os.listdir(d)):
    if f.endswith('.png'):
        crc.setdefault(zlib.crc32(open(os.path.join(d, f), 'rb').read()), []).append(f)
expected = set(open(exp).read().split())
for fs in crc.values():
    if len(fs) < 2:
        continue
    keep = next((f for f in fs if f.startswith('app-')), fs[0])
    for f in fs:
        if f != keep and (f.startswith('tool-') or f == 'app-a-call.png'):
            os.remove(os.path.join(d, f))
            expected.discard(f[:-4])
            print('dropped duplicate', f)
with open(exp, 'w') as fh:
    for nm in sorted(expected):
        fh.write(nm + '\n')
PY

# ---- completeness check: every shot must have produced a file ---------------
missing=0
while IFS= read -r nm; do
    if [ ! -s "$STAGE/$nm.png" ]; then
        echo "MISSING: $nm.png was not produced" >&2
        missing=$((missing + 1))
    fi
done < "$EXPECTED"
if [ "$missing" -gt 0 ]; then
    echo "FAIL: $missing shot(s) produced no file; nothing copied to $OUTDIR" >&2
    exit 1
fi

# ---- copy to the output folder ----------------------------------------------
cp "$STAGE"/*.png "$OUTDIR/"
echo "catalogue written to $OUTDIR ($(ls "$STAGE"/*.png | wc -l) files)"
