#!/bin/sh
# cps-show: the host stock-codeplug reader (cps/cps_show.c around cps/stock_import.c). A made-up
# .data file in the stock layout, no real radio data. Checks the printed radio, channels and zone,
# and that a wrong size and another model are refused with a non-zero exit.
fails=0; n=0
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
python3 - "$tmp/sample.data" <<'PY'
import sys
b = bytearray(b'\xff' * 659456)
b[0x500F:0x500F + 8] = b'DM-32UV\x00'
b[0x6010:0x6013] = bytes([0x40, 0x42, 0x0F])          # radio id 1000000
b[0x6013:0x6013 + 9] = b'TESTRADIO'
b[0x21000:0x21002] = (3).to_bytes(2, 'little')        # three channels
b[0x11000] = 1                                        # one zone
def bcd(hz):
    v = hz // 10; w = 0
    for i in range(8):
        w |= (v % 10) << (4 * i); v //= 10
    return w.to_bytes(4, 'little')
def ch(i, name, rx, tx, digital=0, cc=0, ts=0):
    r = 0x21010 + 48 * i
    b[r:r + len(name)] = name.encode()
    b[r + 16:r + 20] = bcd(rx); b[r + 20:r + 24] = bcd(tx)
    b[r + 24] = 0x10 if digital else 0
    b[r + 29] = (0x10 if ts == 2 else 0) | (cc & 15)
ch(0, 'SIMPLEX', 146520000, 146520000)
ch(1, 'DMR1', 441000000, 446000000, 1, 5, 2)
ch(2, 'LAST', 147000000, 147600000)
z = 0x11010
b[z:z + 5] = b'LOCAL'; b[z + 16] = 2
b[z + 17:z + 19] = (1).to_bytes(2, 'little'); b[z + 19:z + 21] = (2).to_bytes(2, 'little')
open(sys.argv[1], 'wb').write(b)
PY
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }
out=$(make -s cps-show FILE="$tmp/sample.data")
check "radio line" "$(printf '%s\n' "$out" | grep '^radio ')" "radio TESTRADIO id 1000000 channels 3 zones 1"
check "analog channel" "$(printf '%s\n' "$out" | grep '^ch 1 ')" "ch 1 SIMPLEX rx 146520000 tx 146520000 mode analog cc 0 ts 0"
check "digital channel" "$(printf '%s\n' "$out" | grep '^ch 2 ')" "ch 2 DMR1 rx 441000000 tx 446000000 mode digital cc 5 ts 2"
check "third channel" "$(printf '%s\n' "$out" | grep '^ch 3 ')" "ch 3 LAST rx 147000000 tx 147600000 mode analog cc 0 ts 0"
check "zone members" "$(printf '%s\n' "$out" | grep '^zone ')" "zone 1 LOCAL members 1 2"
head -c 659455 "$tmp/sample.data" > "$tmp/short.data"
make -s cps-show FILE="$tmp/short.data" >/dev/null 2>&1
check "wrong size refused (non-zero exit)" "$([ $? -ne 0 ] && echo yes)" "yes"
python3 - "$tmp/sample.data" "$tmp/other.data" <<'PY'
import sys
b = bytearray(open(sys.argv[1], 'rb').read())
b[0x500F] = ord('X')
open(sys.argv[2], 'wb').write(b)
PY
make -s cps-show FILE="$tmp/other.data" >/dev/null 2>&1
check "another model refused (non-zero exit)" "$([ $? -ne 0 ] && echo yes)" "yes"
echo "$n checks, $fails failed"; [ $fails = 0 ]
