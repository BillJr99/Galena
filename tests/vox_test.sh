#!/bin/sh
# 1.5: VOX is out of the build for now: a VOX level kept from 1.4.1 never keys, and the decoders keep
# their route. "sh tests/vox_test.sh vox" checks the rework (VOX on the mic level of ADC channel 1, as the factory
# program's VOX) against a simulator built with -DWAVEX_VOX: it keys on speech and lets go after the hang time; never
# while a carrier is on the channel (one the squelch keeps shut for its tone or code too) or in the 0.3 s after it.
# vox:<level>:<ms> sets the mic level (quiet about 90; thresholds 114, 134, 152, 162, 171). Needs build/sim.
sim=${SIM:-build/sim}; fails=0; n=0
P="v0=0,v1=4,x254=3,x51=1"
run() { SIM_FLASH=/nonexistent SIM_POKE="$1" $sim "$2" build/vox_test.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
if [ "$1" = vox ]; then
check "keys on speech, lets go after the hang time" "$(run "$P" "quiet vfo:146520000 t:500 vox:200:300 txst vox:90:1700 txst")" "1|0|"
check "a voice below level 1's threshold doesn't key" "$(run "$P" "quiet vfo:146520000 t:500 vox:110:500 txst")" "0|"
check "level 5 needs a louder voice" "$(run "v0=0,v1=4,x254=3,x51=5" "quiet vfo:146520000 t:500 vox:160:400 txst vox:200:300 txst")" "0|1|"
check "while it transmits a voice 6 lower still holds it" "$(run "$P" "quiet vfo:146520000 t:500 vox:200:300 vox:112:1500 txst vox:100:1300 txst")" "1|0|"
check "a carrier with another code: no key; 0.3 s after it: none; then fresh speech keys" "$(run "$P" "quiet vfodcs t:200 st:0,146520000,-60 t:300 vox:200:400 txst quiet vox:200:200 txst vox:200:300 txst")" "0|0|1|"
check "Text alerts on: the decoders keep their route, VOX keys" "$(run "$P,x58=1" "quiet vfo:146520000 t:500 route vox:200:300 txst route vox:90:1700 txst")" "1|1|1|0|"
check "VOX off: no key however loud" "$(run "v0=0,v1=4,x254=3" "quiet vfo:146520000 t:500 vox:400:500 txst")" "0|"
else
check "VOX out of 1.5: a level kept from 1.4.1 never keys, however loud" "$(run "$P" "quiet vfo:146520000 t:500 vox:400:800 txst")" "0|"
check "VOX out of 1.5: level 5 kept, no key either" "$(run "v0=0,v1=4,x254=3,x51=5" "quiet vfo:146520000 t:500 vox:400:800 txst")" "0|"
check "Text alerts on: the decoders keep their route" "$(run "$P,x58=1" "quiet vfo:146520000 t:500 route st:0,146520000,-60 t:300 route quiet t:300 route")" "1|1|1|"
fi
echo "$n checks, $fails failed"; [ $fails = 0 ]
