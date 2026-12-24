#!/bin/sh
# 1.5 (Discord: SK2 hold = Key lock locked the keys, but only Back held unlocked them): a key whose hold job is Key
# lock unlocks them too, held again; a short press doesn't; Back held still unlocks. Needs build/sim.
sim=${SIM:-build/sim}; fails=0; n=0
P="v0=0,v1=4,x254=3,x221=10"		# x221: SK2 hold = Key lock (10)
run() { SIM_FLASH=/nonexistent SIM_POKE="$P" $sim "t:3000 $1" build/keylock_test.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
check "SK2 held locks, held again unlocks" "$(run "lock hold:sk2 lock hold:sk2 lock")" "0|1|0|"
check "a short SK2 press doesn't unlock" "$(run "hold:sk2 lock tap:sk2 lock")" "1|1|"
check "other keys don't unlock; Back held does" "$(run "hold:sk2 5 lock holdback lock")" "1|0|"
echo "$n checks, $fails failed"; [ $fails = 0 ]
