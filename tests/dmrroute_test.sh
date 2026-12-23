#!/bin/sh
# 1.5.1 (GitHub #104): with Settings > Decoders on, DMR was garbled after power-on until the frequency changed: the
# decoders' route turning on set the HR_C7000 (DMR's modem) back to FM receive. In DMR the route never turns on now;
# in FM it does as before. Needs build/sim. ("route": 1 the decoders' route, 0 not; x52 = Decoders, v0 = the mode)
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_FLASH=/nonexistent SIM_POKE="$1" $sim "$2" build/dmrroute_test.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
check "power-on in DMR with Decoders on: the route stays off" "$(run "v0=1,f=1,x52=1,x254=4" "t:600 route t:600 route")" "0|0|"
check "then FM: the decoders get their route" "$(run "v0=1,f=1,x52=1,x254=4" "t:600 vfomode:0 t:400 route")" "1|"
check "FM with Decoders on, DMR, FM again: on all along (no turning on under DMR)" "$(run "v0=0,f=1,x52=1,x254=4" "t:600 route vfomode:1 t:400 route vfomode:0 t:400 route")" "1|1|1|"
check "Decoders off: never on" "$(run "v0=1,f=1,x52=0,x254=4" "t:600 route vfomode:0 t:400 route")" "0|0|"
echo "$n checks, $fails failed"; [ $fails = 0 ]
