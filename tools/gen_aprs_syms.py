#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# WaveX DM-32 APRS symbols, drawn here (WaveX's own pictures, in the style of its app icons): a white picture on a
# coloured disc, 24 x 24. Each picture is a 2-bit coverage mask (4 pixels a byte); a table says which picture and
# which colour each APRS symbol code gets, for the primary (/) and the alternate (\) table. Codes without a picture
# get a grey disc and the firmware writes the code's own character on it.
#   python3 tools/gen_aprs_syms.py src/aprs_syms.h [preview.png]
import math, sys
from PIL import Image, ImageDraw

OUT, PREVIEW = sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None
S, K = 24, 8
N = S * K

def new():
    im = Image.new("L", (N, N), 0)
    return im, ImageDraw.Draw(im)
def P(v): return v * K
def W(v): return max(1, int(round(v * K)))
def pts(*xy): return [(P(x), P(y)) for x, y in xy]

def dot():
    im, d = new(); d.ellipse((P(8.5), P(8.5), P(15.5), P(15.5)), fill=255); return im
def car():
    im, d = new()
    d.rounded_rectangle((P(5), P(11.2), P(19), P(15.6)), radius=P(1.6), fill=255)
    d.polygon(pts((7.6, 11.6), (9.4, 7.6), (14.8, 7.6), (16.8, 11.6)), fill=255)
    d.polygon(pts((9.2, 11.0), (10.2, 8.8), (11.6, 8.8), (11.6, 11.0)), fill=0)
    d.polygon(pts((12.6, 11.0), (12.6, 8.8), (14.2, 8.8), (15.3, 11.0)), fill=0)
    for x in (8.4, 15.6):
        d.ellipse((P(x - 2.2), P(15.4 - 2.2), P(x + 2.2), P(15.4 + 2.2)), fill=0)
        d.ellipse((P(x - 1.5), P(15.4 - 1.5), P(x + 1.5), P(15.4 + 1.5)), fill=255)
    return im
def house():
    im, d = new()
    d.polygon(pts((12, 5.2), (19.2, 11.6), (17.2, 11.6), (17.2, 18.2), (6.8, 18.2), (6.8, 11.6), (4.8, 11.6)), fill=255)
    d.rectangle((P(10.6), P(13.4), P(13.4), P(18.4)), fill=0)
    return im
def person():
    im, d = new()
    d.ellipse((P(10.3), P(4.6), P(13.7), P(8.0)), fill=255)
    d.line(pts((12, 8.6), (11.6, 13.4)), fill=255, width=W(2.4))
    d.line(pts((11.6, 13.2), (9.2, 19.0)), fill=255, width=W(2.0))
    d.line(pts((11.6, 13.2), (14.6, 15.6), (14.8, 19.0)), fill=255, width=W(2.0), joint="curve")
    d.line(pts((11.9, 9.8), (8.4, 12.4)), fill=255, width=W(1.8))
    d.line(pts((11.9, 9.8), (15.2, 11.2), (16.4, 9.6)), fill=255, width=W(1.8), joint="curve")
    return im
def truck():
    im, d = new()
    d.rounded_rectangle((P(4.6), P(8.2), P(13.4), P(15.6)), radius=P(1.0), fill=255)
    d.polygon(pts((14.2, 10.4), (17.2, 10.4), (19.4, 12.8), (19.4, 15.6), (14.2, 15.6)), fill=255)
    d.polygon(pts((15.2, 11.4), (16.8, 11.4), (18.0, 12.9), (15.2, 12.9)), fill=0)
    for x in (8.0, 16.4):
        d.ellipse((P(x - 2.2), P(15.6 - 2.2), P(x + 2.2), P(15.6 + 2.2)), fill=0)
        d.ellipse((P(x - 1.5), P(15.6 - 1.5), P(x + 1.5), P(15.6 + 1.5)), fill=255)
    return im
def bus():
    im, d = new()
    d.rounded_rectangle((P(4.8), P(7.4), P(19.2), P(15.8)), radius=P(1.8), fill=255)
    for x in (6.4, 9.9, 13.4):
        d.rectangle((P(x), P(9.0), P(x + 2.6), P(11.6)), fill=0)
    d.rectangle((P(16.9), P(9.0), P(18.0), P(13.4)), fill=0)
    for x in (8.2, 15.8):
        d.ellipse((P(x - 2.2), P(15.8 - 2.2), P(x + 2.2), P(15.8 + 2.2)), fill=0)
        d.ellipse((P(x - 1.5), P(15.8 - 1.5), P(x + 1.5), P(15.8 + 1.5)), fill=255)
    return im
def motorcycle():
    im, d = new()
    for x in (7.2, 16.8):
        d.ellipse((P(x - 3.0), P(15.4 - 3.0), P(x + 3.0), P(15.4 + 3.0)), fill=255)
        d.ellipse((P(x - 1.1), P(15.4 - 1.1), P(x + 1.1), P(15.4 + 1.1)), fill=0)
    d.polygon(pts((8.6, 9.6), (13.2, 9.6), (14.6, 11.4), (12.6, 14.2), (9.8, 14.2), (8.0, 11.6)), fill=255)
    d.line(pts((13.6, 10.6), (16.8, 15.4)), fill=255, width=W(1.6))
    d.line(pts((13.8, 10.4), (13.2, 7.4), (15.6, 6.8)), fill=255, width=W(1.5), joint="curve")
    d.line(pts((7.2, 15.4), (9.6, 12.0)), fill=255, width=W(1.6))
    return im
def bicycle():
    im, d = new()
    for x in (7.4, 16.6):
        d.ellipse((P(x - 3.1), P(15.0 - 3.1), P(x + 3.1), P(15.0 + 3.1)), outline=255, width=W(1.3))
    d.line(pts((7.4, 15.0), (10.4, 9.6), (15.0, 9.6), (16.6, 15.0)), fill=255, width=W(1.3), joint="curve")
    d.line(pts((10.4, 9.6), (12.2, 15.0), (15.0, 9.6)), fill=255, width=W(1.3), joint="curve")
    d.line(pts((9.0, 8.0), (11.6, 8.0)), fill=255, width=W(1.5))
    d.line(pts((15.0, 9.6), (14.4, 7.2), (16.4, 7.2)), fill=255, width=W(1.3), joint="curve")
    return im
def ship():
    im, d = new()
    d.polygon(pts((4.6, 13.2), (19.4, 13.2), (17.2, 17.4), (6.8, 17.4)), fill=255)
    d.rectangle((P(8.4), P(9.6), P(15.2), P(12.6)), fill=255)
    d.rectangle((P(10.6), P(6.6), P(12.8), P(9.6)), fill=255)
    for x in (9.4, 11.4, 13.4):
        d.rectangle((P(x), P(10.4), P(x + 1.0), P(11.6)), fill=0)
    return im
def yacht():
    im, d = new()
    d.polygon(pts((11.4, 4.8), (11.4, 14.4), (5.6, 14.4)), fill=255)
    d.polygon(pts((12.6, 7.2), (17.6, 14.4), (12.6, 14.4)), fill=255)
    d.polygon(pts((4.8, 15.6), (19.2, 15.6), (17.0, 18.6), (7.0, 18.6)), fill=255)
    return im
def plane():
    im, d = new()
    d.polygon(pts((12, 4.2), (13.2, 6.0), (13.2, 10.0), (19.6, 13.6), (19.6, 15.2), (13.2, 13.4), (13.0, 17.0), (15.0, 18.6), (15.0, 19.6),
                  (12, 18.8), (9.0, 19.6), (9.0, 18.6), (11.0, 17.0), (10.8, 13.4), (4.4, 15.2), (4.4, 13.6), (10.8, 10.0), (10.8, 6.0)), fill=255)
    return im
def helicopter():
    im, d = new()
    d.ellipse((P(7.6), P(9.6), P(15.6), P(16.2)), fill=255)
    d.polygon(pts((14.2, 11.6), (19.6, 10.6), (19.6, 12.2), (14.6, 13.8)), fill=255)
    d.rectangle((P(18.6), P(8.8), P(19.8), P(13.0)), fill=255)
    d.line(pts((4.6, 7.6), (18.6, 7.6)), fill=255, width=W(1.3))
    d.line(pts((11.6, 7.6), (11.6, 9.8)), fill=255, width=W(1.3))
    d.line(pts((7.6, 18.2), (15.8, 18.2)), fill=255, width=W(1.2))
    d.line(pts((9.6, 16.0), (9.2, 18.2)), fill=255, width=W(1.1)); d.line(pts((13.6, 16.0), (14.0, 18.2)), fill=255, width=W(1.1))
    d.pieslice((P(7.9), P(10.2), P(12.4), P(14.2)), 180, 270, fill=0)
    return im
def balloon():
    im, d = new()
    d.ellipse((P(7.2), P(4.4), P(16.8), P(14.4)), fill=255)
    d.polygon(pts((9.4, 13.4), (14.6, 13.4), (13.2, 16.2), (10.8, 16.2)), fill=255)
    d.rectangle((P(10.6), P(17.4), P(13.4), P(19.6)), fill=255)
    d.line(pts((10.9, 16.0), (10.9, 17.6)), fill=255, width=W(0.8)); d.line(pts((13.1, 16.0), (13.1, 17.6)), fill=255, width=W(0.8))
    return im
def weather():
    im, d = new()
    d.ellipse((P(12.4), P(5.4), P(18.4), P(11.4)), fill=255)                    # the sun behind
    d.ellipse((P(5.0), P(11.0), P(10.6), P(16.6)), fill=0); d.ellipse((P(8.0), P(8.2), P(15.2), P(15.4)), fill=0)
    d.rounded_rectangle((P(4.4), P(10.6), P(18.0), P(17.8)), radius=P(3.4), fill=0)
    d.ellipse((P(5.6), P(11.6), P(10.2), P(16.2)), fill=255); d.ellipse((P(8.6), P(8.8), P(14.6), P(14.8)), fill=255)
    d.rounded_rectangle((P(5.6), P(12.6), P(17.4), P(17.2)), radius=P(2.3), fill=255)
    return im
def star():
    im, d = new()
    p = []
    for i in range(10):
        r = 7.6 if i % 2 == 0 else 3.3
        a = -math.pi / 2 + i * math.pi / 5
        p.append((12 + r * math.cos(a), 12.4 + r * math.sin(a)))
    d.polygon(pts(*p), fill=255)
    return im
def globe():
    im, d = new()
    d.ellipse((P(5.2), P(5.2), P(18.8), P(18.8)), outline=255, width=W(1.4))
    d.ellipse((P(9.2), P(5.2), P(14.8), P(18.8)), outline=255, width=W(1.2))
    d.line(pts((5.4, 12), (18.6, 12)), fill=255, width=W(1.2))
    d.arc((P(5.6), P(1.0), P(18.4), P(10.0)), 25, 155, fill=255, width=W(1.1))
    d.arc((P(5.6), P(14.0), P(18.4), P(23.0)), 205, 335, fill=255, width=W(1.1))
    return im
def tower():
    im, d = new()
    d.line(pts((12, 8.4), (8.2, 19.2)), fill=255, width=W(1.5)); d.line(pts((12, 8.4), (15.8, 19.2)), fill=255, width=W(1.5))
    d.line(pts((10.2, 13.6), (13.8, 13.6)), fill=255, width=W(1.1)); d.line(pts((9.2, 16.6), (14.8, 16.6)), fill=255, width=W(1.1))
    d.ellipse((P(10.7), P(6.2), P(13.3), P(8.8)), fill=255)
    for r in (4.0, 6.4):
        d.arc((P(12 - r), P(7.5 - r), P(12 + r), P(7.5 + r)), -50, 50, fill=255, width=W(1.2))
        d.arc((P(12 - r), P(7.5 - r), P(12 + r), P(7.5 + r)), 130, 230, fill=255, width=W(1.2))
    return im
def phone():
    im, d = new()
    d.rounded_rectangle((P(8.2), P(4.6), P(15.8), P(19.4)), radius=P(1.6), fill=255)
    d.rectangle((P(9.4), P(6.6), P(14.6), P(15.6)), fill=0)
    d.ellipse((P(11.2), P(16.6), P(12.8), P(18.2)), fill=0)
    return im
def cross():
    im, d = new()
    d.rounded_rectangle((P(9.8), P(5.2), P(14.2), P(18.8)), radius=P(0.8), fill=255)
    d.rounded_rectangle((P(5.2), P(9.8), P(18.8), P(14.2)), radius=P(0.8), fill=255)
    return im
def flame():
    im, d = new()
    d.polygon(pts((12.4, 4.4), (15.4, 8.6), (17.2, 12.4), (16.8, 15.8), (14.8, 18.4), (12, 19.4), (9.2, 18.4), (7.2, 15.8), (7.0, 12.6),
                  (8.6, 9.6), (9.8, 11.6), (10.6, 8.4)), fill=255)
    d.polygon(pts((12.2, 12.6), (13.8, 15.2), (13.4, 17.2), (12, 18.0), (10.6, 17.2), (10.4, 15.4)), fill=0)
    return im
def shield():
    im, d = new()
    d.polygon(pts((12, 4.6), (18.2, 6.8), (18.0, 12.4), (15.6, 16.8), (12, 19.4), (8.4, 16.8), (6.0, 12.4), (5.8, 6.8)), fill=255)
    s = star().resize((N // 2, N // 2), Image.LANCZOS)
    im.paste(0, (N // 4, N // 4 - int(P(0.4))), s)
    return im
def warning():
    im, d = new()
    d.polygon(pts((12, 4.4), (19.8, 18.4), (4.2, 18.4)), fill=255)
    d.rectangle((P(11.1), P(9.0), P(12.9), P(14.2)), fill=0)
    d.ellipse((P(11.0), P(15.2), P(13.0), P(17.2)), fill=0)
    return im
def satellite():
    im, d = new()
    d.rounded_rectangle((P(9.6), P(9.4), P(14.4), P(14.6)), radius=P(0.8), fill=255)
    for x0 in (2.6, 15.6):
        d.rectangle((P(x0), P(10.0), P(x0 + 5.8), P(14.0)), fill=255)
        d.line(pts((x0 + 2.9, 10.0), (x0 + 2.9, 14.0)), fill=0, width=W(0.7))
    d.rectangle((P(8.4), P(11.5), P(15.6), P(12.5)), fill=255)
    d.line(pts((12, 14.6), (12, 17.0)), fill=255, width=W(1.1))
    d.pieslice((P(9.4), P(15.6), P(14.6), P(20.8)), 180, 360, fill=255)
    return im.rotate(40, resample=Image.BICUBIC, center=(N / 2, N / 2))
def computer():
    im, d = new()
    d.rounded_rectangle((P(5.2), P(5.8), P(18.8), P(15.4)), radius=P(1.2), fill=255)
    d.rectangle((P(6.8), P(7.4), P(17.2), P(13.8)), fill=0)
    d.rectangle((P(10.8), P(15.4), P(13.2), P(17.6)), fill=255)
    d.rounded_rectangle((P(8.2), P(17.4), P(15.8), P(18.8)), radius=P(0.6), fill=255)
    return im
def mail():
    im, d = new()
    d.rounded_rectangle((P(4.6), P(7.2), P(19.4), P(17.2)), radius=P(1.2), fill=255)
    d.line(pts((5.4, 8.2), (12, 13.2), (18.6, 8.2)), fill=0, width=W(1.2), joint="curve")
    return im
def building():
    im, d = new()
    d.rectangle((P(6.6), P(5.6), P(17.4), P(18.8)), fill=255)
    for y in (7.4, 10.4, 13.4):
        for x in (8.4, 11.2, 14.0):
            d.rectangle((P(x), P(y), P(x + 1.6), P(y + 1.6)), fill=0)
    d.rectangle((P(11.0), P(16.2), P(13.0), P(18.9)), fill=0)
    return im
def tent():
    im, d = new()
    d.polygon(pts((12, 5.6), (19.6, 18.2), (4.4, 18.2)), fill=255)
    d.polygon(pts((12, 11.4), (15.0, 18.3), (9.0, 18.3)), fill=0)
    d.line(pts((12, 5.8), (13.6, 3.8)), fill=255, width=W(1.0)); d.line(pts((12, 5.8), (10.4, 3.8)), fill=255, width=W(1.0))
    return im
def train():
    im, d = new()
    d.rounded_rectangle((P(7.0), P(4.6), P(17.0), P(16.4)), radius=P(2.2), fill=255)
    d.rounded_rectangle((P(8.6), P(6.6), P(15.4), P(10.6)), radius=P(0.8), fill=0)
    for x in (9.8, 14.2):
        d.ellipse((P(x - 1.0), P(13.2 - 1.0), P(x + 1.0), P(13.2 + 1.0)), fill=0)
    d.line(pts((9.2, 16.2), (7.0, 19.6)), fill=255, width=W(1.3)); d.line(pts((14.8, 16.2), (17.0, 19.6)), fill=255, width=W(1.3))
    return im
def eye():
    im, d = new()
    d.polygon(pts((4.2, 12), (8.0, 8.2), (12, 7.0), (16.0, 8.2), (19.8, 12), (16.0, 15.8), (12, 17.0), (8.0, 15.8)), fill=255)
    d.ellipse((P(9.2), P(9.2), P(14.8), P(14.8)), fill=0)
    d.ellipse((P(10.8), P(10.8), P(13.2), P(13.2)), fill=255)
    return im
def dish():
    im, d = new()
    d.pieslice((P(4.2), P(3.6), P(17.8), P(17.2)), 45, 225, fill=255)
    d.line(pts((11.0, 10.4), (15.6, 5.8)), fill=255, width=W(1.2))
    d.ellipse((P(14.8), P(4.6), P(17.0), P(6.8)), fill=255)
    d.line(pts((9.4, 14.6), (7.6, 19.2)), fill=255, width=W(1.3)); d.line(pts((9.4, 14.6), (13.0, 19.2)), fill=255, width=W(1.3))
    d.line(pts((6.6, 19.2), (14.0, 19.2)), fill=255, width=W(1.3))
    return im
def storm():
    im, d = new()
    d.ellipse((P(8.4), P(8.4), P(15.6), P(15.6)), outline=255, width=W(2.0))
    d.arc((P(8.4), P(3.6), P(20.4), P(15.6)), 180, 290, fill=255, width=W(2.0))      # a tail up and to the right
    d.arc((P(3.6), P(8.4), P(15.6), P(20.4)), 0, 110, fill=255, width=W(2.0))        # and one down and to the left
    return im
def rocket():
    im, d = new()
    d.polygon(pts((12, 3.8), (14.6, 7.6), (14.6, 15.0), (9.4, 15.0), (9.4, 7.6)), fill=255)
    d.polygon(pts((9.4, 11.6), (6.4, 16.6), (9.4, 15.6)), fill=255); d.polygon(pts((14.6, 11.6), (17.6, 16.6), (14.6, 15.6)), fill=255)
    d.ellipse((P(10.9), P(7.6), P(13.1), P(9.8)), fill=0)
    d.polygon(pts((10.4, 16.0), (13.6, 16.0), (12, 20.0)), fill=255)
    return im
def triangle():
    im, d = new()
    d.polygon(pts((12, 5.2), (19.2, 17.8), (4.8, 17.8)), outline=255, width=W(1.8))
    d.ellipse((P(10.8), P(12.4), P(13.2), P(14.8)), fill=255)
    return im
def lighthouse():
    im, d = new()
    d.polygon(pts((10.2, 9.4), (13.8, 9.4), (15.2, 18.8), (8.8, 18.8)), fill=255)
    d.rectangle((P(9.8), P(6.2), P(14.2), P(9.0)), fill=255)
    d.polygon(pts((9.4, 6.2), (12, 3.8), (14.6, 6.2)), fill=255)
    d.rectangle((P(9.6), P(12.4), P(14.6), P(14.2)), fill=0)
    d.line(pts((15.4, 7.4), (19.4, 6.0)), fill=255, width=W(1.0)); d.line(pts((15.4, 8.2), (19.4, 9.6)), fill=255, width=W(1.0))
    d.line(pts((8.6, 7.4), (4.6, 6.0)), fill=255, width=W(1.0)); d.line(pts((8.6, 8.2), (4.6, 9.6)), fill=255, width=W(1.0))
    return im
def water():
    im, d = new()
    d.polygon(pts((12, 4.4), (16.4, 11.6), (16.9, 14.2), (15.6, 17.4), (12, 19.0), (8.4, 17.4), (7.1, 14.2), (7.6, 11.6)), fill=255)
    return im

GLYPHS = [("dot", dot), ("car", car), ("house", house), ("person", person), ("truck", truck), ("bus", bus),
          ("motorcycle", motorcycle), ("bicycle", bicycle), ("ship", ship), ("yacht", yacht), ("plane", plane),
          ("helicopter", helicopter), ("balloon", balloon), ("weather", weather), ("star", star), ("globe", globe),
          ("tower", tower), ("phone", phone), ("cross", cross), ("flame", flame), ("shield", shield), ("warning", warning),
          ("satellite", satellite), ("computer", computer), ("mail", mail), ("building", building), ("tent", tent),
          ("train", train), ("eye", eye), ("dish", dish), ("storm", storm), ("rocket", rocket), ("triangle", triangle),
          ("lighthouse", lighthouse), ("water", water)]
GI = {n: i for i, (n, _) in enumerate(GLYPHS)}

COLORS = [("gray", (142, 142, 147)), ("blue", (10, 132, 255)), ("green", (40, 180, 76)), ("orange", (245, 150, 10)),
          ("red", (235, 60, 50)), ("purple", (175, 82, 222)), ("teal", (20, 170, 190)), ("pink", (240, 60, 110)),
          ("brown", (162, 132, 94)), ("indigo", (94, 92, 230))]
CI = {n: i for i, (n, _) in enumerate(COLORS)}

# symbol code -> (picture, colour); the names are aprs_sym_name's (aprs_fmt.c)
PRIM = {'!': ("shield", "blue"), '#': ("star", "green"), '$': ("phone", "green"), '%': ("computer", "indigo"), '&': ("globe", "purple"),
        "'": ("plane", "purple"), '(': ("satellite", "indigo"), '*': ("car", "teal"), '+': ("cross", "red"), '-': ("house", "green"),
        '/': ("dot", "red"), ';': ("tent", "green"), '<': ("motorcycle", "blue"), '=': ("train", "gray"), '>': ("car", "blue"),
        '?': ("computer", "gray"), '@': ("storm", "red"), 'A': ("cross", "orange"), 'E': ("eye", "indigo"), 'O': ("balloon", "pink"),
        'P': ("shield", "blue"), 'R': ("bus", "teal"), 'S': ("rocket", "indigo"), 'U': ("bus", "orange"), 'X': ("helicopter", "purple"),
        'Y': ("yacht", "teal"), '[': ("person", "orange"), '\\': ("triangle", "orange"), '^': ("plane", "indigo"), '_': ("weather", "blue"),
        'a': ("cross", "red"), 'b': ("bicycle", "teal"), 'f': ("flame", "red"), 'g': ("plane", "teal"), 'h': ("cross", "blue"),
        'j': ("car", "green"), 'k': ("truck", "blue"), 'n': ("computer", "teal"), 'r': ("tower", "orange"), 's': ("ship", "teal"),
        'u': ("truck", "indigo"), 'v': ("bus", "blue"), 'w': ("water", "blue"), 'y': ("house", "teal"), 'o': ("building", "red"),
        'c': ("warning", "orange"), 'd': ("flame", "orange"), 'i': ("dot", "teal"), 'l': ("computer", "blue"), 'm': ("tower", "purple"),
        'p': ("car", "orange"), 't': ("truck", "gray"), 'z': ("tent", "brown"), 'H': ("building", "brown"), 'K': ("building", "orange"),
        'N': ("mail", "indigo"), '`': ("dish", "gray"), ']': ("mail", "orange"), 'I': ("globe", "blue"), 'C': ("ship", "green"),
        'F': ("truck", "green"), '"': ("weather", "gray"), 'W': ("weather", "indigo"), 'q': ("dot", "indigo"), 'G': ("dot", "indigo")}
ALT = {'#': ("star", "green"), '&': ("globe", "purple"), '-': ("house", "green"), '>': ("car", "blue"), '_': ("weather", "blue"),
       'a': ("cross", "red"), 'n': ("computer", "teal"), 'k': ("car", "indigo"), 'u': ("truck", "blue"), 's': ("ship", "teal"),
       '!': ("warning", "red"), 'o': ("building", "red"), 'L': ("lighthouse", "orange"), 'N': ("lighthouse", "teal"), 'O': ("rocket", "indigo"),
       '[': ("weather", "gray"), 'S': ("satellite", "indigo"), 'W': ("weather", "indigo"), '@': ("storm", "red"), '^': ("plane", "indigo"),
       'h': ("building", "brown"), 'r': ("tower", "orange"), 'w': ("water", "blue"), ';': ("tent", "green"), 'v': ("bus", "blue"),
       'j': ("car", "green"), '<': ("motorcycle", "blue"), 'b': ("bicycle", "teal"), 'f': ("flame", "red"), '+': ("cross", "red"),
       'E': ("flame", "orange"), 'c': ("warning", "orange"), 'y': ("house", "teal"), 'R': ("bus", "teal"), 'Y': ("yacht", "teal")}

def cov(im):                                    # 24 x 24, 0..3
    s = im.resize((S, S), Image.BOX)
    b = s.tobytes()
    return [min(3, (v * 3 + 127) // 255) for v in b]
def pack(c):
    return [c[i] | c[i + 1] << 2 | c[i + 2] << 4 | c[i + 3] << 6 for i in range(0, S * S, 4)]

disc, dd = new(); dd.ellipse((P(0.4), P(0.4), P(23.6), P(23.6)), fill=255)
masks = [cov(f()) for _, f in GLYPHS]
dmask = cov(disc)

with open(OUT, "w") as f:
    f.write("// SPDX-License-Identifier: GPL-3.0-or-later\n// WaveX DM-32 APRS symbols: WaveX's own pictures, made by tools/gen_aprs_syms.py. Do not edit.\n"
            "// A picture is white on a coloured disc; 2 bits of coverage a pixel, 4 pixels a byte, low bits first.\n#pragma once\n")
    f.write("#define APRS_SYM_N %d\n#define APRS_GL_N %d\n" % (S, len(GLYPHS)))
    f.write("enum { " + ", ".join("AG_" + n.upper() for n, _ in GLYPHS) + " };\n")
    f.write("static const uint8_t aprs_disc[%d] = { %s };\n" % (S * S // 4, ",".join(str(v) for v in pack(dmask))))
    f.write("static const uint8_t aprs_gl[APRS_GL_N][%d] = {\n" % (S * S // 4))
    for (n, _), m in zip(GLYPHS, masks):
        f.write("\t{ " + ",".join(str(v) for v in pack(m)) + " },\t// " + n + "\n")
    f.write("};\n")
    f.write("static const uint16_t aprs_sym_col[%d] = { %s };\t// %s\n" % (len(COLORS),
            ", ".join("0x%04X" % (((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)) for _, (r, g, b) in COLORS), ", ".join(n for n, _ in COLORS)))
    f.write("// for each code '!'..'~': the picture (low 6 bits; 63: none, the code's own character on a grey disc) and the colour\n")
    for name, tab in (("aprs_sym_prim", PRIM), ("aprs_sym_alt", ALT)):
        row = []
        for c in range(33, 127):
            e = tab.get(chr(c))
            row.append("{ %d, %d }" % ((GI[e[0]], CI[e[1]]) if e else (63, 0)))
        f.write("static const struct { uint8_t gl, col; } %s[94] = { %s };\n" % (name, ", ".join(row)))
print("%d pictures, %d bytes of pictures" % (len(GLYPHS), (len(GLYPHS) + 1) * S * S // 4))

if PREVIEW:
    Z = 4
    cols = 12
    tabs = [("/" + k, v) for k, v in sorted(PRIM.items())] + [("\\" + k, v) for k, v in sorted(ALT.items())]
    rows = (len(tabs) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * (S + 8) * Z, rows * (S + 8) * Z), (28, 28, 30))
    for i, (code, (g, col)) in enumerate(tabs):
        m = masks[GI[g]]; rgb = dict(COLORS)[col]
        tile = Image.new("RGB", (S, S), (28, 28, 30)); px = tile.load()
        for y in range(S):
            for x in range(S):
                a = dmask[y * S + x] * 5; b = m[y * S + x] * 5
                base = tuple((rgb[k] * a + 28 * (15 - a)) // 15 if k < 2 else (rgb[k] * a + 30 * (15 - a)) // 15 for k in range(3))
                px[x, y] = tuple((255 * b + base[k] * (15 - b)) // 15 for k in range(3))
        sheet.paste(tile.resize((S * Z, S * Z), Image.NEAREST), ((i % cols) * (S + 8) * Z + 4 * Z, (i // cols) * (S + 8) * Z + 4 * Z))
    sheet.save(PREVIEW)
