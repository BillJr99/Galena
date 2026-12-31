#!/bin/sh
# The 1.7 receive gate (src/radio.c dv_gate_look) decision table, driven through build/sim.
# The sim's "gate:<zone>,<idx>,<digital>,<setcode>,<deccode>,<ctg>,<dtg>,<group>,<selective>" command
# sets a synthetic channel (chmode setters) and the decoder state, then prints "<look> <why>".
# look: 1 plays, 0 not for this channel, -1 another code; why: 0 play, 1 another code, 2 not for this channel.
sim=${SIM:-build/sim}; fails=0; n=0
img() {	# one user zone "Raw" with one channel, the gate command overwrites it; lists 1 and 2 for the receive-list rows
python3 - "$1" <<'PY'
import struct, sys
r = bytearray(40); r[0:3] = b'G1'; struct.pack_into('<II', r, 14, 446000000, 446000000); r[26] = 1; r[27] = 3
img = bytearray(b'\xFF' * (48 * 4096))
hdr = bytearray(16); hdr[0:4] = b'WXC1'; struct.pack_into('<HH', hdr, 4, 1, 1); img[0:16] = hdr
e = bytearray(24); e[0:3] = b'Raw'; struct.pack_into('<HH', e, 16, 0, 1); img[16:40] = e
struct.pack_into('<H', img, 4096, 0); img[3 * 4096:3 * 4096 + 40] = r
for n, tgs in ((1, [10200]), (2, [65000])):
    b = bytearray(56); b[0:2] = ('L%d' % n).encode()
    for i, tg in enumerate(tgs): struct.pack_into('<I', b, 8 + 4 * i, tg)
    img[0xC20 + 56 * (n - 1):0xC20 + 56 * n] = b
open(sys.argv[1], 'wb').write(img)
PY
}
run() { img build/gate_test.bin; SIM_FLASH=/nonexistent SIM_CH=build/gate_test.bin $sim "gate:$1" build/gate_test.rgb565 | tr -d '\n'; }
run_seq() { img build/gate_test.bin; SIM_FLASH=/nonexistent SIM_CH=build/gate_test.bin $sim "gate:$1 gatedirect:$2" build/gate_test.rgb565 | tr -d '\n' | grep -o '[0-9-][0-9-]* [0-9-][0-9-]*|$' | tail -1; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }
Z=3,0	# the one user zone, its one channel
# P25: NAC 0x293 (427) against the heard NAC
check "P25 NAC match plays"            "$(run $Z,3,427,427,10200,10200,1,0)" "1 0|"
check "P25 another NAC is another code" "$(run $Z,3,427,428,10200,10200,1,0)" "-1 1|"
check "P25 no NAC set plays anything"   "$(run $Z,3,-1,428,10200,10200,1,0)" "1 0|"
# P25 selective: only its talk group, the all call, its receive list
check "P25 selective own talk group plays" "$(run $Z,3,427,427,10200,10200,1,1)" "1 0|"
check "P25 selective other talk group drops" "$(run $Z,3,427,427,10200,10201,1,1)" "0 2|"
check "P25 selective all call plays"    "$(run $Z,3,427,427,10200,65535,1,1)" "1 0|"
# NXDN: RAN 5
check "NXDN RAN match plays"            "$(run $Z,2,5,5,65000,65000,1,0)" "1 0|"
check "NXDN another RAN is another code" "$(run $Z,2,5,6,65000,65000,1,0)" "-1 1|"
check "NXDN RAN 0 hears every RAN"       "$(run $Z,2,0,6,65000,65000,1,0)" "1 0|"
check "NXDN selective own talk group plays" "$(run $Z,2,5,5,65000,65000,1,1)" "1 0|"
check "NXDN selective other talk group drops" "$(run $Z,2,5,5,65000,65001,1,1)" "0 2|"
# dPMR: colour code 9
check "dPMR colour code match plays"     "$(run $Z,5,9,9,0,0,0,0)" "1 0|"
check "dPMR another colour code drops"   "$(run $Z,5,9,10,0,0,0,0)" "-1 1|"
# YSF: DG-ID 15
check "YSF DG-ID match plays"           "$(run $Z,6,15,15,0,0,0,0)" "1 0|"
check "YSF another DG-ID is another code" "$(run $Z,6,15,12,0,0,0,0)" "-1 1|"
check "YSF no DG-ID set plays anything"  "$(run $Z,6,-1,12,0,0,0,0)" "1 0|"
# M17: CAN 12 with can_only set (12th field), and the clear case (can_only 0)
check "M17 CAN match plays"              "$(run $Z,7,12,12,0,0,0,0,0,0,1,0)" "1 0|"
check "M17 another CAN is another code"  "$(run $Z,7,12,13,0,0,0,0,0,0,1,0)" "-1 1|"
check "M17 can_only clear plays any CAN" "$(run $Z,7,12,13,0,0,0,0,0,0,0,0)" "1 0|"
# P25 and NXDN private calls: a call to the channel's own ID plays, another ID drops
check "P25 private own ID plays"         "$(run $Z,3,427,427,0,3101234,0,1,0,3101234,0,0)" "1 0|"
check "P25 private other ID drops"       "$(run $Z,3,427,427,0,3101235,0,1,0,3101234,0,0)" "0 2|"
check "NXDN private own ID plays"        "$(run $Z,2,5,5,0,65000,0,1,0,65000,0,0)" "1 0|"
check "NXDN private other ID drops"      "$(run $Z,2,5,5,0,65001,0,1,0,65000,0,0)" "0 2|"
# dPMR: a selective channel plays its own ID, drops another, and plays an all-call (fmt 0)
check "dPMR selective own ID plays"      "$(run $Z,5,9,9,0,0,0,1,0,1234567,0,1)" "1 0|"
check "dPMR selective other ID drops"    "$(run $Z,5,9,9,0,7654321,0,1,0,1234567,0,1)" "0 2|"
check "dPMR all-call plays"              "$(run $Z,5,9,9,0,0,0,1,0,0,0,0)" "1 0|"
# receive list: a talk group in the channel's list plays even when it is not the channel talk group
check "receive list match plays" "$(run $Z,3,427,427,10200,10200,1,1,1)" "1 0|"
check "receive list miss drops" "$(run $Z,3,427,427,10200,10201,1,1,1)" "0 2|"
# the stale-list case: tune() loads list 1, then the receiver changes to rxg 2 without tune(); only a reload sees list 2
check "stale list reloads on a receiver change" "$(run_seq $Z,3,427,427,10200,10200,1,1,1 $Z,3,427,427,10200,65000,1,1,2)" "1 0|"
# DMR and D-STAR have no gate, as in WaveX 1.7 (their own filters or none); the rows pin the fallthrough
check "DMR is not gated (WaveX 1.7 parity)" "$(run $Z,1,-1,-1,0,0,0,0)" "1 0|"
check "D-STAR is not gated (WaveX 1.7 parity)" "$(run $Z,8,-1,-1,0,0,0,0)" "1 0|"
echo "$n checks, $fails failed"; [ $fails = 0 ]
