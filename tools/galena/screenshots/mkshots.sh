#!/bin/bash
# Screenshots for the Galena README, taken from the firmware simulator.
# Usage: mkshots.sh [SIMBIN] [OUTDIR]
# Defaults: ./build/sim and ./docs/screenshots (run from the repo root).
# Needs build/sim first (make sim). Needs only python3, no extra packages.
set -e
SIMBIN="${1:-build/sim}"
OUTDIR="${2:-docs/screenshots}"
HERE="$(dirname "$0")"
mkdir -p "$OUTDIR"
SHOT_TMP="$(mktemp -d "${TMPDIR:-/tmp}/galena-shots-XXXXXX")" || exit 1
trap 'rm -rf "$SHOT_TMP"' EXIT

# Two memories and squelch 4, so the home and channel screens look alive.
BASE_POKE="v1=4,m0=146520000,m1=446000000"
VFO_POKE="v1=4,f=1,m0=146520000"

shot() { # name, poke, script...
    name="$1"; poke="$2"; script="$3"
    SIM_FLASH=/nonexistent SIM_POKE="$poke" "$SIMBIN" "$script" "$SHOT_TMP/$name.rgb565" >/dev/null
    python3 "$HERE/rgb2png.py" "$SHOT_TMP/$name.rgb565" "$OUTDIR/$name.png"
    # distinctness check: size plus a pixel checksum printed for the log
    sum=$(python3 -c "import zlib,sys; print(zlib.crc32(open('$OUTDIR/$name.png','rb').read()))")
    echo "$name $(stat -c %s "$OUTDIR/$name.png") crc=$sum"
}

shot home "$BASE_POKE" ""
shot vfo "$VFO_POKE" ""
shot apps "$BASE_POKE" "ok"
shot p25 "$BASE_POKE" "open:0"
shot scope "$BASE_POKE" "open:1"
shot scan "$BASE_POKE" "open:2"
shot contacts "$BASE_POKE" "open:3"
shot zones "$BASE_POKE" "open:4"
shot channels "$BASE_POKE" "open:5"
shot recent "$BASE_POKE" "open:6"
shot aprs "$BASE_POKE" "open:7"
shot sat "$BASE_POKE" "open:8"
shot weather "$BASE_POKE" "open:9"
shot repeat "$BASE_POKE" "open:10"
shot fm "$BASE_POKE" "open:11"
shot pager "$BASE_POKE" "open:12"
shot dual "$BASE_POKE" "open:13"
shot clock "$BASE_POKE" "open:14"
shot signals "$BASE_POKE" "open:15"
shot hunt "$BASE_POKE" "open:16"
shot games "$BASE_POKE" "open:17"
shot tools "$BASE_POKE" "open:18"
shot gps "$BASE_POKE" "open:19"
shot sstv "$BASE_POKE" "open:21"
shot settings "$BASE_POKE" "open:25"
shot call "$BASE_POKE" "open:22"
shot text "$BASE_POKE" "open:23"
shot tonescan "$BASE_POKE" "open:101"
shot smeter "$BASE_POKE" "open:103"
shot dtmf "$BASE_POKE" "open:105"
shot morse "$BASE_POKE" "open:102"
shot waypoints "$BASE_POKE" "open:104"
