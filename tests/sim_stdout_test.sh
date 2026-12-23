#!/bin/sh
# The hosted sim must print its SIM_* report. src/mini.c is the freestanding firmware's own
# no-op printf; if it is linked into the PC build it silences every SIM_* report, and
# tests/rows_test.sh and tests/chmode_test.sh fail all their checks with an empty "got".
sim=${SIM:-build/sim}
out=$(SIM_FLASH=/nonexistent SIM_DUMP="x151,x254" $sim "" build/sim_stdout.rgb565) || exit "$?"
case "$out" in
  *"x151="*) echo "ok   the sim prints its SIM_DUMP report" ;;
  *) echo "FAIL the sim printed nothing: [$out]"; exit 1 ;;
esac
case "$out" in
  *"x254="*) echo "ok   the report names the x[254] settings marker" ;;
  *) echo "FAIL the report does not name x[254]: [$out]"; exit 1 ;;
esac
