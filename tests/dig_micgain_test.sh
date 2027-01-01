#!/bin/sh
# WaveX 1.8: the digital microphone gain is +6 dB (511), not 1.7's +12 dB (1019). The three digital
# transmitters set it (src/dmr.c, src/ysftx.c, src/nxdntx.c); P25 keeps +12 dB, which WaveX 1.8 leaves
# alone. The level itself is read by build/dig_miclimit_test, which is compiled with the gain from src/dmr.c.
fails=0; n=0
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }
check "src/dmr.c: +6 dB" "$(sed -n 's/^#define[[:space:]]*DIG_MIC_GAIN_Q8[[:space:]]*\([0-9]*\)u.*/\1/p' src/dmr.c)" "511"
check "src/ysftx.c: +6 dB" "$(sed -n 's/^#define[[:space:]]*DIG_MIC_GAIN_Q8[[:space:]]*\([0-9]*\)u.*/\1/p' src/ysftx.c)" "511"
check "src/nxdntx.c: +6 dB" "$(sed -n 's/^#define[[:space:]]*DIG_MIC_GAIN_Q8[[:space:]]*\([0-9]*\)u.*/\1/p' src/nxdntx.c)" "511"
check "src/p25tx.c: unchanged, +12 dB" "$(sed -n 's/^#define[[:space:]]*MIC_GAIN_Q8[[:space:]]*\([0-9]*\)u.*/\1/p' src/p25tx.c)" "1019"
echo "$fails failed of $n"
exit $fails
