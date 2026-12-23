#!/bin/sh
# Channel mode (1.3) on the PC (needs build/sim): zones ticked in the ZONES app are a ring that Up / Down run through
# on the home screen and that Settings > Scan > "My zones" scans. "who" prints the channel the radio is on.
# The channel area is made here: zones A (3 channels), B (2), C (none), D (2); a zone's tick is bit 0 of byte 20 of
# its entry. SIM_POKE: x26 the ticks of the built-in zones (bit 0 WaveX, 1 Memories), x211 the Scan setting,
# x227 the WaveX zone hidden, m<slot> a memory.
sim=${SIM:-build/sim}; fails=0; n=0
img() {	# img <file> <ticks of A B C D, e.g. 1001>
python3 - "$1" "$2" <<'PY'
import struct, sys
def rec(name, rx):
    r = bytearray(40); r[0:len(name)] = name.encode(); struct.pack_into('<II', r, 14, rx, rx); r[26] = 1; return bytes(r)
zones = [('A', ['A1', 'A2', 'A3']), ('B', ['B1', 'B2']), ('C', []), ('D', ['D1', 'D2'])]
img = bytearray(b'\xFF' * (48 * 4096)); recs = []; members = []; ze = bytearray()
for k, (name, chs) in enumerate(zones):
    first = len(members)
    for i, c in enumerate(chs): members.append(len(recs)); recs.append(rec(c, 446000000 + 12500 * len(recs)))
    e = bytearray(24); e[0:len(name)] = name.encode(); struct.pack_into('<HH', e, 16, first, len(chs)); e[20] = int(sys.argv[2][k]); ze += e
hdr = bytearray(16); hdr[0:4] = b'WXC1'; struct.pack_into('<HH', hdr, 4, len(zones), len(recs)); img[0:16] = hdr; img[16:16 + len(ze)] = ze
for i, m in enumerate(members): struct.pack_into('<H', img, 4096 + 2 * i, m)
for i, r in enumerate(recs): img[3 * 4096 + 40 * i:3 * 4096 + 40 * i + 40] = r
open(sys.argv[1], 'wb').write(img)
PY
}
P="v0=0,v1=4,x254=3"; M="m0=146520000,m5=446000000"
run() { img build/chmode_test.bin "$1"; SIM_FLASH=/nonexistent SIM_CH=build/chmode_test.bin SIM_POKE="$2" SIM_DUMP="$4" $sim "$3" build/chmode_test.rgb565 | tr '\n' ' '; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }
# the zone list: WaveX, A, B, C, D (the Memories and Repeaters show only with channels in them)
A="open:4 down ok ok"; B="open:4 down down ok ok"; D="open:4 down down down down ok ok"
U="up who up who up who up who"
check "no zone ticked: Up goes round the zone, as before" "$(run 0000 "$P" "$A who $U")" "A1|A2|A3|A1|A2|"
check "A and D ticked: Up goes on from A into D and round" "$(run 1001 "$P" "$A who $U up who up who")" "A1|A2|A3|D1|D2|A1|A2|"
check "Down from the first channel: the last of the zone before" "$(run 1001 "$P" "$A who down who down who down who down who")" "A1|D2|D1|A3|A2|"
check "a ticked zone with no channels is passed over" "$(run 1011 "$P" "$A up up who up who up who up who")" "A3|D1|D2|A1|"
check "one zone ticked: it goes round" "$(run 1000 "$P" "$A up up who up who")" "A3|A1|"
check "a zone opened by hand that is not ticked goes round by itself" "$(run 1001 "$P" "$B who up who up who down who")" "B1|B2|B1|B2|"
check "0 in the zone list ticks B: it is in the round at once" "$(run 1001 "$P" "$A open:4 down 0 t:2000 back back up up who up who up who up who")" "A3|B1|B2|D1|"
check "0 again takes it out" "$(run 1101 "$P" "open:4 down down 0 t:2000 back back $A up up who up who")" "A3|D1|"
check "the built-in zones: WaveX and the Memories ticked, from the Memories on into WaveX" "$(run 0000 "$P,x26=3,$M" "open:4 down ok ok who up who up who down who")" "M0|M5|2M CALL|M5|"
check "WaveX ticked but hidden in Settings: not in the round" "$(run 1000 "$P,x26=1,x227=1" "open:4 ok ok up up who up who")" "A3|A1|"
check "a tick on WaveX is kept in the settings" "$(run 0000 "$P" "open:4 0 t:2000" "x26,x27")" "x26=1 x27=0 "
# 1.3.1 (video IMG_0027): 0 on a zone while the radio is on a zone that isn't ticked: the radio goes to that zone
check "on WaveX, nothing ticked: 0 on A goes to A" "$(run 0000 "$P" "who open:4 down 0 t:2000 back back who up who")" "$(run 0000 "$P" "who" | cut -d'|' -f1)|A1|A2|"
check "on the VFO: 0 on B goes to B" "$(run 0000 "$P" "$A sk1 t:300 who open:4 down 0 t:2000 back back who")" "VFO|B1|"
check "on a ticked zone: 0 on another adds it and stays" "$(run 1000 "$P" "$A up who open:4 down 0 t:2000 back back who up up who")" "A2|A2|B1|"
check "0 on an empty zone: stays where it is" "$(run 0000 "$P" "$A up who open:4 down down 0 t:2000 back back who")" "A2|A2|"
check "0 taking a zone out: stays where it is" "$(run 1001 "$P" "$A up who open:4 0 t:2000 back back who up up who")" "A2|A2|A1|"
# the scan: "My zones" is the ticked zones when there are any
S() { s=""; i=0; while [ $i -lt $1 ]; do s="$s t:80 who"; i=$((i+1)); done; echo "$s"; }
check "scan, My zones, A and D ticked: only those" "$(run 1001 "$P,x211=1" "quiet $A # who $(S 6)")" "A1|A2|A3|D1|D2|A1|A2|"
check "scan, My zones, nothing ticked: every zone of yours, as before" "$(run 0000 "$P,x211=1" "quiet $A # who $(S 8)")" "A1|A2|A3|B1|B2|D1|D2|A1|A2|"
check "scan, This zone: the ticks change nothing" "$(run 1001 "$P" "quiet $A # who $(S 4)")" "A1|A2|A3|A1|A2|"
check "scan, My zones, started in a zone that is not ticked: on into the ticked ones and round them" "$(run 1001 "$P,x211=1" "quiet $B # who $(S 6)")" "B1|B2|D1|D2|A1|A2|A3|"
# the mode button: a press on the VFO goes to the next mode (v0 10 = AM), SK1 held goes back to the channels
check "SK1 from a channel, then held on the VFO: the channel again" "$(run 1001 "$P" "$A up who sk1 t:300 who hold:sk1 t:300 who")" "A2|VFO|A2|"
check "SK1 pressed on the VFO still steps the mode" "$(run 1001 "$P" "$A sk1 t:300 sk1 t:300 who" "v0")" "VFO|v0=10 "
check "SK1 held in another mode (two steps on): back to the channel, the VFO left in FM" "$(run 1001 "$P" "$A up sk1 t:300 sk1 t:300 sk1 t:300 hold:sk1 t:300 who" "v0")" "A2|v0=0 "
# 1.3.1 (video IMG_0029): the air band is AM only: SK1 on its VFO goes back to the channel; elsewhere it steps the mode
check "air band: SK1 to the VFO, SK1 again: the channel" "$(run 0000 "$P,m0=128500000" "open:4 down ok ok who sk1 t:300 who sk1 t:300 who")" "M0|VFO|M0|"
check "not air band: SK1 again on the VFO steps the mode" "$(run 0000 "$P,m0=146520000" "open:4 down ok ok who sk1 t:300 who sk1 t:300 who" "v0")" "M0|VFO|VFO|v0=10 "
# SK1 held on a channel: the next zone in channel mode, its first channel
check "SK1 held on a channel: A to D to A" "$(run 1001 "$P" "$A up who hold:sk1 t:300 who up who hold:sk1 t:300 who")" "A2|D1|D2|A1|"
check "SK1 held in a zone opened by hand: into the ticked ones" "$(run 1001 "$P" "$B who hold:sk1 t:300 who")" "B1|D1|"
check "SK1 held with no other zone to go to: a press, as before (the VFO)" "$(run 1000 "$P" "$A up who hold:sk1 t:300 who")" "A2|VFO|"
check "SK1 pressed on a channel with other zones ticked: the VFO, as always" "$(run 1001 "$P" "$A up who sk1 t:300 who")" "A2|VFO|"
check "nothing ticked: SK1 held on a channel is a press (the VFO)" "$(run 0000 "$P" "$A up who hold:sk1 t:300 who")" "A2|VFO|"
echo "$n checks, $fails failed"; [ $fails = 0 ]
