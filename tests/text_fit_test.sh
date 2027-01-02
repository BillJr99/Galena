#!/bin/sh
# Text that the screen or its panel would cut off is reported by gfx_text when the simulator is built with
# -DSIM_FITCHECK (fit_report, src/gfx.c), which measures every string with gfx_text_w. Run every app and tool
# and fail on any report, so a hint or a label cannot grow past the screen again. Needs gcc only.
sim=build/sim_fit
if [ ! -x "$sim" ]; then
	gcc -O1 -w -DGALENA_SIM -DSIM_FITCHECK -Isrc -o "$sim" sim/sim.c sim/sim_hw.c src/gfx.c src/ui.c src/gps.c src/geo.c \
		src/region.c src/bandplan.c src/tonefind.c src/radio.c src/widetap.c src/tetra/*.c src/tetra/speech/*.c src/ssdv.c src/rs8.c src/chans.c src/chmode.c src/contacts.c src/track.c src/settings.c \
		src/repeaters.c src/aprs.c src/aprs_map.c src/afsk.c src/ax25.c src/fx25.c src/il2p.c src/aprs_fmt.c src/pocsag.c \
		src/flex.c src/same.c src/sstv.c src/sstvtx.c src/sats.c src/sgp4.c src/fmath.c src/analog.c \
		src/wxtext.c src/t3.c src/conplus.c src/capplus.c src/boot.c src/iddb.c src/pcread.c src/inbox.c src/rds.c src/bench.c src/ais.c src/hdlc.c src/fsk9600.c src/aisrx.c || exit 1
fi
poke="gps v1=4,m0=146520000,x26=1,x230=64,x231=34,x232=62,x233=0,x234=180,x235=23,x236=143,x237=255"
fails=0; n=0
run() { n=$((n + 1)); out=$(SIM_FLASH=/nonexistent SIM_POKE="$poke" $sim "$1" build/text_fit_test.rgb565 2>&1 | grep '^FIT ')
	[ -n "$out" ] && { echo "FAIL $1"; echo "$out"; fails=$((fails + 1)); }; }
for i in $(seq 0 49); do run "open:$((200 + i)) t:300"; done
for i in $(seq 0 10); do run "open:$((100 + i)) t:300"; done
run "open:111 t:600"
run "open:111 ok # t:600"
run "open:998 t:300"
run "open:999 t:300"
# 1.7 (PR #180): the Home name line drops to the small size and cuts with ".." when a channel's name is too wide
run "ysfch:WWWWWWWWWWWWWW,146520000,9 t:300"
run "vfo:446106250 t:300"	# 1.7: the 6.25 kHz home frequency line, with the small 10 Hz digits
run "open:214 up t:300"	# 1.7: the radio's clock screen (Up on the clock app)
# Ships AIS: the widest fields (a 20-character name, call sign and destination, 179.99999 W /
# 89.99999 N, 102.2 kn, 359.9 deg) and the two-line wide-tap refusal must fit
run "aisfake:1 aisopen aisfeed:build/ais_wide.bin aisrun:3000 ok t:300"
run "aisfake:0 aisopen t:300"
echo "$n screens, $fails failed"
[ $fails = 0 ]
