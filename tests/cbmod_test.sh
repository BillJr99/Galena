#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Manuel - EA7JRS
# Tools > CB: # switches AM / FM (src/extras.inc, saved.x[45] bits 3-4; x[177] is an FM preset's since 1.6), on the PC (needs build/sim). "open:229" is
# CB radio; the CB band row (61) is kept at x[226] (0 US AM, 1 CEPT FM, 4 UK FM); "cbmod" prints what the receiver
# was told: FM or AM, "+UK" when AM reaches the UK's 27/81 channels too (AM chosen by hand).
sim=${SIM:-build/sim}; fails=0
run() { SIM_FLASH=/nonexistent SIM_POKE="v0=0,x226=$2" $sim "$1 cbmod" build/cbmod_test.rgb565 | grep -o 'cb=[A-Z+]*' | tail -1; }
check() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
check "US band: AM as before"                 "$(run '' 0)"                  "cb=AM"
check "CEPT FM band: FM as before"            "$(run '' 1)"                  "cb=FM"
check "# in CB radio: FM"                     "$(run 'open:229 #' 0)"        "cb=FM"
check "# again: AM, the UK channels too"      "$(run 'open:229 # #' 0)"      "cb=AM+UK"
check "CEPT FM band, #: AM"                   "$(run 'open:229 #' 1)"        "cb=AM+UK"
check "UK FM band, #: AM"                     "$(run 'open:229 #' 4)"        "cb=AM+UK"
run2() { SIM_FLASH=/nonexistent SIM_POKE="v0=0,x226=0,x254=5,x45=1,x169=106,x177=7" $sim "$1" build/cbmod_test.rgb565 | tr '\n' ' ' | sed 's/ $//'; }
runam() { SIM_FLASH=/nonexistent $sim "$1 cbmod" build/cbmod_test.rgb565 | grep -o 'am=[0-9]' | tail -1; }
# 1.8 (#202): the CB AM setting follows the band for the VFO, but a channel plays the mode it was programmed with
check "VFO on 27 MHz, CB AM band: AM"           "$(runam 'vfo:27000000')"            "am=1"
check "a channel on 27 MHz set FM: stays FM"      "$(runam 'chadd:CBFM,27000000,0,0')"   "am=0"
check "a channel on 27 MHz set AM: AM"            "$(runam 'chadd:CBAM,27000000,0,1')"   "am=1"
check "# kept in x[45] bits 3-4: the DCS bit and the FM presets' x[169], x[177] untouched" "$(SIM_DUMP=x45,x169,x177 run2 'open:229 #')" "x45=17 x169=106 x177=7"
[ $fails = 0 ] && echo "cbmod_test: all passed" || { echo "cbmod_test: $fails failed"; exit 1; }
