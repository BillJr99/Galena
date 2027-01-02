# SPDX-License-Identifier: GPL-3.0-or-later
# WaveX for the Baofeng DM-32
#   make            firmware: build/wavex-dm32.bin (raw image for 0x0300C000) and build/wavex-dm32-baofeng.bin
#   make sim        the PC simulator: build/sim
#   make test       the APRS tests on the PC (AX.25, FX.25, IL2P, the AFSK demodulator, the APRS formats)
#   make demo       build and serve the local browser emulator
#   make VOICE_DIR=folder [sim | test | wasm]   the same with the AMBE voice source, which is not in this repository, taken
#                   from a folder of your own (DEVELOPING.md). A folder local-voice/ here is used by itself;
#                   VOICE_DIR= (empty) builds without it
#   make VOICE_DIR=folder local-voice-install   firmware plus a standalone installer page for your own use only
#                   (local-install.html, never a release); VOICE_DIR must be named on the command line
TC     ?= $(HOME)/tc/csky-elf/bin/csky-elf-
DEMO_PORT ?= 8766
VOICE_DIR ?= $(if $(wildcard local-voice/ambe.c),local-voice)
export VOICE_DIR
ifneq ($(filter local-voice-install,$(MAKECMDGOALS)),)
ifneq ($(origin VOICE_DIR),command line)
$(error local-voice-install needs VOICE_DIR=path/to/folder on the command line)
endif
ifeq ($(strip $(VOICE_DIR)),)
$(error local-voice-install needs VOICE_DIR=path/to/folder on the command line)
endif
endif

ifneq ($(VOICE_DIR),)
ifeq ($(wildcard $(VOICE_DIR)/ambe.c),)
$(error VOICE_DIR=$(VOICE_DIR) holds no voice source)
endif
VOICEFLAGS = -DVOICE_AMBE -I$(VOICE_DIR) -Isrc -Isrc/mbe
V_FEC   = $(VOICE_DIR)/ambe.c
V_CODEC = $(VOICE_DIR)/codec.c $(V_FEC)
V_TAB   = $(VOICE_DIR)/mbe2400_tab.c
V_MBE   = $(VOICE_DIR)/mbe2400.c $(VOICE_DIR)/mbe2400_frame.c
V_GOLAY = $(VOICE_DIR)/golay.c
V_DSTAR = $(V_MBE) $(V_TAB) $(V_GOLAY)
endif
CC      = $(TC)gcc
OBJCOPY = $(TC)objcopy
SIZE    = $(TC)size
CFLAGS  = $(EXTRA) $(VOICEFLAGS) -mcpu=ck803s -Os -g -ffunction-sections -fdata-sections -Wall -Wextra -Wno-unused-parameter \
          -ffreestanding -fno-builtin -std=gnu11
LDFLAGS = -nostdlib -nostartfiles -Wl,--gc-sections -Wl,-Map=$(@:.elf=.map) -T src/link.ld
SRC = src/start.S src/irq.S src/mini.c src/main.c src/led.c src/boot.c src/board.c src/lcd.c src/keys.c src/gfx.c src/ui.c src/gps.c src/geo.c src/region.c src/bandplan.c src/tonefind.c src/rf.c src/bcast.c src/rds.c src/radio.c src/widetap.c src/ais.c src/hdlc.c src/fsk9600.c src/aisrx.c src/tetra/monitor.c src/tetra/tetra_burst.c src/tetra/tetra_code.c src/tetra/tetra_dl.c src/tetra/tetra_dmo.c src/tetra/tetra_fm.c src/ssdv.c src/rs8.c src/chans.c src/chmode.c src/contacts.c src/track.c src/flash.c src/cal.c src/c7000.c src/settings.c src/digivoice.c src/codec_module.c src/repeaters.c src/aprs.c src/aprs_map.c src/afsk.c src/ax25.c src/fx25.c src/il2p.c src/aprs_fmt.c src/pocsag.c src/flex.c src/same.c src/sstv.c src/sstvtx.c src/sats.c src/sgp4.c src/fmath.c $(V_CODEC) src/dmr.c src/voice.c src/fsk4.c src/nxdn.c src/p25.c src/p25fec.c src/p25tx.c src/phy.c src/nxdnfec.c src/nxdntx.c src/analog.c src/dpmr.c src/ysf.c src/ysf_gps.c src/ysftx.c src/conceal.c src/wxtext.c src/iddb.c src/net.c src/port.c src/bench.c src/pcread.c src/hotspot.c src/rf/dmrFec.c src/rf/dmr_lc.c src/rf/dmrDataFrame.c src/t3.c src/conplus.c src/m17.c src/m17meta.c src/dstar.c src/c2/codec2_fixed_3200.c src/c2/codec2_hifi_3200_dec.c src/c2/pack.c $(V_TAB) src/mbe/mbe_dsp.c src/mbe/mbe_est.c src/mbe/mbe_q.c src/mbe/mbe_synth.c src/mbe/mbe_tab.c src/mbe/imbe_enc.c src/mbe/imbe_tab.c src/mbe/imbe_dec.c src/inbox.c src/msgkeep.c src/tetra/speech/gtv1.c src/tetra/speech/speech.c src/tetra/speech/tetra_acelp_decoder.c src/tetra/speech/tetra_acelp_dsp.c src/tetra/speech/tetra_air.c src/capplus.c
IMBE    = $(wildcard src/imbe/*.c)
# EA7JRS: the signal path built for speed (-O2) and the rest for size (-Os). The demodulators, the FEC and the
# vocoders run all the time in the digital modes (Radio check's DSP %: half the CPU on P25), and the flash has room
# (+12 KB). Loops are not turned into calls to mini.c's byte-at-a-time memset / memcpy
# (1.5: not the DMR path, which stays built as in 1.4: dmr.c, rf/dmrFec.c and the speaker side, voice.c)
FAST    = src/fsk4.c src/p25.c src/p25fec.c src/p25tx.c src/phy.c src/nxdn.c src/nxdnfec.c src/nxdntx.c \
          src/conceal.c src/m17.c src/m17meta.c src/dstar.c src/ysf.c src/ysftx.c src/dpmr.c src/dpmrfec.c src/afsk.c \
          src/analog.c src/gfx.c src/fsk9600.c src/c2/codec2_fixed_3200.c src/c2/codec2_hifi_3200_dec.c \
          $(V_MBE) src/mbe/mbe_dsp.c src/mbe/mbe_est.c src/mbe/mbe_q.c \
          src/mbe/mbe_synth.c $(V_GOLAY) src/mbe/imbe_enc.c src/mbe/imbe_dec.c
FASTOBJ = $(patsubst src/%.c,build/fast/%.o,$(patsubst $(VOICE_DIR)/%.c,build/fast/voice/%.o,$(FAST)))

all: build/wavex-dm32.bin build/wavex-dm32-baofeng.bin

# the IMBE vocoder (third-party, GPL-3.0): its own object, warnings off
build/imbe.o: $(IMBE) src/imbe/*.h | build
	# one unit at -O2: the many small fixed-point helpers (basicop2.c) inline into the vocoder's loops
	cat $(IMBE) > build/imbe_all.c
	$(CC) -mcpu=ck803s -O2 -ffreestanding -std=gnu11 -w -Isrc/imbe -c -o $@ build/imbe_all.c

# rewritten only when VOICE_DIR changes: then everything is compiled again
build/voice-dir: FORCE | build
	@echo '$(VOICE_DIR)' | cmp -s - $@ || echo '$(VOICE_DIR)' > $@
FORCE:

build/fast/%.o: src/%.c src/*.h build/voice-dir | build
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -O2 -fno-tree-loop-distribute-patterns -Wno-maybe-uninitialized -c -o $@ $<
ifneq ($(VOICE_DIR),)
build/fast/voice/%.o: $(VOICE_DIR)/%.c src/*.h build/voice-dir | build
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -O2 -fno-tree-loop-distribute-patterns -Wno-maybe-uninitialized -c -o $@ $<
endif

# Link the same firmware without the roads to measure both the data and the drawing code.
build/wavex-dm32.elf build/no-roads.elf: Makefile src/link.ld $(filter-out $(FAST),$(SRC)) $(FASTOBJ) build/imbe.o src/*.h src/tetra/*.h src/*.inc build/voice-dir | build
	$(CC) $(CFLAGS) $(if $(filter build/no-roads.elf,$@),-DNO_APRS_ROADS) $(LDFLAGS) -o $@ $(filter-out $(FAST),$(SRC)) $(FASTOBJ) build/imbe.o -lgcc
	$(SIZE) $@

build/wavex-dm32.bin: build/wavex-dm32.elf build/no-roads.elf
	$(OBJCOPY) -O binary build/no-roads.elf build/no-roads.raw
	$(OBJCOPY) -O binary $< $@.tmp
	@bytes=$$(( $$(wc -c < $@.tmp) - $$(wc -c < build/no-roads.raw) )); \
	 echo "APRS highways: $$bytes of 73728 bytes"; \
	 test "$$bytes" -le 73728 || { echo "APRS highway budget exceeded" >&2; exit 1; }
	mv $@.tmp $@

# The Baofeng firmware file layout: "BFUV32-V2", 0xFF to 0xFD, "END", then the image at 0x100
build/wavex-dm32-baofeng.bin: build/wavex-dm32.bin
	python3 -c "import sys; h=bytearray(b'\xff'*256); h[0:9]=b'BFUV32-V2'; h[0xFD:0x100]=b'END'; \
	open('$@','wb').write(bytes(h)+open('$<','rb').read())"

# Local-only voice build and installer page: VOICE_DIR must be named on the command
# line (the local-voice/ default does not count, so an unattended `make` can never
# take this route). The installer lands at local-install.html, which git ignores;
# releases always build without voice (release/README.md).
local-voice-install: build/wavex-dm32.bin
	python3 tools/make_flasher.py local
	cp build/wavex-dm32-installer.html local-install.html
	@echo "Local voice installer: local-install.html (your own use only, not for release)"

# The hosted sim uses libc's string/stdio: src/mini.c is the freestanding firmware's own, and its
# no-op printf would silence every SIM_* test report (rows_test, chmode_test) on a PC build.
sim: | build
	gcc $(EXTRA) $(VOICEFLAGS) -DGALENA_SIM -O1 -Wall -Wextra -Wno-unused-parameter -o build/sim sim/sim.c sim/sim_hw.c src/gfx.c src/ui.c src/gps.c src/geo.c src/region.c src/bandplan.c src/tonefind.c src/radio.c src/widetap.c src/ais.c src/hdlc.c src/fsk9600.c src/aisrx.c src/tetra/monitor.c src/tetra/tetra_burst.c src/tetra/tetra_code.c src/tetra/tetra_dl.c src/tetra/tetra_dmo.c src/tetra/tetra_fm.c src/tetra/speech/speech.c src/tetra/speech/tetra_acelp_decoder.c src/tetra/speech/tetra_acelp_dsp.c src/tetra/speech/tetra_air.c src/ssdv.c src/rs8.c src/chans.c src/chmode.c src/contacts.c src/track.c src/settings.c src/repeaters.c src/aprs.c src/aprs_map.c src/afsk.c src/ax25.c src/fx25.c src/il2p.c src/aprs_fmt.c src/pocsag.c src/flex.c src/same.c src/sstv.c src/sstvtx.c src/sats.c src/sgp4.c src/fmath.c src/analog.c src/wxtext.c src/t3.c src/conplus.c src/boot.c src/iddb.c src/bench.c src/pcread.c src/inbox.c src/rds.c src/capplus.c
	gcc -O1 -g -Wall -Wextra -Werror -Isrc/tetra/speech -fsanitize=address,undefined -fno-sanitize-recover=all -o build/tetra_speech_bounds tests/tetra/speech_bounds_test.c src/tetra/speech/*.c
	./build/tetra_speech_bounds
tetra-radio-test: | build
	gcc -O1 -g -Wall -Wextra -Werror -Isrc -Isrc/tetra -Isrc/tetra/speech -fsanitize=address,undefined -fno-sanitize-recover=all -o build/tetra_radio_test tests/tetra/tetraRadioTest.c src/tetra/tetra_burst.c src/tetra/tetra_code.c src/tetra/tetra_dl.c src/tetra/tetra_dmo.c src/tetra/tetra_fm.c src/tetra/speech/speech.c src/tetra/speech/tetra_acelp_decoder.c src/tetra/speech/tetra_acelp_dsp.c src/tetra/speech/tetra_air.c
	./build/tetra_radio_test
codec-voice-remove-test: | build
	python3 tools/tetra/gen_gtv1_vectors.py --header build/gtv1_vectors.h
	gcc -O1 -g -Wall -Wextra -Werror -Isrc -Isrc/tetra/speech -Ibuild -o build/codec_voice_remove_test tests/tetra/codecVoiceRemoveTest.c src/codec_module.c src/tetra/speech/gtv1.c
	./build/codec_voice_remove_test
text-pixels-test: sim | build
	gcc -O1 -w -Isrc -o build/text_render tools/galena/tests/text_render.c src/gfx.c
	sh tests/text_pixels_test.sh

APRS_TEST = src/ax25.c src/fx25.c src/il2p.c src/afsk.c src/aprs_fmt.c
# EA7JRS: the WA8LMF TNC Test CD through the APRS receiver (tests/tnc_cd_test.c says how to make its tracks)
tnccd: | build
	gcc -O2 -Wall -Wextra -Isrc -o build/tnc_cd_test tests/tnc_cd_test.c src/afsk.c src/ax25.c src/fx25.c src/il2p.c

# EA7JRS (WaveX 1.7): 15-byte AX.25 S and U frames through AX.25, FX.25 and IL2P
ax25short: | build
	gcc -O2 -Wall -Wextra -Isrc -o build/ax25_short_test tests/ax25_short_test.c src/ax25.c src/fx25.c src/il2p.c
	./build/ax25_short_test

# William Mongan: the P25 control-channel parser (src/p25.c tsbk / p25t_grant), which had no host test
p25trunk: | build
	gcc -O1 -w -Isrc -o build/p25_trunk_test tests/p25_trunk_test.c src/p25fec.c src/fsk4.c src/conceal.c src/mini.c
	./build/p25_trunk_test

# Tools > Key test: no key starts a transmission while its screen is open.
.PHONY: keytest-ptt
keytest-ptt: | sim
	sh tests/sim_keytest_ptt_test.sh

# The transmit policy: the real tx_policy_ok()/rf_tx_why() from src/rf.c.
.PHONY: txpolicy
txpolicy: | build
	gcc -O1 -w -Isrc -o build/tx_policy_test tests/tx_policy_test.c
	./build/tx_policy_test

# Every named Settings row is in a group and every app is opened from somewhere.
.PHONY: settings-reach
settings-reach:
	python3 -I tests/settings_reach_test.py

test: widetap-test
.PHONY: widetap-test
widetap-test: | build
	gcc -O2 -Wall -Wextra -Werror -DWIDETAP_TEST -o build/widetap_test tests/widetap_test.c src/widetap.c
	./build/widetap_test

# Tools > Ships AIS: the message fields, the HDLC framing and the 9600 bit/s GMSK receiver on the host
.PHONY: ais
ais: | build
	gcc -O1 -w -Isrc -o build/ais_test tests/ais_test.c src/ais.c src/hdlc.c src/fsk9600.c -lm
	./build/ais_test
	gcc -O1 -w -Isrc -o build/aisrx_test tests/aisrx_test.c src/aisrx.c src/ais.c src/hdlc.c src/fsk9600.c src/geo.c -lm
	./build/aisrx_test

# The app's glue through the simulator's fake wide tap (tests/ais_glue_test.sh)
aisgen: | build
	gcc -O1 -w -Isrc -o build/ais_gen tests/ais_gen.c src/ais.c src/hdlc.c src/fsk9600.c -lm
aisrx: sim aisgen
	./build/ais_gen build/ais_capture.bin build/ais_wide.bin > /dev/null
	sh tests/ais_glue_test.sh

# Check the channel records returned by the cable read command.
.PHONY: pcreadchans
pcreadchans: | build
	gcc -O1 -Wall -Wextra -Isrc -o build/pcread_chans_test tests/pcread_chans_test.c src/chans.c src/pcread.c
	./build/pcread_chans_test

# The Capacity Plus, Hytera XPT and Connect Plus control decoders under ASan and UBSan: every opcode
# and length field, 20,000 random blocks from one seed, wrong CRCs, unmapped channels, a rest channel
# that moves mid-call, and sites with none and with the maximum of repeaters
.PHONY: trunk-fuzz
trunk-fuzz: | build
	gcc -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Isrc \
	     -Wl,--defsym=dvmem=window+64 \
	     -o build/trunk_fuzz_test tests/trunk_fuzz_test.c src/t3.c src/conplus.c src/capplus.c
	./build/trunk_fuzz_test

# William Mongan: the weak voice gate (src/voice.h), built weak (no definition: null, plays) and strong (a stub:
# the channel's answer is used)
.PHONY: gate_link
gate_link: | build
	gcc -O1 -w -Isrc -o build/gate_link_weak tests/gate_link_test.c
	./build/gate_link_weak
	gcc -O1 -w -DGATE_STRONG -Isrc -o build/gate_link_strong tests/gate_link_test.c
	./build/gate_link_strong

# The five decoder drop polls: the same harness built weak (plays everything) and strong -DGATE_DROP
# (the channel keeps the call from the speaker). Each harness encodes its own expectation.
.PHONY: gate_drop
gate_drop: | build
	gcc -O2 -w -DP25_AIRTEST -DGATE_DROP -Isrc -o build/p25_gate_drop tests/p25_air_test.c src/p25.c src/fsk4.c src/p25fec.c src/conceal.c src/mini.c -lm
	gcc -O1 -w $(VOICEFLAGS) -DGATE_DROP -Isrc -o build/nxdn_gate_drop tests/nxdn_loop.c src/nxdn.c src/nxdntx.c src/nxdnfec.c src/fsk4.c $(V_FEC) src/conceal.c src/mini.c src/digivoice.c src/codec_module.c src/tetra/speech/gtv1.c -lm
	gcc -O1 -w -DGATE_DROP -Isrc -o build/m17_gate_drop tests/m17_loop.c src/m17.c src/m17meta.c src/fsk4.c src/c2/codec2_fixed_3200.c src/c2/codec2_hifi_3200_dec.c src/c2/pack.c src/mini.c -lm
	gcc -O2 -w -DGATE_DROP -Isrc -o build/dpmr_gate_drop tests/dpmr_span_test.c src/dpmr.c src/dpmrfec.c src/fsk4.c src/conceal.c src/digivoice.c src/codec_module.c src/tetra/speech/gtv1.c -lm
	gcc -O1 -w -Isrc -o build/gate_drop_ysf_weak tests/gate_drop_ysf.c src/ysf_gps.c src/conceal.c src/p25fec.c src/digivoice.c src/codec_module.c src/tetra/speech/gtv1.c
	gcc -O1 -w -DGATE_DROP -Isrc -o build/gate_drop_ysf_strong tests/gate_drop_ysf.c src/ysf_gps.c src/conceal.c src/p25fec.c src/digivoice.c src/codec_module.c src/tetra/speech/gtv1.c
	sh tests/gate_drop_test.sh

# The codec module's refusals with a made-up test module (tests/codec_module_test.c)
.PHONY: codecmodule
codecmodule: | build
	gcc -O2 -Wall -Wextra -Wno-unused-parameter -Isrc -o build/codec_module_test tests/codec_module_test.c src/codec_module.c src/tetra/speech/gtv1.c
	./build/codec_module_test

# The HDLC framing decoder and its encoder (src/hdlc.c), with the same made-up frames.
.PHONY: hdlctest
hdlctest: | build
	gcc -O2 -Wall -Wextra -Isrc -o build/hdlc_test tests/hdlc_test.c src/hdlc.c
	./build/hdlc_test

msgkeeptest: | build
	gcc -O2 -Wall -Wextra -Isrc -o build/msgkeep_test tests/msgkeep_test.c src/msgkeep.c src/inbox.c
	./build/msgkeep_test

.PHONY: hotspottest
hotspottest: | build
	gcc -O2 -w -Isrc -o build/hotspot_test tests/hotspot_test.c src/hotspot.c src/rf/dmr_lc.c src/rf/dmrDataFrame.c src/rf/dmrFec.c -lm
	./build/hotspot_test

# Apps' receiver state through Quick settings, SK2 = Scan, the FM button's home and an incoming call
.PHONY: appleavetest
appleavetest: sim
	sh tests/app_leave_test.sh

# Generated TETRA signals only. Keep this target out of the radio and simulator.
.PHONY: tetra-host
tetra-host: | build
	gcc -O2 -Wall -Wextra -Werror -ffreestanding -r -nostdlib -DTETRA_NO_VOICE -o build/tetra_host.o src/tetra/*.c
	@nm -u build/tetra_host.o > build/tetra_imports.txt
	@awk '$$NF !~ /^(memcpy|memmove|memset)$$/ { print "Unexpected receiver dependency:", $$NF; bad=1 } END { exit bad }' build/tetra_imports.txt
	gcc -O2 -Wall -Wextra -Werror -Isrc/tetra -o build/tetra_tmo tests/tetra/tetraTest.c build/tetra_host.o -lm
	gcc -O2 -Wall -Wextra -Werror -Isrc/tetra -o build/tetra_dmo tests/tetra/tetraDmoTest.c build/tetra_host.o -lm
	./build/tetra_tmo
	./build/tetra_dmo
	gcc -O2 -Wall -Wextra -Werror -Isrc/tetra/speech -o build/tetra_speech tests/tetra/speech_test.c src/tetra/speech/*.c
	./build/tetra_speech
	python3 tools/tetra/gen_gtv1_vectors.py --header build/gtv1_vectors.h
	gcc -O2 -Wall -Wextra -Werror -Isrc/tetra/speech -Ibuild -o build/gtv1_test tests/tetra/gtv1_test.c src/tetra/speech/gtv1.c
	./build/gtv1_test

# The tests that run on the PC (the ones that need other projects' reference code are not here)
test: tetra-host tetra-radio-test codec-voice-remove-test text-pixels-test settings-reach keytest-ptt txpolicy sim ax25short p25trunk ais aisrx pcreadchans gate_link gate_drop codecmodule hdlctest msgkeeptest hotspottest appleavetest
	python3 tools/tetra/gen_gtv1_vectors.py --check
	sh tests/sim_tx_key_test.sh
	sh tests/scope_test.sh
	sh tests/tx_exclusive_test.sh
	sh tests/app_fm_only_test.sh
	sh tests/tetra_tool_test.sh
	sh tests/mdc_home_test.sh
	sh tests/mdc_recent_test.sh
	python3 -I tests/mdc_display_test.py
	gcc -O2 -Wall -Wextra -Wno-unused-parameter -Isrc -o build/aprs_test tests/aprs_test.c tests/aprs_fmt_test.c $(APRS_TEST) -lm
	./build/aprs_test
	gcc -O2 -Wall -Wextra -Isrc -o build/m17_refl_test tests/m17_refl_test.c
	./build/m17_refl_test
	gcc -O2 -Wall -Wextra -Wno-unused-parameter -DAPRS_TEST_DUE -Isrc -o build/aprs_core_test tests/aprs_core_test.c src/aprs.c src/gps.c src/geo.c src/fmath.c $(APRS_TEST) -lm
	./build/aprs_core_test
	gcc -O2 -Wall -Wextra -Wno-unused-parameter -Isrc -o build/ysf_gps_test tests/ysf_gps_test.c src/ysf_gps.c $(APRS_TEST) -lm
	./build/ysf_gps_test
	gcc -O2 -w -DYSFTX_TEST $(VOICEFLAGS) -Isrc -o build/ysf_gm_test tests/ysf_gm_test.c src/ysf_gps.c src/ysftx.c $(V_FEC) src/conceal.c src/p25fec.c src/digivoice.c src/codec_module.c src/tetra/speech/gtv1.c -lm
	./build/ysf_gm_test
	gcc -O2 -w -Isrc -o build/ysf_wxlist_test tests/ysf_wxlist_test.c src/ysf_gps.c src/conceal.c src/p25fec.c src/digivoice.c src/codec_module.c src/tetra/speech/gtv1.c -lm
	./build/ysf_wxlist_test
	gcc -O2 -Wall -Wextra -Wno-unused-parameter -Isrc -o build/gps_test tests/gps_test.c src/gps.c
	./build/gps_test
	gcc -O2 -Wall -Wextra -Isrc -o build/geo_test tests/geo_test.c src/geo.c -lm
	./build/geo_test
	gcc -O2 -Wall -Wextra -Wno-unused-parameter -Isrc -o build/iddb_mdc_test tests/iddb_mdc_test.c src/iddb.c
	./build/iddb_mdc_test
	gcc -O2 -Wall -Wextra -Isrc -o build/contacts_host tests/contacts_host.c src/contacts.c
	./build/contacts_host
	gcc -O2 -Wall -Wextra -Isrc -o build/theme_test tests/theme_test.c src/gfx.c -lm
	./build/theme_test
	gcc -O2 -Wall -Wextra $(VOICEFLAGS) -Isrc -o build/dstar_gw_test tests/dstar_gw_test.c src/dstar.c src/fsk4.c -lm
	./build/dstar_gw_test
	gcc -O2 -Wall -Wextra -Isrc -o build/led_test tests/led_test.c src/led.c
	./build/led_test
	gcc -O2 -Wall -Wextra -Isrc -o build/sats_test tests/sats_test.c src/sats.c src/sgp4.c -lm
	./build/sats_test
	gcc -O2 -Wall -Wextra -Isrc -o build/tonefind_test tests/tonefind_test.c src/tonefind.c -lm
	./build/tonefind_test
	gcc -O2 -Wall -Wextra -Isrc -o build/fmpre_test tests/fmpre_test.c
	./build/fmpre_test
	gcc -O2 -Wall -Wextra -Isrc -o build/rds_test tests/rds_test.c src/rds.c
	./build/rds_test
	gcc -O2 -w -Isrc -o build/fsk4_idle_test tests/fsk4_idle_test.c src/fsk4.c -lm
	./build/fsk4_idle_test
	gcc -O2 -Wall -Wextra -Isrc -o build/knob_test tests/knob_test.c
	./build/knob_test
	gcc -O2 -Wall -Wextra -Isrc -o build/bandplan_test tests/bandplan_test.c src/bandplan.c
	./build/bandplan_test
	gcc -O2 -Wall -Wextra -Isrc -o build/inbox_test tests/inbox_test.c src/inbox.c
	./build/inbox_test
	gcc -O2 -Wall -Wextra -Isrc -o build/vor_test tests/vor_test.c -lm
	./build/vor_test
	gcc -O2 -Wall -Wextra -Isrc -o build/same_test tests/same_test.c src/same.c src/mini.c
	./build/same_test
	gcc -O2 -Wall -Wextra -Isrc -o build/ssdv_test tests/ssdv_test.c src/ssdv.c src/rs8.c -lm
	./build/ssdv_test
	gcc -O2 -Wall -Wextra -Isrc -o build/rs8_test tests/rs8_test.c src/rs8.c -lm
	./build/rs8_test
	gcc -O1 -g -fsanitize=address -Isrc -o build/ssdv_px_test tests/ssdv_px_test.c
	./build/ssdv_px_test
	gcc -O1 -g -fsanitize=address -Isrc -o build/net_test tests/net_test.c src/net.c
	./build/net_test
	gcc -O1 -g -fsanitize=address -Isrc -o build/gfx_px_test tests/gfx_px_test.c src/gfx.c
	./build/gfx_px_test
	gcc -O2 -Wall -Wextra -Isrc -o build/sstvtx_test tests/sstvtx_test.c src/sstvtx.c src/sstv.c -lm
	./build/sstvtx_test
	gcc -O2 -Wall -Wextra -Isrc -o build/region_test tests/region_test.c src/region.c
	./build/region_test
	gcc -O2 -Wall -Wextra -Isrc -o build/track_test tests/track_test.c src/track.c
	./build/track_test
	gcc -O2 -Wall -Wextra -Isrc -o build/t3_test tests/t3_test.c src/t3.c src/conplus.c src/capplus.c
	./build/t3_test
	make trunk-fuzz
	gcc -O2 -Wall -Wextra -Isrc -o build/aprs_map_test tests/aprs_map_test.c src/aprs_map.c
	./build/aprs_map_test
	gcc -O2 -Wall -Wextra -Isrc -o build/flash_area_test tests/flash_area_test.c
	./build/flash_area_test
	gcc -O2 -w $(VOICEFLAGS) -Isrc -o build/dstar_lock_test tests/dstar_lock_test.c src/dstar.c src/fsk4.c src/mbe/*.c $(V_DSTAR) -lm
	./build/dstar_lock_test
	gcc -O2 -w $(VOICEFLAGS) -Isrc -o build/dstar_end_test tests/dstar_end_test.c src/dstar.c src/fsk4.c src/mbe/*.c $(V_DSTAR) -lm
	./build/dstar_end_test
	gcc -O2 -Wall -Wextra -DDSTAR_TEST -Isrc -o build/dstar_text_test tests/dstar_text_test.c src/dstar.c src/fsk4.c -lm
	./build/dstar_text_test
ifneq ($(VOICE_DIR),)
	gcc -O2 -w -DDSTAR_TEST $(VOICEFLAGS) -Isrc -o build/dstar_air_test $(VOICE_DIR)/dstar_air_test.c src/dstar.c src/fsk4.c src/mbe/*.c $(V_DSTAR) -lm
	./build/dstar_air_test -c
else
	@echo "dstar_air_test: not run, it needs the voice source (make VOICE_DIR=... test)"
endif
	gcc -O1 -w -Isrc -o build/rf_test tests/rf_test.c
	./build/rf_test
	gcc -O1 -w -Isrc -o build/phy_refuse_test tests/phy_refuse_test.c
	./build/phy_refuse_test
	gcc -O1 -Wall -o build/rf_afc_test tests/rf_afc_test.c
	./build/rf_afc_test
	gcc -O1 -Wall -Wextra -o build/cps_import_test tests/cps_import_test.c cps/stock_import.c
	./build/cps_import_test
	sh tests/cps_show_test.sh
	gcc -O2 -Wall -Wextra -Isrc -DSET_Q8=$$(sed -n 's/^#define[[:space:]]*DIG_MIC_GAIN_Q8[[:space:]]*\([0-9]*\)u.*/\1/p' src/dmr.c) -o build/dig_miclimit_test tests/dig_miclimit_test.c
	./build/dig_miclimit_test
	sh tests/dig_micgain_test.sh
	gcc -O1 -w -Isrc -o build/m17_loop tests/m17_loop.c src/m17.c src/m17meta.c src/fsk4.c src/c2/codec2_fixed_3200.c src/c2/codec2_hifi_3200_dec.c src/c2/pack.c src/mini.c -lm
	./build/m17_loop
	gcc -O1 -w -DM17_TEST -Isrc -o build/m17_meta_test tests/m17_meta_test.c src/m17meta.c src/m17.c src/fsk4.c src/c2/codec2_fixed_3200.c src/c2/codec2_hifi_3200_dec.c src/c2/pack.c src/mini.c -lm
	./build/m17_meta_test
	# -O1 for the chans tests: at -O2 gcc turns src/mini.c's own memset/memcpy loops into calls to memset/memcpy, so they recurse until the stack is full (-O2 -fno-tree-loop-distribute-patterns -fno-builtin passes)
	gcc -O1 -w -Isrc -o build/chans_test tests/chans_test.c src/chans.c
	./build/chans_test
	gcc -O1 -w -Isrc -o build/chans_fault_test tests/chans_fault_test.c src/chans.c src/mini.c
	./build/chans_fault_test
	gcc -O1 -w -Isrc -o build/chans_rollback_test tests/chans_rollback_test.c src/chans.c src/mini.c
	./build/chans_rollback_test
	gcc -O2 -fno-tree-loop-distribute-patterns -fno-builtin -w -Isrc -o build/chans_rollback_o2 tests/chans_rollback_test.c src/chans.c src/mini.c
	./build/chans_rollback_o2
	gcc -O1 -w -fsanitize=address $(VOICEFLAGS) -Isrc -o build/dmr_host tests/dmr_host.c tests/dmr_host_c7.c src/rf/dmr_lc.c src/rf/dmrFec.c src/digivoice.c src/codec_module.c src/tetra/speech/gtv1.c
	./build/dmr_host
	gcc -O1 -w $(VOICEFLAGS) -Isrc -o build/conceal_test tests/conceal_test.c tests/conceal_stubs.c src/conceal.c src/p25.c src/p25fec.c $(V_FEC) src/mini.c src/digivoice.c src/codec_module.c src/tetra/speech/gtv1.c
	./build/conceal_test
	gcc -O1 -w -Isrc -o build/mdc_test tests/mdc_test.c src/analog.c src/mini.c -lm
	./build/mdc_test
	gcc -O1 -w -Isrc -o build/chans_layout_test tests/chans_layout_test.c src/chans.c
	./build/chans_layout_test
	gcc -O1 -Wall -Wextra -Isrc -o build/chfields_test tests/chfields_test.c src/chans.c src/chmode.c
	./build/chfields_test
	gcc -O1 -w $(VOICEFLAGS) -Isrc -o build/txpace_test tests/txpace_test.c src/p25tx.c src/p25fec.c src/mbe/*.c src/mini.c -lm
	./build/txpace_test
	gcc -O1 -w $(VOICEFLAGS) -Isrc -o build/chtx_test tests/chtx_test.c src/chmode.c src/p25tx.c src/p25fec.c src/p25.c src/fsk4.c src/conceal.c src/nxdntx.c src/nxdnfec.c src/nxdn.c src/digivoice.c src/codec_module.c src/tetra/speech/gtv1.c src/mbe/*.c src/mini.c -lm
	./build/chtx_test
	gcc -O2 -Wall -Wextra -Isrc -o build/cat_test tests/cat_test.c
	./build/cat_test
	python3 tests/port_bench_gen.py src/port.c build/port_host.c
	gcc -O1 -w -DGALENA_SIM -Isrc -o build/port_kiss_test tests/port_kiss_test.c build/port_host.c src/bench.c src/t3.c src/conplus.c src/capplus.c src/aprs_map.c
	./build/port_kiss_test
	gcc -O2 -Wall -Wextra -Isrc -o build/wxtext_tx_test tests/wxtext_tx_test.c
	./build/wxtext_tx_test
	gcc -O2 -Wall -Wextra -Isrc -o build/wxtext_log_test tests/wxtext_log_test.c
	./build/wxtext_log_test
	gcc -O2 -Wall -Wextra -Isrc -c -o build/wxtext_hp.o src/wxtext.c
	objcopy --weaken-symbol=wxtext_samples build/wxtext_hp.o
	gcc -O2 -Wall -Wextra -Isrc -o build/wxtext_hp_test tests/wxtext_hp_test.c build/wxtext_hp.o -lm
	./build/wxtext_hp_test
	gcc -O2 -w -Isrc -o build/ysftx_pcm_test tests/ysftx_pcm_test.c src/ysf_gps.c src/p25fec.c src/conceal.c src/digivoice.c src/codec_module.c src/tetra/speech/gtv1.c -lm
	./build/ysftx_pcm_test
	gcc -O1 -w $(VOICEFLAGS) -Isrc -o build/nxdn_loop tests/nxdn_loop.c src/nxdn.c src/nxdntx.c src/nxdnfec.c src/fsk4.c $(V_FEC) src/conceal.c src/mini.c src/digivoice.c src/codec_module.c src/tetra/speech/gtv1.c -lm
	./build/nxdn_loop
ifneq ($(VOICE_DIR),)
	gcc -O1 -w -DM17_TEST $(VOICEFLAGS) -Isrc -o build/dig_air_test tests/dig_air_test.c src/m17.c src/m17meta.c src/nxdn.c src/nxdntx.c src/nxdnfec.c src/fsk4.c $(V_FEC) src/conceal.c src/c2/codec2_fixed_3200.c src/c2/codec2_hifi_3200_dec.c src/c2/pack.c src/mini.c -lm
	./build/dig_air_test -c
else
	@echo "dig_air_test: not run, it needs the voice source (make VOICE_DIR=... test)"
endif
	sh tests/no_crypt_test.sh
	sh tests/no_gmrs_test.sh
	sh tests/rows_test.sh
	sh tests/aprsf_test.sh
	python3 tests/aprs_map_test.py
	sh tests/dmrroute_test.sh
	sh tests/beeplvl_test.sh
	sh tests/notes_test.sh
	sh tests/privcall_test.sh
	sh tests/scan_test.sh
	sh tests/chmode_test.sh
	sh tests/contacts_test.sh
	sh tests/chats_test.sh
	sh tests/wavex_rest_test.sh
	sh tests/dmrplus_test.sh
	sh tests/quick_test.sh
	sh tests/editor_rows_test.sh
	sh tests/gate_test.sh
	sh tests/sim_stdout_test.sh
	sh tests/dual_test.sh
	sh tests/side_ab_test.sh
	sh tests/w18_tone_test.sh
	sh tests/knob_queue_test.sh
	sh tests/w18_ui_test.sh
	sh tests/w18_text_test.sh
	sh tests/pttb_test.sh
	sh tests/wxlist_owner_test.sh
	sh tests/flex_test.sh
	sh tests/flicker_test.sh
	sh tests/banner_fit_test.sh
	sh tests/graph_scale_test.sh
	sh tests/text_fit_test.sh
	sh tests/roam_test.sh
	sh tests/novoice_test.sh
	sh tests/voice_dir_test.sh
	sh tests/keylock_test.sh
	sh tests/call_test.sh
	sh tests/hunt_test.sh
	sh tests/detect_ctx_test.sh
	sh tests/trunkrow_test.sh
	sh tests/wxalert_test.sh
	sh tests/pager_test.sh
	sh tests/entry_test.sh
	sh tests/clock_rtc_test.sh
	sh tests/home_freq_test.sh
	sh tests/bandplan_ui_test.sh
	sh tests/irq_test.sh
	sh tests/vox_test.sh
	sh tests/autooffs_test.sh
	sh tests/cbmod_test.sh
	sh tests/dgid_test.sh
	sh tests/xlx_test.sh
	sh tests/dstar_refl_test.sh
	gcc -O2 -w -Isrc -o build/sstv_test tests/sstv_test.c src/sstv.c -lm
	./build/sstv_test
	gcc -O2 -Wall -Wextra -Wno-unused-parameter $(VOICEFLAGS) -Isrc -o build/dpmr_test tests/dpmr_test.c src/dpmrfec.c src/digivoice.c src/codec_module.c src/tetra/speech/gtv1.c
	./build/dpmr_test
	gcc -O2 -Wall -Wextra -Wno-unused-parameter $(VOICEFLAGS) -Isrc -o build/dpmr_rx_test tests/dpmr_rx_test.c src/dpmrfec.c src/digivoice.c src/codec_module.c src/tetra/speech/gtv1.c
	./build/dpmr_rx_test
	gcc -O2 -Wall -Wextra -Wno-unused-parameter -Isrc -o build/dpmr_span_test tests/dpmr_span_test.c src/dpmr.c src/dpmrfec.c src/fsk4.c src/conceal.c src/digivoice.c src/codec_module.c src/tetra/speech/gtv1.c -lm
	./build/dpmr_span_test
	gcc -O2 -w -DP25_AIRTEST -Isrc -o build/p25_air_test tests/p25_air_test.c src/p25.c src/fsk4.c src/p25fec.c src/conceal.c src/mini.c -lm
	./build/p25_air_test -c
	gcc -O2 -Wall -Wextra -Isrc -o build/sim_range_test tests/sim_range_test.c sim/sim_hw.c
	./build/sim_range_test
	sh tests/sim_gps_test.sh
	python3 tests/asan_ui.py quick

# A stock DM-32UV .data file printed on the host: make cps-show FILE=<file>.data
build/cps-show: cps/cps_show.c cps/stock_import.c cps/stock_import.h | build
	gcc -O2 -Wall -Wextra -Icps -o $@ cps/cps_show.c cps/stock_import.c

cps-show: build/cps-show
	./build/cps-show $(FILE)

wasm: | build
	sh wasm/build.sh

demo: wasm
	@echo "Local demo: http://127.0.0.1:$(DEMO_PORT)/local-demo/"
	python3 -u -m http.server $(DEMO_PORT) --bind 127.0.0.1

build:
	mkdir -p build

clean:
	rm -rf build
.PHONY: FORCE all sim test wasm demo asan clean tnccd p25p2-offline local-voice-install cps-show
p25p2-offline: | build
	gcc -Os -c tests/p25p2_rx.c -o build/p25p2_rx.o
	size build/p25p2_rx.o
	gcc -O2 -Wall -Wextra -Itests -o build/p25p2_offline_test tests/p25p2_offline_test.c tests/p25p2_rx.c
	./build/p25p2_offline_test
	g++ -O2 -w -Itests -Itests/op25 -o build/p25p2_offline_cross tests/p25p2_offline_cross.cc tests/p25p2_rx.c tests/op25/p25p2_framer.cc tests/op25/p25p2_isch.cc
	./build/p25p2_offline_cross

# the whole interface under the sanitizers, in full (a few minutes); "make test" runs the short form
asan:
	python3 tests/asan_ui.py
