#!/bin/sh
# Your own DMR contacts (contacts.c, contacts.inc) and using one on a repeater channel (needs build/sim). The image
# holds one zone, AT, with two DMR repeater channels: AT1 on TG 2141 slot 1, AT2 on TG 9 slot 2. Contacts opens on
# "+ New contact" (row 1, under Settings); the editor takes Name (multi-tap), DMR ID (digits), OK ends typing, Back
# saves. The built-in talk groups are contacts from the first start, by name. "tg" prints the talk group / slot in
# use (the destination a contact sets), "hz" the frequency, "who" the channel. Galena has no DMR voice, so PTT is
# refused; the destination is read from "tg", not from the air.
sim=${SIM:-build/sim}; fails=0; n=0
python3 - /tmp/contacts_test.bin <<'PY'
import struct, sys
def rec(name, rx, tg, ts):
    r = bytearray(40); r[0:len(name)] = name.encode(); struct.pack_into('<II', r, 14, rx, rx - 7600000)
    r[26] = 2; r[27] = 1; r[28] = 1 | (0x10 if ts == 2 else 0); struct.pack_into('<I', r, 30, tg); return bytes(r)
chs = [('AT1', 438000000, 2141, 1), ('AT2', 438100000, 9, 2)]
img = bytearray(b'\xFF' * (48 * 4096))
e = bytearray(24); e[0:2] = b'AT'; struct.pack_into('<HH', e, 16, 0, len(chs))
hdr = bytearray(16); hdr[0:4] = b'WXC1'; struct.pack_into('<HH', hdr, 4, 1, len(chs)); img[0:16] = hdr; img[16:40] = e
for i in range(len(chs)): struct.pack_into('<H', img, 4096 + 2 * i, i); img[3 * 4096 + 40 * i:3 * 4096 + 40 * i + 40] = rec(*chs[i])
open(sys.argv[1], 'wb').write(img)
PY
P="v0=0,v1=4,x254=3"
AT="sel:0,0"						# the AT zone's first channel, AT1
CT="open:203"						# Contacts, on "+ New contact"
JOSE="ok 5 6 6 6 7 7 7 7 3 3 down 2 4 3 1 1 1 1 ok back"	# a new contact: JOSE, 2431111 (7 digits: private)
ANA="ok 2 6 6 2 down 2 1 4 ok back"			# ANA, 214 (short: a talk group)
run() { SIM_FLASH=/nonexistent SIM_CODEC=1 SIM_CH=/tmp/contacts_test.bin SIM_POKE="$P" $sim "quiet $AT t:300 $1" /tmp/contacts_test.rgb565 | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }

check "the repeater channel on its own TG" "$(run "who tg hz")" "AT1|2141/1|438000000|"
check "a new contact, OK on it: a private call on the same channel" \
	"$(run "$CT $JOSE ok who tg hz")" "AT1|2431111/1|438000000|"
check "a built-in talk group (Asia-Pacific, first): the channel stays, TG 95 in use" \
	"$(run "$CT down ok who tg")" "AT1|95/1|"
check "another channel ends it: AT2 on its own TG" "$(run "$CT $JOSE ok sel:0,1 who tg")" "AT2|9/2|"
check "back on AT1 later: the channel's own TG again" "$(run "$CT $JOSE ok sel:0,1 sel:0,0 who tg")" "AT1|2141/1|"
check "\"Channel's TG\" (first row while one is in use) goes back" "$(run "$CT $JOSE ok $CT down ok tg")" "2141/1|"
check "sorted by name: ANA (TG 214) comes before JOSE" \
	"$(run "$CT $JOSE $CT $ANA $CT down ok tg")" "214/1|"
check "# edits: JOSE's call type to group" "$(run "$CT $JOSE # down down ok back ok tg")" "2431111/1|"
check "* twice deletes JOSE: LOCAL (TG 9) takes his row" "$(run "$CT $JOSE * * ok tg")" "9/1|"
check "a built-in one can be deleted too: CLUSTER (TG 2) is first then, also opened again" "$(run "$CT down * * $CT down ok tg")" "2/1|"
check "* once does not delete" "$(run "$CT $JOSE * down up ok tg")" "2431111/1|"
check "* in the editor cancels: nothing saved" "$(run "$CT ok 5 6 down 1 2 3 4 5 6 7 ok * down ok tg")" "95/1|"
check "a duplicate ID is refused with its own message" "$(run "$CT $JOSE $CT $JOSE cttoast")" "That ID is already in the list|"
check "no DMR ID: not saved" "$(run "$CT ok 5 6 ok back down ok tg")" "95/1|"
check "Settings (the first row) opens your IDs; Back goes back to the contacts" "$(run "$CT up ok back down down ok tg")" "95/1|"
check "in the DMR VFO a private contact goes there too" "$(run "vfo:438500000 vfomode:1 $CT $JOSE ok tg")" "2431111/1|"
check "a too long ID: the digit past 16777215 is refused (was cut to 16777215)" "$(run "$CT ok down 9 9 9 9 9 9 9 9 9 ok back ok tg")" "9999999/1|"
check "16777215 itself goes in" "$(run "$CT ok down 1 6 7 7 7 2 1 5 9 ok back ok tg")" "16777215/1|"
check "PTT is refused with no DMR voice, and the destination stays" "$(run "$CT $JOSE ok PTT t:300 txst why")" "0|No AMBE voice in this build|"
# without SIM_CODEC and "quiet" the simulator makes up a DMR call from 3106789: it becomes "Last heard"
last() { SIM_FLASH=/nonexistent SIM_CH=/tmp/contacts_test.bin SIM_POKE="$P" $sim "$AT t:3000 t:3000 $1" /tmp/contacts_test.rgb565 | tr -d '\n'; }
check "\"Last heard\": OK calls that ID privately, on the same channel" "$(last "$CT down ok who tg")" "AT1|3106789/1|"
check "\"Last heard\": # saves it as a private contact" "$(last "$CT down # back ok who tg")" "AT1|3106789/1|"
echo "$n checks, $fails failed"; [ $fails = 0 ]
