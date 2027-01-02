#!/bin/sh
# Transmit-exclusive fixes: the scope must not retune while keyed, a WaveX text send waits for a
# keyed radio, the hotspot and the beacon refuse a trunked receiver, a direct PTT (the CAT/net path)
# pauses broadcast FM, and the hotspot waits for the TETRA tool. Every command prints a |-field;
# the last value before the trailing | is the result.
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_FLASH=/nonexistent $sim "$1" build/tx_exclusive.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
last() { printf '%s' "$1" | awk -F'|' '{ print $(NF-1) }'; }

# H2: key first, then start the scope; the sweep must not retune while keyed. The first qcount clears
# the scope_start retune, the second counts radio_tick's retunes.
check "H2: no rf_quick_tune while keyed" "$(last "$(run "vfo:146520000 pttdirect scopeon qcount t:200 qcount")")" "0"

# H2b: the PTT-B key-up stops the scope too
check "H2b: PTT-B stops the scope" "$(last "$(run "vfo:146520000 scopeon pttother qcount t:200 qcount")")" "0"

# H3: a queued WaveX text must wait for a keyed radio, not key a second transmitter
check "H3: the text send waits while keyed" "$(last "$(run "vfo:146520000 open:216 wxt:hi pttdirect t:200 phykeyed")")" "0"

# M1: the hotspot refuses a trunked receiver
check "M1: the hotspot waits for the trunk to end" "$(last "$(run "vfo:146520000 set:0,3 t:200 trunkon hotspot:1,146520000,1 hoton")")" "0"

# M2: the beacon says why and sends nothing while trunking
check "M2: the beacon refuses trunking" "$(run "vfo:146520000 mycall gps set:0,3 t:200 trunkon beacon" | sed 's/|$//')" "Trunking: listen only"

# M3: a direct PTT (the CAT/net path) pauses broadcast FM
check "M3: CAT/net PTT pauses broadcast FM" "$(last "$(run "vfo:146520000 open:211 ok t:100 fmon pttdirect t:100 fmon")")" "0"

# L1: the hotspot waits for the TETRA tool
check "L1: the hotspot waits for TETRA" "$(last "$(run "open:111 t:100 hotspot:1,146520000,1 hoton")")" "0"

echo "$n checks, $fails failed"; [ $fails = 0 ]
