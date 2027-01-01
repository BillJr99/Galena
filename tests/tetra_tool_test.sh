#!/bin/sh
set -eu
out=$(build/sim 'open:111 tetralock ok tetralock # tetralock back tetralock' build/tetra-test.rgb565)
test "$out" = '0/1/1|1/1/1|1/-1/1|off|' || { echo "Unexpected TETRA state $out"; exit 1; }
