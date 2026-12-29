#!/bin/sh
# Inject a decoded unit and let Home refresh on its normal one-second tick.
# The decoder itself is exercised by mdc_test.c.
set -eu
check() {
    got=$(SIM_FLASH=/nonexistent SIM_POKE="v0=0,x52=1,f=1" "${SIM:-build/sim}" "$1 t:1000 txst mdchome" build/mdc_home_test.rgb565)
    case "$got" in
        *"${4:-0}|HOME["*"]|"*) ;;
        *) echo "Missing Home report or unexpected transmit state for $1 ($got)"; exit 1 ;;
    esac
    case "$2:$got" in
        hide:*"MDC "*) ;;
        hide:*|*:*"MDC $2"*) echo "ok   $3"; return ;;
    esac
    echo "FAIL $3 ($got)"
    exit 1
}
check "mdc:1234" 1234 "FM shows the last ID"
check "mdc:1234 t:1000 mdc:abcd" ABCD "a later ID replaces the first in uppercase"
check "" hide "no ID before reception"
check "set:20,0 mdc:1234" hide "decoders off"
check "set:0,10 mdc:1234" hide "AM"
check "set:0,1 mdc:1234" hide "DMR"
check "tap:5 mdc:1234" hide "typing"
check "banner mdc:1234" hide "message banner"
check "vfo:146520000 PTT mdc:1234" hide "simulated transmission" 1
check "mdc:1234 t:1000 clearheard mdc:fedc" FEDC "first new ID after clearing Signals"
