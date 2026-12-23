#!/bin/sh
# Review tests for the reverted blocking behaviour (sweep items 13 and 14):
#  (a) an emergency beep keys and releases the transmitter, and leaves it unkeyed
#  (b) aprs_send_raw puts out all the frame's bits before it returns
# Both were red on the tick-split versions (875a316 left the radio keyed, f70ec2d
# returned with the bits still queued). The sim writes its panel to a fresh mktemp
# file; the files are small and left in /tmp for the caller to clear.
sim=${SIM:-build/sim}
t1=$(mktemp /tmp/sim_eai.XXXXXX.rgb565)
t2=$(mktemp /tmp/sim_tx.XXXXXX.rgb565)
out=$("$sim" "eaikey" "$t1" 2>&1) || { echo "FAIL eaikey: $out"; exit 1; }
out=${out%|}
on=${out%%/*}; rest=${out#*/}; off=${rest%%/*}; fin=${rest#*/}
if [ "$on" != "$off" ] || [ "$fin" != "0" ] || [ "$on" -lt 1 ]; then
  echo "FAIL the emergency beep: [$out]"; exit 1
fi
echo "ok   the emergency beep keys and releases ($on/$off, final $fin)"
out=$("$sim" "txbits" "$t2" 2>&1) || { echo "FAIL txbits: $out"; exit 1; }
out=${out%|}
sent=${out%%/*}; total=${out#*/}
if [ -z "$sent" ] || [ "$sent" != "$total" ]; then
  echo "FAIL aprs_send_raw bits: [$out]"; exit 1
fi
echo "ok   aprs_send_raw puts out all the bits before it returns ($sent)"
