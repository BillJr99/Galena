#!/usr/bin/env python3
"""Remakes the docs/guide screenshots of the zone list and Find from the simulator. Galena has no GMRS, so the
pictures WaveX took with a GMRS zone and GMRS channels are made again here. Needs build/sim (make sim).
   python3 tools/galena/guide-shots.py [build/sim] [docs/guide]
The channel area is made here, as tests/chmode_test.sh does: zones Home, Repeaters, DMR and Listening."""
import os, re, struct, subprocess, sys, tempfile, zlib

SIM = sys.argv[1] if len(sys.argv) > 1 else 'build/sim'
OUT = sys.argv[2] if len(sys.argv) > 2 else 'docs/guide'
TOP = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def rec(name, rx, tx=None, rxt=0, txt=0, flags=1):	# a channel record (src/chans.h): name, Hz, tones (0.1 Hz), flags
    r = bytearray(40); r[0:len(name)] = name.encode()
    struct.pack_into('<IIHH', r, 14, rx, rx if tx is None else tx, rxt, txt); r[26] = flags; return bytes(r)


def channel_area(path, ticks):
    home = [rec('2M CALL', 146520000), rec('70CM CALL', 446000000), rec('HILLTOP RPT', 146940000, 146340000, 0, 1000),
            rec('TOWN RPT', 444100000, 449100000, 1230, 1230), rec('APRS', 144390000, flags=1 | 64), rec('2M TONE', 146520000, rxt=670, txt=670),
            rec('ISS VOICE', 145800000)]
    zones = [('Home', home),
             ('Repeaters', [('RPT 146.94', 146940000), ('RPT 147.03', 147030000), ('RPT 146.67', 146670000), ('RPT 145.23', 145230000),
                            ('RPT 444.20', 444200000), ('RPT 442.50', 442500000), ('RPT 443.85', 443850000), ('RPT 449.10', 449100000)]),
             ('DMR', [('DMR 441.00', 441000000), ('DMR 145.79', 145790000), ('DMR 446.07', 446075000), ('DMR 433.45', 433450000)]),
             ('Listening', [('AIR 121.5', 121500000), ('MARINE 16', 156800000), ('NOAA 2', 162400000), ('FM 98.1', 98100000)])]
    img = bytearray(b'\xFF' * (48 * 4096)); recs = []; members = []; ze = bytearray()
    for k, (name, chs) in enumerate(zones):
        first = len(members)
        for c in chs:
            members.append(len(recs)); recs.append(c if isinstance(c, bytes) else rec(*c))
        e = bytearray(24); e[0:len(name)] = name.encode(); struct.pack_into('<HH', e, 16, first, len(chs)); e[20] = ticks[k]; ze += e
    hdr = bytearray(16); hdr[0:4] = b'WXC1'; struct.pack_into('<HH', hdr, 4, len(zones), len(recs)); img[0:16] = hdr; img[16:16 + len(ze)] = ze
    for i, m in enumerate(members): struct.pack_into('<H', img, 4096 + 2 * i, m)
    for i, r in enumerate(recs): img[3 * 4096 + 40 * i:3 * 4096 + 40 * i + 40] = r
    open(path, 'wb').write(img)


def png(raw, path, w=240, h=320, scale=2):	# RGB565 little endian -> RGB PNG, each pixel scale x scale
    rows = bytearray()
    for y in range(h):
        line = bytearray()
        for x in range(w):
            v = raw[2 * (y * w + x)] | raw[2 * (y * w + x) + 1] << 8
            line += bytes(((v >> 11) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31)) * scale
        rows += (b'\x00' + line) * scale
    chunk = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xFFFFFFFF)
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w * scale, h * scale, 8, 2, 0, 0, 0))
                           + chunk(b'IDAT', zlib.compress(bytes(rows), 9)) + chunk(b'IEND', b''))


def shot(name, keys, ticks=(0, 0, 0, 0)):
    with tempfile.TemporaryDirectory() as d:
        ch = os.path.join(d, 'ch.bin'); out = os.path.join(d, 'out.rgb565')
        channel_area(ch, ticks)
        env = dict(os.environ, SIM_FLASH='/nonexistent', SIM_CH=ch, SIM_POKE=os.environ.get('SHOT_POKE', 'v0=0,v1=4,v17=1'))
        subprocess.run([os.path.abspath(SIM), 'gps t:200 ' + keys + ' gps t:50', out], env=env, cwd=TOP, check=True, capture_output=True)
        png(open(out, 'rb').read(), os.path.join(OUT, name + '.png'))
        print('wrote', os.path.join(OUT, name + '.png'))


apps = re.search(r'enum \{ (A_P25.*?A_NONE) \}', open(os.path.join(TOP, 'src/ui.c')).read(), re.S).group(1)
A_FIND = [a.strip() for a in re.sub(r'//[^\n]*', '', apps).split(',')].index('A_FIND')
shot('zones', 'open:4 down t:500')					# the zone list, Home picked
shot('zones_ch', 'open:4 down down t:500', (0, 1, 1, 0))		# Repeaters and DMR ticked (channel mode)
# the home screen (side B, the other side, is the WaveX zone's 70CM CALL until one is chosen)
shot('home_callouts', 'sel:0,0 t:1500')					# channel 1 of Home, a strong signal (146.52)
shot('home_rpt', 'quiet sel:0,2 t:800')					# a repeater channel: - offset, tx T100.0
shot('home_muted', 'sel:0,5 t:1500')					# 146.52 heard, receive tone 67.0: muted, "no tone"
shot('home_tx', 'quiet sel:0,0 t:300 PTT t:1200')			# transmitting on 2M CALL
os.environ['SIM_DMRID'] = '1234567'
shot('home_dmr', 'quiet vfo:438800000 vfomode:1 t:1500 rx:9')					# a DMR call heard (made up by the simulator): no AMBE voice
shot('home_vfo', 'vfo:146520000 t:1500')				# the VFO
shot('home_type', 'vfo:146520000 t:500 1 4 6 t:100')			# typing a frequency
shot('home_chtype', 'zone:0 t:500 1')				# typing a channel number (the WaveX zone)
shot('home_scan', 'quiet sel:0,0 t:300 # t:1500')			# scanning: the SCAN pill
shot('dual', 'open:213 ok t:300')					# the DUAL app, dual watch on
shot('home_dual', 'open:213 ok open:-1 t:1500')				# dual watch on, side A heard
shot('home_sideb', 'quiet open:213 ok open:-1 st:0,446000000,-60 t:1500')	# side B (70CM CALL) heard
shot('find', 'open:%d 6 6 t:2000 6 6 6 t:2000 2 t:2000 2 t:2000' % (200 + A_FIND))	# N O A A typed
