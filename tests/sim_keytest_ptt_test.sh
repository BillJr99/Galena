#!/bin/sh
# Key test (Tools > Key test): while it is open no key starts a transmission.
# The PTT tile lights, but PTT, PTT latch, PTT side B, the side keys and their
# long presses, and long Back or digits must not key the radio. A PTT release
# still ends a transmission that was already running, and after leaving the
# screen a fresh PTT press transmits again.
# Run from the repository root: sh tests/sim_keytest_ptt_test.sh
sim=${SIM:-build/sim}
fail=0

check() { # tokens, expected sim output
    t=$(mktemp build/sim_kt.XXXXXX.rgb565 2>/dev/null || mktemp /tmp/sim_kt.XXXXXX.rgb565)
    out=$("$sim" "$1" "$t" 2>&1) || { echo "FAIL [$1]: sim error: $out"; fail=1; return; }
    if [ "$out" != "$2" ]; then
        echo "FAIL [$1]: got [$out] want [$2]"
        fail=1
    else
        echo "ok   [$1] -> [$out]"
    fi
}

# 1. a PTT press on the key test screen lights the tile and keys nothing
check "open:218 down:ptt PTT txst" "0|"

# 2. the same with PTT latch on
check "set:33,1 set:11,1 open:218 PTT txst" "0|"

# 3. PTT side B (SK1 hold = PTT side B) keys nothing, and does not hold
check "tap:* set:55,17 open:218 down:sk1 t:900 txcount txst pttb" "0/0|0|0 0|"

# 4. PTT held while the screen is left: no key-up, and a fresh press is needed
check "open:218 down:ptt PTT txst open:998 txst rel PTTUP txst PTT txst" "0|0|0|1|"

# 5. the side keys and their long presses do nothing
check "open:218 tap:p1 tap:p2 tap:sk1 tap:sk2 txst scr" "0|4 18|"
check "set:56,16 open:218 down:sk2 t:900 txcount scr" "0/0|4 18|"
check "set:55,16 open:218 down:sk1 t:900 txcount scr" "0/0|4 18|"
check "open:218 down:p1 t:900 txcount scr" "0/0|4 18|"
check "open:218 down:back t:900 txcount scr" "0/0|4 18|"
check "open:218 down:1 t:900 txcount scr" "0/0|4 18|"
check "open:218 down:5 t:900 txcount scr" "0/0|4 18|"

# 6. a PTT release still ends a transmission that was already running
check "PTT open:218 txst PTTUP txst" "1|0|"

[ "$fail" -eq 0 ] || { echo "key test PTT: FAIL"; exit 1; }
echo "key test PTT: all ok"
