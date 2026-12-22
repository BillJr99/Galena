#!/bin/sh
# Galena has no GMRS at all: no GMRS channels, no GMRS menus or reference pages, and no GMRS transmit (owner decision,
# 2026-12-14). tests/rf_test.c checks that tx_policy_ok refuses every GMRS frequency in every install; this test
# checks that no GMRS channel, menu, string or TX range is left in the firmware, the simulator, the tools or the docs.
cd "$(dirname "$0")/.." || exit 2
fail=0
check() {	# name, hits (empty passes)
	if [ -z "$2" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "$2"; fail=1; fi
}
# (the docs may say that Galena has "no GMRS")
check "no GMRS word in src, sim, tools or docs" \
	"$(grep -niI 'gmrs' src/*.c src/*.h src/*.inc sim/*.c sim/*.h tools/gen_mine.py README.md docs/*.md 2>/dev/null | grep -v 'has no GMRS')"
# The GMRS / FRS channels sit in 462.550-462.725 and 467.550-467.725 MHz: no channel there, no reference page with
# them, and no TX range that names them in the simulator's or the CHIRP tool's copy of the TX policy
check "no GMRS channel frequency in the channel table, menus, sim or tools" \
	"$(grep -nE '46[27](5[5-9]|6[0-9]|7[0-2])[0-9]{4}|46[27]\.(5[5-9]|6[0-9]|7[0-2])[0-9]*' src/radio.c src/ui.c src/extras.inc src/cwb.inc sim/sim_hw.c tools/gen_mine.py)"
# No prebuilt firmware or installer with GMRS in it ships from this repository (the upstream WaveX images under
# firmware/ had GMRS channels and GMRS transmit). Tracked files when git is there, else the files on disk; build/ is
# this tree's own output and is not tracked
bins=$(git ls-files '*.bin' '*.html' 2>/dev/null) || bins=$(find . \( -name '*.bin' -o -name '*.html' \) -not -path './build/*' -not -path './.git/*')
check "no tracked firmware image or html page contains GMRS" "$(for f in $bins; do grep -qai gmrs "$f" && echo "$f"; done)"
[ $fail = 0 ] && echo "no_gmrs_test: all passed"
exit $fail
