#!/bin/sh
# Quick settings (remko janse, PR #153; 1.7: every mode with talk groups), on the PC (needs build/sim). A new radio has it
# on SK2 held. Zone AT: AT1 DMR TG 2141 slot 1 colour code 1, AT2 DMR TG 9 slot 2, AT3 P25 TG 100, AT4 an FM repeater
# (146.940, -600 kHz). On a DMR channel the rows are Talk group, Timeslot, Color code, More settings; on P25, NXDN and
# dPMR Talk group (Group, Talk to), More settings; on an FM channel with a split Repeater, More settings. A change counts
# on this channel until another is picked (as a talk group from Contacts); # puts back what the channel says.
# "tg" prints the talk group / slot in use, "cc" the colour code, "hz" the frequency heard, "who" the channel. Up / Down
# at home step the zone forward / back (Down from AT1 is AT4).
sim=${SIM:-build/sim}; fails=0; n=0
python3 - build/quick_test.bin <<'PY'
import struct, sys
def rec(name, rx, tx, mode, tg, ts, cc):
    r = bytearray(40); r[0:len(name)] = name.encode(); struct.pack_into('<II', r, 14, rx, tx)
    r[26] = 3 if mode else 1; r[27] = mode; r[28] = (cc | (0x10 if ts == 2 else 0)) if mode == 1 else 0
    struct.pack_into('<I', r, 30, tg); return bytes(r)
chs = [('AT1', 438000000, 430400000, 1, 2141, 1, 1), ('AT2', 438100000, 430500000, 1, 9, 2, 1),
       ('AT3', 439000000, 439000000, 3, 100, 1, 0), ('AT4', 146940000, 146340000, 0, 0, 1, 0)]
img = bytearray(b'\xFF' * (48 * 4096))
e = bytearray(24); e[0:2] = b'AT'; struct.pack_into('<HH', e, 16, 0, len(chs))
hdr = bytearray(16); hdr[0:4] = b'WXC1'; struct.pack_into('<HH', hdr, 4, 1, len(chs)); img[0:16] = hdr; img[16:40] = e
for i in range(len(chs)): struct.pack_into('<H', img, 4096 + 2 * i, i); img[3 * 4096 + 40 * i:3 * 4096 + 40 * i + 40] = rec(*chs[i])
open(sys.argv[1], 'wb').write(img)
PY
P="v0=0,v1=4,x254=3,x221=16"	# (x221: SK2 held, Quick settings, as on a new radio)
AT="open:4 down ok ok"				# the zone list: WaveX, AT -> AT1
run() { SIM_FLASH=/nonexistent SIM_CODEC=1 SIM_CH=build/quick_test.bin SIM_POKE="$P" $sim "quiet $AT t:300 $1" build/quick_test.rgb565 | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }

check "DMR channel as it is" "$(run "who tg cc")" "AT1|2141/1|1|"
check "Timeslot: OK changes it on this channel" "$(run "hold:sk2 t:300 down ok t:300 tg")" "2141/2|"
check "Color code: P2 steps it" "$(run "hold:sk2 t:300 down down p2 t:300 cc")" "2|"
check "#: the channel's own slot again" "$(run "hold:sk2 t:300 down ok t:300 # t:300 tg")" "2141/1|"
check "Talk group typed: 91 on this channel" "$(run "hold:sk2 t:300 9 t:300 1 ok t:300 tg")" "91/1|"
check "another channel and back: the channel's own again" "$(run "hold:sk2 t:300 9 t:300 1 ok t:300 back t:300 down t:300 up t:300 who tg")" "AT1|2141/1|"
check "Timeslot and talk group together, then # on the talk group row" "$(run "hold:sk2 t:300 9 t:300 1 ok t:300 down ok t:300 tg up # t:300 tg")" "91/2|2141/1|"
check "P25 channel: its talk group typed" "$(run "up up t:300 who hold:sk2 t:300 1 t:300 0 1 ok t:300 tg")" "AT3|101/1|"
check "FM repeater channel: Repeater row, OK: reverse (hears the input)" "$(run "down t:300 who hz hold:sk2 t:300 ok t:300 hz")" "AT4|146940000|146340000|"
echo "$n checks, $fails failed"; [ $fails = 0 ]
