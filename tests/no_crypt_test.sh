#!/bin/sh
# Galena has no encryption (owner decision, 2026-12-14: remove WaveX crypt.c entirely): no DMR privacy, no AES, ARC4 or basic
# privacy keys, no encrypted transmit and no menu or setting for any of them. Receiving still tells an encrypted call
# apart (it is muted), which is not encryption.
cd "$(dirname "$0")/.." || exit 2
fail=0
check() {	# name, hits (empty passes)
	if [ -z "$2" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "$2"; fail=1; fi
}
check "src/crypt.c, src/crypt.h and tests/crypt_test.c are gone" "$(ls src/crypt.c src/crypt.h tests/crypt_test.c 2>/dev/null)"
check "no crypt or AES symbol in the firmware, simulator, web build or tests" \
	"$(grep -nE '\bcrypt_[a-z_]+|\baes_(init|block)\b|\bpriv_names\b|\bPRIV_[A-Z0-9]+\b|crypt\.[ch]\b|ui_crypt_apply|radio_call_secure' src/*.c src/*.h src/*.inc sim/*.c sim/*.h wasm/* Makefile tests/*.c 2>/dev/null)"
check "no encryption menu, setting or status text in the firmware, simulator or PC page" \
	"$(grep -niE '"DMR privacy"|"Privacy key"|>DMR privacy<|Encrypt my TX|TX encrypted|decrypting|go out encrypted|No encryption on|AES-(128|256)|ARC4|Moto Enhanced|Moto Basic|\bf_(ptype|ptx|bkey|kid|key)\b' src/*.c src/*.h src/*.inc sim/*.c tools/flasher-template.html 2>/dev/null)"
check "no encryption feature in the docs" \
	"$(grep -niE 'DMR privacy|Privacy key|Encrypt my TX|AES-(128|256)|ARC4|Moto Enhanced|Moto Basic|crypt\.c' README.md docs/*.md 2>/dev/null)"
if [ -x build/sim ]; then
	check "no crypt or AES symbol linked into the simulator" "$(nm build/sim 2>/dev/null | grep -E ' (crypt_|aes_|priv_names)')"
fi
[ $fail = 0 ] && echo "no_crypt_test: all passed"
exit $fail
