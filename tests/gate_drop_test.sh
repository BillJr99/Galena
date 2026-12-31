#!/bin/sh
# The five decoder drop polls, strong build (-DGATE_DROP): each harness returns 0 only when its
# gated expectation holds, that is, the channel's own filter kept the call from the speaker and
# no voice frame played. The weak builds run in `make test` (p25_air_test, nxdn_loop, m17_loop,
# dpmr_span_test) and prove the same harness plays when the gate is absent.
fails=0; n=0
run() { n=$((n+1)); out=$("$@" 2>&1); rc=$?; if [ $rc = 0 ]; then echo "ok   $*"; else echo "FAIL $*"; echo "$out"; fails=$((fails+1)); fi; }
run ./build/p25_gate_drop -c
run ./build/nxdn_gate_drop
run ./build/m17_gate_drop
run ./build/dpmr_gate_drop
run ./build/gate_drop_ysf_weak
run ./build/gate_drop_ysf_strong
echo "$n checks, $fails failed"; [ $fails = 0 ]
