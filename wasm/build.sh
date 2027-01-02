#!/bin/sh
# The web emulator (wavexradio.com/dm32/try): the UI and radio code for WebAssembly. No codeplug, no private zone.
cd "$(dirname "$0")/.."
# src/bandplan.c arrived on main after this branch's base: include it when the tree has it.
bandplan=""
if [ -f src/bandplan.c ]; then bandplan="src/bandplan.c"; fi
clang ${VOICE_DIR:+-DVOICE_AMBE -I"$VOICE_DIR" -Isrc -Isrc/mbe} --target=wasm32 -O2 -nostdlib -ffreestanding -DWASM -Iwasm/inc -Wl,--no-entry -Wl,--export-memory -Wl,-z,stack-size=262144 -Wl,--strip-all \
 -o build/wavex-dm32.wasm wasm/web.c wasm/demo.c sim/sim_hw.c src/gfx.c src/ui.c src/gps.c src/geo.c src/region.c $bandplan src/tonefind.c src/radio.c src/widetap.c src/ais.c src/hdlc.c src/fsk9600.c src/aisrx.c src/tetra/*.c src/tetra/speech/*.c src/aprs_map.c src/ssdv.c src/rs8.c src/chans.c src/chmode.c src/contacts.c src/track.c src/settings.c src/repeaters.c src/aprs.c src/afsk.c src/ax25.c src/fx25.c src/il2p.c src/aprs_fmt.c src/pocsag.c src/flex.c src/same.c src/sstv.c src/sstvtx.c src/sats.c src/sgp4.c src/fmath.c src/mini.c src/analog.c src/wxtext.c src/t3.c src/conplus.c src/capplus.c src/boot.c src/iddb.c src/bench.c src/pcread.c src/inbox.c src/rds.c
