#!/usr/bin/env python3
"""RGB565 framebuffer to PNG, standard library only (no PIL).

Usage: rgb2png.py in.rgb565 out.png [scale]
The sim writes 240x320 RGB565 little-endian; scale defaults to 2.
"""
import struct
import sys
import zlib

W, H = 240, 320


def main():
    src, dst = sys.argv[1], sys.argv[2]
    scale = int(sys.argv[3]) if len(sys.argv) > 3 else 2
    raw = open(src, "rb").read()
    assert len(raw) == W * H * 2, len(raw)
    rows = []
    for y in range(H):
        line = bytearray()
        for x in range(W):
            v = raw[2 * (y * W + x)] | (raw[2 * (y * W + x) + 1] << 8)
            r = ((v >> 11) << 3)
            g = (((v >> 5) & 63) << 2)
            b = ((v & 31) << 3)
            line += bytes((r, g, b))
        rows.append(bytes(line))
    out = bytearray()
    for y in range(H):
        scan = rows[y]
        big = bytearray()
        for x in range(W):
            big += scan[3 * x:3 * x + 3] * scale
        for _ in range(scale):
            out += b"\x00" + bytes(big)

    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    png = (b"\x89PNG\r\n\x1a\n"
           + chunk(b"IHDR", struct.pack(">IIBBBBB", W * scale, H * scale, 8, 2, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(bytes(out)))
           + chunk(b"IEND", b""))
    open(dst, "wb").write(png)


main()
