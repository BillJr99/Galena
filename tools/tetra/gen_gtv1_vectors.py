#!/usr/bin/env python3
"""Make tools/galena/tests/gtv1-vectors.json: the one set of made-up voice container vectors.

Three readers keep the same contract, so one file has to drive all three: the firmware's check
(src/tetra/speech/gtv1.c through build/gtv1_vectors.h), the offline page's reader
(tools/galena/gtv1.mjs) and the flasher's reader (flasher .../Gtv1.kt). A case is an operation on the
one valid container plus the result all three must give.

   python3 tools/tetra/gen_gtv1_vectors.py            writes the JSON (fails with --check if it differs)
   python3 tools/tetra/gen_gtv1_vectors.py --header H writes the C host test's table from the JSON

Every number is made up; no real TETRA table or payload is read.
"""
import argparse
import base64
import json
import os

SIZE = 8976          # 16-byte header + 8,960 payload
HEADER = 16
DATA = SIZE - HEADER
# One fixed LCG for every random byte in the file, so a reader that regenerates the bytes gets the
# same ones: the seed travels in the generated header and in each reader's test.
LCG_SEED = 0xC0DE1234


def lcg_bytes(n, state=LCG_SEED):
    out = bytearray()
    for _ in range(n):
        state = (state * 1664525 + 1013904223) & 0xFFFFFFFF
        out.append(state >> 24)
    return bytes(out)


def crc_run(crc, data):
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = (crc >> 1) ^ (0xEDB88320 if crc & 1 else 0)
    return crc & 0xFFFFFFFF


def make_valid():
    """A well-formed container: the ASCII header, DATA made-up payload bytes and their CRC."""
    b = bytearray(b"\xFF" * SIZE)
    b[0:4] = b"GTV1"
    b[4:6] = (1).to_bytes(2, "little")
    b[6:8] = b"DM"
    b[8:12] = DATA.to_bytes(4, "little")
    b[HEADER:] = lcg_bytes(DATA)
    crc = crc_run(0xFFFFFFFF, bytes(b[:12]))
    crc = crc_run(crc, bytes(b[HEADER:]))
    b[12:16] = (~crc & 0xFFFFFFFF).to_bytes(4, "little")
    return bytes(b)


VALID = make_valid()

# The cases. Each op is applied to VALID by every reader: truncate/append take the length or the extra
# byte, erase fills 0xFF, flip/set change one byte, erase-from blanks from an offset on, random/random-from
# take the shared LCG, and a case with "bytes" carries its own hex instead. "expect" is the name all
# three readers report.
CASES = [
    {"name": "valid", "expect": "ok"},
    {"name": "empty", "op": "truncate", "len": 0, "expect": "short"},
    {"name": "short-header", "op": "truncate", "len": HEADER - 1, "expect": "short"},
    {"name": "truncate-to-header", "op": "truncate", "len": HEADER, "expect": "short"},
    {"name": "truncate-to-header-plus-one", "op": "truncate", "len": HEADER + 1, "expect": "short"},
    {"name": "almost-whole", "op": "truncate", "len": SIZE - 1, "expect": "short"},
    {"name": "trailing-byte", "op": "append", "byte": 1, "expect": "long"},
    {"name": "erased-sector", "op": "erase", "expect": "erased"},
    {"name": "header-only-payload-erased", "op": "erase-from", "at": HEADER, "expect": "crc"},
    {"name": "bad-magic-byte0", "op": "flip", "at": 0, "mask": 186, "expect": "magic"},
    {"name": "bad-magic-byte3", "op": "flip", "at": 3, "mask": 1, "expect": "magic"},
    {"name": "bad-version", "op": "set", "at": 4, "byte": 2, "expect": "version"},
    {"name": "version-high-byte", "op": "set", "at": 5, "byte": 1, "expect": "version"},
    {"name": "bad-target-byte7", "op": "set", "at": 7, "byte": 51, "expect": "target"},
    {"name": "bad-target-byte6", "op": "set", "at": 6, "byte": 0x45, "expect": "target"},
    {"name": "bad-length-low", "op": "set", "at": 8, "byte": 1, "expect": "length"},
    {"name": "length-long-by-one", "op": "flip", "at": 9, "mask": 1, "expect": "length"},
    {"name": "length-max", "op": "set", "at": 8, "byte": 255, "expect": "length"},
    {"name": "flip-crc-field", "op": "flip", "at": 12, "mask": 1, "expect": "crc"},
    {"name": "flip-first-payload", "op": "flip", "at": HEADER, "mask": 128, "expect": "crc"},
    {"name": "flip-middle-payload", "op": "flip", "at": HEADER + DATA // 2, "mask": 16, "expect": "crc"},
    {"name": "flip-last-payload", "op": "flip", "at": SIZE - 1, "mask": 1, "expect": "crc"},
    {"name": "interrupted-tail-write", "op": "erase-from", "at": 5000, "expect": "crc"},
    # Random bytes after a good header: whole but never consistent, so every one must fail, and none may
    # read past the length it was given (a reader handed the last bytes of a block stays inside it).
    {"name": "random-after-good-header", "op": "random-from", "at": HEADER, "expect": "ok"},
    {"name": "random-whole", "op": "random", "expect": "magic"},
]

# The names a reader reports, in the C enum's order: what the JSON's expect means in all three.
RESULTS = ["ok", "short", "long", "erased", "magic", "version", "target", "length", "crc"]

OPS = {
    "valid": "GTV1_OP_OK",
    "truncate": "GTV1_OP_TRUNCATE",
    "append": "GTV1_OP_APPEND",
    "erase": "GTV1_OP_ERASE",
    "flip": "GTV1_OP_FLIP",
    "set": "GTV1_OP_SET",
    "erase-from": "GTV1_OP_ERASE_FROM",
    "random": "GTV1_OP_RANDOM",
    "random-from": "GTV1_OP_RANDOM_FROM",
}


def document():
    return {
        "size": SIZE,
        "data": DATA,
        "results": RESULTS,
        "valid": base64.b64encode(VALID).decode(),
        "cases": [dict(c) for c in CASES],
    }


def header(doc):
    """The C host test's table: the same JSON, in the ops the C enum carries."""
    vec = base64.b64decode(doc["valid"])
    assert len(vec) == doc["size"], (len(vec), doc["size"])
    out = ["// SPDX-License-Identifier: GPL-3.0-or-later",
           "// Generated by tools/tetra/gen_gtv1_vectors.py from tools/galena/tests/gtv1-vectors.json.",
           "// Do not edit: change the JSON and regenerate.",
           "#pragma once", "#include <stdint.h>",
           "#define GTV1_VEC_SIZE %d" % doc["size"],
           "#define GTV1_VEC_DATA %d" % doc["data"],
           "#define GTV1_LCG_SEED 0x%08xu" % LCG_SEED,
           "enum { GTV1_OP_OK, GTV1_OP_TRUNCATE, GTV1_OP_APPEND, GTV1_OP_ERASE, GTV1_OP_FLIP,"
           " GTV1_OP_SET, GTV1_OP_ERASE_FROM, GTV1_OP_RANDOM, GTV1_OP_RANDOM_FROM };",
           "typedef struct { const char *name; int op, a, b; const uint8_t *bytes; const char *expect; } gtv1_vec_t;",
           "static const uint8_t GTV1_VALID[GTV1_VEC_SIZE] = {"]
    for i in range(0, len(vec), 24):
        out.append("\t" + ",".join("0x%02x" % b for b in vec[i:i + 24]) + ",")
    out.append("};")
    out.append("static const gtv1_vec_t GTV1_VECTORS[] = {")
    for c in doc["cases"]:
        op = OPS[c.get("op", "valid")]
        if op == "GTV1_OP_TRUNCATE":
            a, b = c["len"], 0
        elif op == "GTV1_OP_APPEND":
            a, b = c["byte"], 0
        elif op == "GTV1_OP_FLIP":
            a, b = c["at"], c["mask"]
        elif op == "GTV1_OP_SET":
            a, b = c["at"], c["byte"]
        elif op in ("GTV1_OP_ERASE_FROM", "GTV1_OP_RANDOM_FROM"):
            a, b = c["at"], 0
        else:
            a, b = 0, 0
        out.append('\t{ "%s", %s, %d, %d, 0, "%s" },' % (c["name"], op, a, b, c["expect"]))
    out.append("};")
    return "\n".join(out) + "\n"


def main():
    here = os.path.dirname(os.path.realpath(__file__))
    default_json = os.path.normpath(os.path.join(here, "..", "..", "tools", "galena", "tests", "gtv1-vectors.json"))
    ap = argparse.ArgumentParser(description="make the shared GTV1 vectors")
    ap.add_argument("--json", default=default_json, help="the vectors file to write or read")
    ap.add_argument("--header", help="write the C host test's table from the JSON instead of the JSON itself")
    ap.add_argument("--check", action="store_true", help="fail when the JSON differs from this script; write nothing")
    a = ap.parse_args()
    if a.header:
        doc = json.load(open(a.json))
        open(a.header, "w").write(header(doc))
        print("wrote %s: %d cases" % (a.header, len(doc["cases"])))
        return 0
    text = json.dumps(document(), indent=1) + "\n"
    if a.check:
        with open(a.json) as f:
            if f.read() != text:
                sys.stderr.write("%s is not what gen_gtv1_vectors.py makes: run it without --check\n" % a.json)
                return 1
        print("%s matches gen_gtv1_vectors.py (%d cases)" % (a.json, len(CASES)))
        return 0
    with open(a.json, "w") as f:
        f.write(text)
    print("wrote %s: %d cases" % (a.json, len(CASES)))
    return 0


if __name__ == "__main__":
    import sys
    sys.exit(main())
