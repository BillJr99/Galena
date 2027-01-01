#!/bin/sh
# DMR+ in Tools > Reflectors (src/gw.inc, PR #105), on the PC (needs build/sim): what a short private call goes to.
# "gwtx" prints the last destination sent, p for a private call. Rows on the DMR VFO: 0 DMR+ reflector, 1 Unlink
# (4000), 2 Link status (5000), 3 Parrot, 4-7 XLX, 8 Gateway prefix. SIM_POKE: x39 bits 4-7 the DMRGateway prefix
# (0 none; bit 0 is M17's "talk to").
sim=${SIM:-build/sim}; fails=0
dn() { i=0; s=""; while [ $i -lt $1 ]; do s="$s down"; i=$((i+1)); done; echo "$s"; }
run() { SIM_FLASH=/nonexistent SIM_CODEC=1 SIM_POKE="v0=1,f=1,d=3136001,$1" $sim "vfo:438500000 vfomode:1 open:245 $2 gwtx" build/dmrplus_test.rgb565 | grep -o '|[0-9]*p*|' | tr -d '\n'; }
check() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
if [ -z "$VOICE_DIR" ]; then	# no AMBE voice in this build: the call that carries the command is refused
	echo "     the numbers sent: not run, they need the voice source (make VOICE_DIR=... test)"
	why() { SIM_FLASH=/nonexistent SIM_CODEC=1 SIM_POKE="v0=1,f=1,d=3136001,$1" $sim "vfo:438500000 vfomode:1 open:245 $2 t:300 txst gwtx why" build/dmrplus_test.rgb565 | tr -d '\n'; }
	check "link reflector 4370: refused, nothing sent" "$(why x39=0 'ok 4 3 7 0 ok')" "0||0p|No AMBE voice in this build|"
	check "unlink: refused, nothing sent" "$(why x39=0 'down ok')" "0||0p|No AMBE voice in this build|"
	check "link status: refused, nothing sent" "$(why x39=0 'down down ok')" "0||0p|No AMBE voice in this build|"
	check "prefix 9: refused, nothing sent" "$(why x39=144 'ok 4 3 7 0 ok')" "0||0p|No AMBE voice in this build|"
	check "3999 is not a reflector: nothing sent" "$(why x39=0 'ok 3 9 9 9 ok')" "0||0p||"
	check "5000 is not a reflector: nothing sent" "$(why x39=0 'ok 5 0 0 0 ok')" "0||0p||"
else
	check "link reflector 4370: a private call to 4370"  "$(run x39=0 'ok 4 3 7 0 ok')"  "|4370p|"
	check "unlink: 4000"                                  "$(run x39=0 'down ok')"         "|4000p|"
	check "link status: 5000"                             "$(run x39=0 'down down ok')"    "|5000p|"
	check "prefix 9: 94370"                               "$(run x39=144 'ok 4 3 7 0 ok')"  "|94370p|"
	check "prefix 9: unlink 94000"                        "$(run x39=144 'down ok')"         "|94000p|"
	check "prefix 9: status 95000"                        "$(run x39=144 'down down ok')"    "|95000p|"
	check "prefix 8 (M17 talk-to ECHO kept in bit 0): 84001" "$(run x39=129 'ok 4 0 0 1 ok')"  "|84001p|"
	check "3999 is not a reflector: nothing sent"         "$(run x39=0 'ok 3 9 9 9 ok')"  "|0p|"
	check "5000 is not a reflector: nothing sent"         "$(run x39=0 'ok 5 0 0 0 ok')"  "|0p|"
fi
check "the prefix row: 9 to None, None to 1, bit 0 kept" "$(SIM_FLASH=/nonexistent SIM_CODEC=1 SIM_DUMP=x39 SIM_POKE='v0=1,f=1,d=3136001,x39=144' $sim 'vfo:438500000 vfomode:1 open:245 up ok' build/dmrplus_test.rgb565 | grep -o 'x39=[0-9]*')$(SIM_FLASH=/nonexistent SIM_CODEC=1 SIM_DUMP=x39 SIM_POKE='v0=1,f=1,d=3136001,x39=1' $sim 'vfo:438500000 vfomode:1 open:245 up ok' build/dmrplus_test.rgb565 | grep -o 'x39=[0-9]*')" "x39=0x39=17"
[ $fails -eq 0 ] && echo "dmrplus_test: all passed" || { echo "dmrplus_test: $fails failed"; exit 1; }
