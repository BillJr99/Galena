#!/bin/sh
# Copyright (C) 2026 Manuel - EA7JRS. GPL-3.0-or-later.
# DMR roaming on the PC (needs build/sim): zone AT holds four DMR repeater channels (438.000 to 438.300, -7.6 MHz):
# AT1 on TG 2321 slot 1, the others on TG 9 slot 2. "st:" puts a signal on the air, "who" prints the channel and
# "tg" the talk group / slot in use. SIM_POKE: x57 Roaming (0 off, 1 on, 2 keep TG), x161 Roam below, x162 Roam after (1.5: the rows moved)
# (4: 5 s). SIM_CODEC so a DMR channel is not taken up by the simulator's made-up call.
sim=${SIM:-build/sim}; fails=0; n=0
python3 - build/roam_test.bin <<'PY'
import struct, sys
def rec(name, rx, tg, ts):
    r = bytearray(40); r[0:len(name)] = name.encode(); struct.pack_into('<II', r, 14, rx, rx - 7600000)
    r[26] = 2; r[27] = 1; r[28] = 1 | (0x10 if ts == 2 else 0); struct.pack_into('<I', r, 30, tg); return bytes(r)
chs = [('AT1', 438000000, 2321, 1), ('AT2', 438100000, 9, 2), ('AT3', 438200000, 9, 2), ('AT4', 438300000, 9, 2)]
img = bytearray(b'\xFF' * (48 * 4096))
e = bytearray(24); e[0:2] = b'AT'; struct.pack_into('<HH', e, 16, 0, len(chs))
hdr = bytearray(16); hdr[0:4] = b'WXC1'; struct.pack_into('<HH', hdr, 4, 1, len(chs)); img[0:16] = hdr; img[16:40] = e
for i in range(len(chs)): struct.pack_into('<H', img, 4096 + 2 * i, i); img[3 * 4096 + 40 * i:3 * 4096 + 40 * i + 40] = rec(*chs[i])
open(sys.argv[1], 'wb').write(img)
PY
P="v0=0,v1=4,x254=3,x162=4"
AT="open:4 down ok ok"			# the zone list: WaveX, AT
run() { SIM_FLASH=/nonexistent SIM_CODEC=1 SIM_CH=build/roam_test.bin SIM_POKE="$1" $sim "quiet $AT $2" build/roam_test.rgb565 | tr '\n' ' '; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }
weak="st:0,438000000,-112 st:1,438100000,-120 st:2,438200000,-80 st:3,438300000,-95"
check "Roaming off: stays on AT1" "$(run "$P,x57=0" "$weak who t:8000 who")" "AT1|AT1|"
check "Roaming on (from Settings, without Trunking first): to the strongest, AT3, on its own TG" "$(run "$P,x57=1" "$weak who tg t:8000 who tg")" "AT1|2321/1|AT3|9/2|"
check "Keep TG: to AT3 with TG 2321 on slot 1" "$(run "$P,x57=2" "$weak who tg t:8000 who tg")" "AT1|2321/1|AT3|2321/1|"
check "Keep TG ends with a channel picked by hand" "$(run "$P,x57=2" "$weak t:8000 who tg down who tg")" "AT3|2321/1|AT2|9/2|"
check "only 3 dB better: stays (Roam below -95)" "$(run "$P,x57=1,x161=2" "st:0,438000000,-100 st:2,438200000,-97 t:8000 who")" "AT1|"
check "6 dB better: goes (Roam below -95)" "$(run "$P,x57=1,x161=2" "st:0,438000000,-100 st:2,438200000,-94 t:8000 who")" "AT3|"
check "heard over Roam below (-105): no look" "$(run "$P,x57=1" "st:0,438000000,-100 st:2,438200000,-60 t:8000 who")" "AT1|"
check "before Roam after (5 s): no look yet" "$(run "$P,x57=1" "$weak t:3000 who")" "AT1|"
check "Roam now (SK2) while this one is heard: to the stronger AT3" "$(run "$P,x57=1,x206=6" "st:0,438000000,-100 st:2,438200000,-80 sk2 t:1000 who")" "AT3|"
if [ -n "$VOICE_DIR" ]; then
check "a wake-up not answered: AT3 left out, on to AT4" "$(SIM_DMRFAIL=1 run "$P,x57=1" "$weak t:8000 who PTT t:100 PTTUP t:1000 who")" "AT3|AT4|"
else
echo "     a wake-up not answered: not run, it needs the voice source (make VOICE_DIR=... test)"
check "no AMBE voice in this build: PTT keys no wake-up, stays on AT3" "$(SIM_DMRFAIL=1 run "$P,x57=1" "$weak t:8000 who PTT t:100 txst PTTUP t:1000 who")" "AT3|0|AT3|"
fi
echo "$n checks, $fails failed"; [ $fails = 0 ]
