#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# FLEX decoder tests: generated audio (tests/flex_gen.py) through src/flex.c, and, given a multimon-ng source tree with
# its test samples and a built multimon-ng (MULTIMON=path, or on the PATH), the real P2000 recording in it, decoded by
# both. Needs: cc, python3; for the real recording also ffmpeg (or flac and sox) and multimon-ng.
#   tests/flex_test.sh [path/to/multimon-ng-source]
set -e
here=$(cd "$(dirname "$0")" && pwd); src="$here/../src"; out="$here/../build/flex_test.$$"; mkdir -p "$out"
trap 'rm -rf "$out"' EXIT
python3 -I "$here/flex_gen.py" "$out/cases"
# pocsag.c with its pager_add renamed: the test collects the pages itself
cc -O1 -Wall -Wno-unused -std=gnu11 -Dpager_add=pocsag_pager_add -c -o "$out/pocsag.o" "$src/pocsag.c"
cc -O1 -Wall -Wextra -Wno-unused-parameter -std=gnu11 -D_FORTIFY_SOURCE=0 -DFLEX_DEDUP=0 -o "$out/flex_test" "$here/flex_test.c" "$out/pocsag.o"
cc -O1 -Wall -Wextra -Wno-unused-parameter -std=gnu11 -D_FORTIFY_SOURCE=0 -DFLEX_DEDUP=1 -o "$out/flex_test_dedup" "$here/flex_test.c" "$out/pocsag.o"
real=""
if [ -n "$1" ] && [ -f "$1/test/samples/FLEX_1600_2fsk_P2000_proef_alarm.flac" ]; then
	mm=${MULTIMON:-$(command -v multimon-ng || true)}
	if [ -n "$mm" ] && command -v ffmpeg >/dev/null; then
		f="$1/test/samples/FLEX_1600_2fsk_P2000_proef_alarm.flac"
		ffmpeg -v error -y -i "$f" -ac 1 -ar 22050 -f s16le "$out/real22.raw"		# multimon-ng reads 22.05 kHz
		ffmpeg -v error -y -i "$f" -ac 1 -ar 8000 -f s16le "$out/real8.raw"		# the radio's receive audio
		"$mm" -a FLEX -t raw --flex-no-ts "$out/real22.raw" 2>/dev/null | python3 -I "$here/flex_mm2exp.py" > "$out/real.exp"
		real="$out/real8.raw $out/real.exp"
	else echo "(no multimon-ng or ffmpeg: skipping the real recording)"; fi
fi
"$out/flex_test" "$out/cases" $real
if [ -n "$real" ]; then	# with the listing of one text to many capcodes switched on: each text once
	sort -t'|' -k2 -u "$out/real.exp" > "$out/real_unique.exp"
	"$out/flex_test_dedup" - "$out/real8.raw" "$out/real_unique.exp"
fi
