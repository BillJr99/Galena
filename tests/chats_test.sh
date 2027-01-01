#!/bin/sh
# DMR chats (chats.inc) over the DMR texts kept (dmr_msgs). The image holds one zone, AT, with two DMR
# repeater channels, AT1 on TG 2141 slot 1 and AT2 on TG 9 slot 2, and AT3 receive only. "dmrtext:ID"
# adds a received private text from that ID, "dmrtextg:TG" a talk group text. Chats opens on the list
# (row 1 is "+ New message", row 2 the first chat: Down then OK opens it); digits type, OK sends.
# "chdump" lists the chats (peer, group or private, unread, the last text), "chstate" the open chat and
# what is typed, "chmsgs" the texts kept (src>dst:mine group unread state:text), "chtx" the last text
# sent (its frequency, destination, slot and colour code), "cttoast" the last toast (the run drops its
# newlines), "chrew" the drawn seq / the message seq, "chvia" the Via line, "dmrsending:ID" a sent text
# left SENDING, "bchand:hz,tg" side B a DMR channel. Sending needs a DMR channel; the simulator has no DMR voice, but a text goes out without
# it. Galena sends only on OK: leaving the screen never sends, a failed send stays in the chat, and a
# refusal leaves the text typed. The image and the screen land in build/.
sim=${SIM:-build/sim}; fails=0; n=0
python3 - build/chats_test.bin <<'PY'
import struct, sys
def rec(name, rx, tg, ts, tx=None):
    r = bytearray(40); r[0:len(name)] = name.encode(); struct.pack_into('<II', r, 14, rx, rx - 7600000 if tx is None else tx)
    r[26] = 2; r[27] = 1; r[28] = 1 | (0x10 if ts == 2 else 0); struct.pack_into('<I', r, 30, tg); return bytes(r)
chs = [('AT1', 438000000, 2141, 1), ('AT2', 438100000, 9, 2), ('AT3', 438200000, 9, 1, 0), ('AT1', 438000000, 2141, 1, 431000000)]
img = bytearray(b'\xFF' * (48 * 4096))
e = bytearray(24); e[0:2] = b'AT'; struct.pack_into('<HH', e, 16, 0, len(chs))
hdr = bytearray(16); hdr[0:4] = b'WXC1'; struct.pack_into('<HH', hdr, 4, 1, len(chs)); img[0:16] = hdr; img[16:40] = e
for i in range(len(chs)): struct.pack_into('<H', img, 4096 + 2 * i, i); img[3 * 4096 + 40 * i:3 * 4096 + 40 * i + 40] = rec(*chs[i])
open(sys.argv[1], 'wb').write(img)
PY
P="v0=0,v1=4,x254=3,d=3136001"
AT="sel:0,0"
CHATS="open:250"
run() { SIM_FLASH=/nonexistent SIM_CODEC=1 SIM_CH=build/chats_test.bin SIM_POKE="$P" $sim "quiet $AT t:300 $1" build/chats_test.rgb565 | tr -d '\n'; }
runat() { SIM_FLASH=/nonexistent SIM_CODEC=1 SIM_CH=build/chats_test.bin SIM_POKE="$P" $sim "quiet sel:0,$1 t:300 $2" build/chats_test.rgb565 | tr -d '\n'; }
runf() { SIM_DMRFAIL=1 SIM_FLASH=/nonexistent SIM_CODEC=1 SIM_CH=build/chats_test.bin SIM_POKE="$P" $sim "quiet $AT t:300 $1" build/chats_test.rgb565 | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }

# a received private text makes a chat with one unread; opening it clears the unread
check "a received text opens a chat with one unread" \
	"$(run "dmrtext:3106789 $CHATS chdump")" "1|3106789p:1:HELLO FROM DMR|"
check "opening the chat clears the unread" \
	"$(run "dmrtext:3106789 $CHATS down ok chstate chdump")" "1|3106789|0||1|3106789p:0:HELLO FROM DMR|"
# a talk group text makes a group chat
check "a talk group text makes a group chat" \
	"$(run "dmrtextg:2141 $CHATS chdump")" "1|2141g:1:HELLO FROM DMR|"
# typing and OK sends on the channel in use: the destination, slot and colour code
check "OK sends on the channel's slot and colour code" \
	"$(run "dmrtext:3106789 $CHATS down ok 4 chstate ok t:300 chtx chmsgs")" "1|3106789|0|G|1|430400000|3106789|0|1|1|2|3106789>3136001:0000:HELLO FROM DMR|3136001>3106789:1002:G|"
# leaving the screen does not send
check "leaving the screen does not send" \
	"$(run "dmrtext:3106789 $CHATS down ok 4 back back chtx chstate")" "0|0|0|0|0|0|0|3106789|0||"
# a failed send stays Not sent, and is not repeated after leaving and coming back
check "a failed send is not sent" \
	"$(runf "dmrtext:3106789 $CHATS down ok 4 ok t:300 chmsgs")" "2|3106789>3136001:0000:HELLO FROM DMR|3136001>3106789:1003:G|"
check "the failed send stays failed after a visit" \
	"$(runf "dmrtext:3106789 $CHATS down ok 4 ok t:300 back back $CHATS down ok t:300 chtx chstate chmsgs")" "1|430400000|3106789|0|1|1|1|3106789|0||2|3106789>3136001:0000:HELLO FROM DMR|3136001>3106789:1003:G|"
# a refused send leaves the text typed and nothing goes out
check "not on DMR: the send is refused and nothing goes out" \
	"$(run "dmrtext:3106789 vfo:438500000 vfomode:0 $CHATS down ok 4 ok t:300 chtx chstate")" "0|0|0|0|0|0|1|3106789|0|G|"
# the shared key-up checks refuse a text and keep it typed
check "a receive-only channel refuses and keeps the text" \
	"$(runat 2 "dmrtext:3106789 $CHATS down ok 4 ok t:300 chtx chstate cttoast")" "0|0|0|0|0|0|1|3106789|0|G|Receive-only channel(no TX frequency set)|"
check "a busy channel refuses and keeps the text" \
	"$(run "st:0,438000000,-50 set:13,1 t:100 dmrtext:3106789 $CHATS down ok 4 ok t:300 chtx chstate cttoast")" "0|0|0|0|0|0|1|3106789|0|G|Channel busy|"
check "a PC session writing refuses and keeps the text" \
	"$(run "pcw:1 dmrtext:3106789 $CHATS down ok 4 ok t:300 chtx chstate cttoast")" "0|0|0|0|0|0|1|3106789|0|G|Settings are being written|"
check "a frequency outside the TX limits refuses and keeps the text" \
	"$(run "vfomode:1 vfo:500000000 dmrtext:3106789 $CHATS down ok 4 ok t:300 chtx chstate cttoast")" "0|0|0|0|0|0|1|3106789|0|G|No transmitter on this frequencyTX: 136-174, 400-470 MHz|"
# a channel changed while typing refuses that one press, then sends on the new channel
check "a channel changed while typing refuses one OK and sends on the new channel" \
	"$(run "dmrtext:3106789 $CHATS down ok 4 sel:0,1 ok cttoast ok t:300 chtx chstate")" "Channel changed, press OK again|1|430500000|3106789|0|2|1|1|3106789|0||"
# two channels with the same name and receive frequency but another transmit frequency are still two channels
check "a channel with the same name but another transmit frequency refuses one OK" \
	"$(run "dmrtext:3106789 $CHATS down ok 4 sel:0,3 ok cttoast ok t:300 chtx")" "Channel changed, press OK again|1|431000000|3106789|0|1|1|"
# a scan stops on OK and the send goes on the channel shown, never on another one
check "a scan stops and the send goes on the channel shown" \
	"$(run "dmrtext:3106789 $CHATS down ok 4 scanon t:80 ok cttoast ok t:300 chtx hz")" "Channel changed, press OK again|1|430500000|3106789|0|2|1|438100000|"
# a text heard or a state change redraws the chat on the tick, without a key
check "a sent text's state change redraws the chat" \
	"$(run "dmrtext:3106789 $CHATS down ok 4 ok t:1200 chrew")" "3/3|"
check "a text heard while the chat is open redraws it" \
	"$(run "dmrtext:3106789 $CHATS down ok t:1200 dmrtext:3106789 t:1200 chrew")" "2/2|"
# PTT ends a text early: Not sent, and a later voice over does not mark it Sent or resend it
check "PTT ends a text as Not sent and a later voice over does not resend it" \
	"$(run "dmrtext:3106789 $CHATS down ok 4 ok PTT PTTUP PTT PTTUP t:300 chmsgs chtx")" "2|3106789>3136001:0000:HELLO FROM DMR|3136001>3106789:1003:G|1|430400000|3106789|0|1|1|"
# with two SENDING entries (one left by a cut-off text) the one just sent is the one marked
check "with two SENDING entries the one just sent is marked" \
	"$(run "dmrsending:3106789 dmrtext:3106789 $CHATS down ok 4 ok t:100 chmsgs")" "3|3136001>3106789:1001:OLD|3106789>3136001:0000:HELLO FROM DMR|3136001>3106789:1002:G|"
# in dual watch on side B the Via line shows side A, and the text goes out there
check "in dual watch on B the Via line shows side A and the text goes out there" \
	"$(run "open:213 ok open:-1 bchand:439000000,9 st:0,439000000,-60 t:1500 dmrtext:3106789 $CHATS down ok 4 chvia ok t:300 chtx")" "Via AT1  438.000  TS1|1|430400000|3106789|0|1|1|"
# the full message store keeps the newest 32
many=$(python3 -c "print(' '.join(['dmrtext:3106789'] * 35))")
check "the store keeps the newest 32 texts" \
	"$(run "$many $CHATS chmsgs" | cut -d'|' -f1)" "32"
echo "$n checks, $fails failed"; [ $fails = 0 ]
