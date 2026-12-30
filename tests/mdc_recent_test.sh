#!/bin/sh
set -eu
check() {
    got=$(SIM_FLASH=/nonexistent SIM_POKE="v0=0,x52=1,f=1" "${SIM:-build/sim}" "$1 txst recentrows" build/mdc_recent_test.rgb565)
    case "$got" in
        *"0|RECENT[$2]|") echo "ok   $3" ;;
        *) echo "FAIL $3 ($got)"; exit 1 ;;
    esac
}
check "mdc:1234 t:100 mdc:abcd t:100 mdc:1234 t:100 open:206" "MDC 1234,MDC ABCD," "repeat moves to front"
check "mdc:1234 t:100 nocallers open:206 newcaller ok" "MDC 1234," "new signal cannot enable OK"
check "mdc:1234 t:100 nocallers open:206 newcaller tap:#" "MDC 1234," "new signal cannot enable call"
check "mdc:1234 t:100 open:220 tap:* t:100 open:206" "" "Signals clear removes history"
check "mdc:1234 t:100 open:220 tap:* mdc:abcd t:100 open:206" "MDC ABCD," "first ID after clear"
check "set:20,0 mdc:1234 t:100 set:20,1 dtmfseq t:100 open:206" "" "DTMF cannot revive a skipped ID"
check "banner mdc:abcd t:100 open:206" "MDC ABCD," "toast does not drop a reception"
check "mdc:1 t:100 mdc:2 t:100 mdc:3 t:100 mdc:4 t:100 mdc:5 t:100 mdc:6 t:100 mdc:7 t:100 mdc:8 t:100 mdc:9 t:100 open:206" "MDC 0009,MDC 0008,MDC 0007,MDC 0006,MDC 0005,MDC 0004,MDC 0003,MDC 0002," "eight most recent units"
check "set:0,10 mdc:1 t:100 set:0,0 t:100 open:206" "" "no AM backlog on return to FM"
check "set:0,1 mdc:1 t:100 set:0,0 t:100 open:206" "" "no DMR backlog on return to FM"
check "mdc:0 t:100 open:206" "" "zero is not a unit"
check "mdc:1234 t:100 mdc:1234 t:100 mdc:1234 t:100 open:206" "MDC 1234," "same unit occupies one row"
check "mdc:1234 t:100 nocallers open:206 mdc:abcd t:100" "MDC ABCD,MDC 1234," "incoming unit expands open list"
check "nocallers open:206 mdc:abcd t:100 newcaller ok" "MDC ABCD," "empty list gains a read-only row"
