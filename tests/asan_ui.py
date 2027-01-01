#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# The whole user interface under the address and undefined-behaviour sanitizers: the simulator is built with them and
# driven through every channel of a deliberately awkward channel set, every app, every Settings row and a few
# thousand random keys. A text buffer one character too short stops the test here instead of the radio (1.3: a
# receive-only channel with a transmit tone overflowed the home screen's detail line and the radio switched off).
#   python3 tests/asan_ui.py [quick]        from the tree's top folder; exit code 1 on any finding
import os, random, re, struct, subprocess, sys, tempfile

TOP = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
QUICK = len(sys.argv) > 1 and sys.argv[1] == 'quick'
EXTRA = os.environ.get('EXTRA', '').split()
if '-DGALENA_SIM' not in EXTRA: EXTRA.append('-DGALENA_SIM')	# the sim source list from the Makefile, with the sim's own macro
VOICE_DIR = os.environ.get('VOICE_DIR', '')	# (the Makefile's: the build with the AMBE voice source)
if VOICE_DIR: EXTRA += ['-DVOICE_AMBE', '-I' + VOICE_DIR, '-Isrc', '-Isrc/mbe']
WORK = tempfile.mkdtemp(prefix='wx-asan-')
SIM = os.path.join(WORK, 'sim_asan')

def build():
    mk = open(os.path.join(TOP, 'Makefile')).read()
    m = re.search(r'-o build/sim (.*)', mk)
    srcs = m.group(1).split()
    cmd = ['gcc'] + EXTRA + ['-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined', '-fno-omit-frame-pointer', '-w', '-o', SIM] + srcs
    subprocess.run(cmd, cwd=TOP, check=True)

# ---- an awkward channel set: the longest names, every mode, every mix of tones, receive only, AM / SSB ----
def rec(name, rx, tx, rt=0, tt=0, wide=1, mode=0, cc=1, ts=1, tg=0, group=1, am=0, power=0, sq=0, skip=0, rxg=0):
    r = bytearray(40); nm = name.encode()[:14]; r[0:len(nm)] = nm
    struct.pack_into('<II', r, 14, rx, tx); struct.pack_into('<HH', r, 22, rt, tt)
    r[26] = (wide & 1) | (group & 1) << 1 | (am & 3) << 2 | (power & 3) << 4 | (skip & 1) << 6
    r[27] = mode; r[28] = (cc & 15) | (0x10 if ts == 2 else 0); r[29] = sq
    struct.pack_into('<I', r, 30, tg); r[34] = rxg
    return bytes(r)
def channel_image():
    W = 'WWWWWWWWWWWWWW'		# 14 of the widest letter
    tones = [0, 670, 2541, 0x8000 | 0o754, 0xC000 | 0o754]
    zones = []
    fm = []
    for rx, shift in ((146520000, 0), (146940000, -600000), (147000000, 600000), (444100000, 5000000), (173037500, None), (27185000, None), (121500000, None), (1296000000, None), (50125000, None)):
        for rt in tones:
            for tt in tones:
                for wide in (0, 1):
                    fm.append(rec(W, rx, 0 if shift is None else rx + shift, rt, tt, wide, power=3, sq=10))
    zones.append((W + 'WW', fm[:400]))
    dig = []
    for mode in range(0, 9):
        for tx in (0, 446000000):
            for tg in (0, 9, 16777215, 4294967294):
                dig.append(rec(W, 441000000, tx, mode=mode, cc=15, ts=2, tg=tg, group=tg & 1, rxg=16))
    zones.append(('Digital modes', dig))
    zones.append(('AM and SSB', [rec(W, f, tx, am=am, rt=rt) for f in (27185000, 121500000, 144200000) for am in (1, 2) for tx in (0, f) for rt in (0, 1000)]))
    zones.append(('Odd', [rec('', 146520000, 146520000), rec('\x7f\x80\xff', 146520000, 0xFFFFFFFF, 0xFFFF, 0xFFFF), rec(W, 16000000, 1300000000, 1, 0xFFFE), rec(W, 999999999, 1)]))
    zones.append(('Empty', []))
    img = bytearray(b'\xFF' * (48 * 4096)); recs = []; members = []; ze = bytearray()
    for name, chs in zones:
        first = len(members)
        for c in chs: members.append(len(recs)); recs.append(c)
        e = bytearray(24); nm = name.encode()[:16]; e[0:len(nm)] = nm; struct.pack_into('<HH', e, 16, first, len(chs)); ze += e
    hdr = bytearray(16); hdr[0:4] = b'WXC1'; struct.pack_into('<HH', hdr, 4, len(zones), len(recs)); img[0:16] = hdr; img[16:16 + len(ze)] = ze
    for z in range(16):			# sixteen full receive lists with the longest names
        rx = bytearray(56); rx[0:8] = b'WWWWWWWW'; struct.pack_into('<12I', rx, 8, *([16777215] * 12)); img[0xC20 + 56 * z:0xC20 + 56 * z + 56] = rx
    for i, m in enumerate(members): struct.pack_into('<H', img, 4096 + 2 * i, m)
    for i, r in enumerate(recs): img[3 * 4096 + 40 * i:3 * 4096 + 40 * i + 40] = r
    names = sorted((k << 24 | n, 'WWWWWWWWWWWW') for k in (1, 2, 3) for n in (0, 9, 91, 100, 16777215))
    t = bytearray(16); t[0:4] = b'WXTN'; struct.pack_into('<HH', t, 4, len(names), 16)
    for key, nm in names: e = bytearray(16); struct.pack_into('<I', e, 0, key); e[4:16] = nm.encode()[:12]; t += e
    img[46 * 4096:46 * 4096 + len(t)] = t
    p = os.path.join(WORK, 'awkward.bin'); open(p, 'wb').write(img)
    return p, [len(c) for _, c in zones]

fails = 0
def run(name, tokens, env=None, cwd=None):
    global fails
    e = dict(os.environ, ASAN_OPTIONS='detect_leaks=0:abort_on_error=0:halt_on_error=1', UBSAN_OPTIONS='print_stacktrace=1')
    e.setdefault('SIM_FLASH', '/nonexistent')
    if env: e.update(env)
    r = subprocess.run([SIM, ' '.join(tokens), os.path.join(WORK, 'out.rgb565')], env=e, cwd=cwd or TOP, capture_output=True, text=True, errors='replace', timeout=900)
    bad = r.returncode != 0 or 'AddressSanitizer' in r.stderr or 'runtime error' in r.stderr
    if bad:
        fails += 1
        lines = [l for l in r.stderr.splitlines() if 'ERROR' in l or 'runtime error' in l or re.match(r'\s+#[0-6] ', l) or "This frame" in l or "overflows this variable" in l]
        print('FAIL', name, '(exit %d)' % r.returncode); print('\n'.join('    ' + l[:200] for l in lines[:14]))
    else: print('ok  ', name)
    return not bad

KEYS = ['ok', 'back', 'up', 'down', 'p1', 'p2', 'sk1', 'sk2', '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', '*', '#']
def mash(rng, n, weights=None):
    out = []
    for _ in range(n):
        k = rng.choice(KEYS)
        r = rng.random()
        if r < 0.04: out.append('hold:' + k)
        elif r < 0.08: out += ['PTT', 't:300', 'PTTUP']
        elif r < 0.10: out.append('holdback')
        elif r < 0.14: out.append('rx:%d' % rng.randint(0, 15))
        elif r < 0.16: out.append('p25call:%d' % rng.choice([1, 100, 65535]))
        else: out.append('tap:' + k if k in ('*', 'sk1', 'sk2') and rng.random() < 0.5 else k)
        out.append('t:%d' % rng.choice([20, 60, 150, 400, 1200]))
    return out

def main():
    build()
    img, lens = channel_image()
    CH = {'SIM_CH': img}
    APRS = {'SIM_APRS': '|'.join(['W1DEMO-3>APMI06,WIDE2-1:!4045.12NS07357.80W#PHG5130 ' + 'W' * 60,
        'K1DEMO-9>APDR16,W1DEMO-3*,WIDE2-1:=4048.30N/07402.10W>210/045/A=000312 ' + 'W' * 60,
        'N1DEMO>APRS:!4038.50N/07410.20W_220/004g010t068r000p000P000h55b10132' + 'W' * 40,
        'K1DEMO-9>APDR16,WIDE1-1::N0CALL-9 :' + 'W' * 67 + '{12345',
        'WWWWWW-15>APZWVX,WIDE1-1,WIDE2-2,WIDE3-3,WIDE4-4,WIDE5-5,WIDE6-6,WIDE7-7:;WWWWWWWWW*101830z4041.00N/07359.00Wo' + 'W' * 43])}
    # 1. every channel of every zone, on both sides: drawn quiet, receiving and transmitting
    # (the rows of the zone list are walked blindly, a few more than this set has: a build with more zones is covered too)
    for side in ('A', 'B'):
        for row in range(len(lens) + 8):
            t = ['gps', 't:300'] + (['tap:*', 't:300'] if side == 'B' else []) + ['open:4'] + ['down'] * row + ['ok', 'ok', 't:200']
            for i in range(60 if QUICK else 420):
                t += ['up', 't:100', 'rx:15', 't:40', 'PTT', 't:120', 'PTTUP', 't:60']
            run('channels of zone row %d, side %s' % (row, side), t, CH)
    # the built-in zone and the VFO in every mode, receiving and transmitting, with the longest tone / offset texts
    t = ['gps', 'mycall', 't:300']
    for i in range(44): t += ['up', 't:100', 'rx:15', 't:40', 'PTT', 't:120', 'PTTUP', 't:60']
    for m in range(13): t += ['sk1', 't:300', 'rx:15', 't:60', 'p25call:65535', 't:300', 'PTT', 't:400', 'PTTUP', 't:200', '1', '2', '9', '6', '0', '0', '0', 't:300']
    run('built-in zone and every VFO mode', t, CH)
    for poke in ('v0=0,v3=0,v4=6,v6=208,x153=208', 'v0=0,v3=0,v4=12,v5=50,x152=50', 'v0=1,v7=15,v8=1,v9=12,x130=255,x131=255,x132=255,x133=0', 'v0=9', 'v0=10', 'v0=6', 'v0=7', 'v0=8', 'v0=2', 'v0=3', 'v0=4', 'v0=5'):
        # (f=1: the radio starts on the VFO, so the poked offset and tone are on it: SK1 from a channel clears them since 1.3)
        t = ['gps', 'mycall', 't:300', 'rx:15', 't:100', 'p25call:65535', 't:300', 'PTT', 't:600', 'PTTUP', 't:300', 'tap:*', 't:300', 'tap:*', 't:300', 'open:13', 'ok', 't:500', 'back', 'back', 't:800']
        t += ['up', 't:300', 'rx:15', 't:100', 'PTT', 't:300', 'PTTUP', 't:1800']				# a step keeps them
        t += ['1', '6', '2', '5', '5', '0', '0', 't:100', 'rx:15', 't:300', 'PTT', 't:300', 'PTTUP', 't:2600']	# a typed frequency starts clean
        run('VFO with settings ' + poke, t, dict(CH, SIM_POKE='f=1,x254=3,' + poke))
        # 1.3: the jumps that start the VFO clean, each from a VFO with the offset and tone on: Recent, CB, Scope, SSTV, a
        # talk group from Contacts, the mode button from a channel, and with ARS on (x198)
        for jump in (['open:6', 'ok'], ['open:20', 'ok'], ['open:1', 't:2500', 'ok'], ['open:21', 't:300', '4', '3', '4', '0', 'ok', 't:300', 'back'], ['open:3'] + ['down'] * 9 + ['ok'],
                     ['open:16', 't:3000', 'ok', 't:4000'], ['open:4', 'ok', 'ok', 't:300', 'sk1'], ['open:0', 'ok', 't:300', 'back'], ['1', '4', '6', '9', '4', '0', '0']):
            run('VFO with settings %s, then %s' % (poke, ' '.join(jump[:2])), ['gps', 'mycall', 't:1500'] + jump + ['t:200', 'rx:15', 't:300', 'PTT', 't:300', 'PTTUP', 't:2600', 'tap:*', 't:300'],
                dict(CH, SIM_POKE='f=1,x254=3,x198=1,' + poke))
    # 2. scanning, each choice of Settings > Scan, from each kind of zone
    for scan in (0, 1, 2):
        for z in range(len(lens) + 1):
            t = ['quiet', 'gps', 't:300'] + (['open:4'] + ['down'] * z + ['ok', 'ok'] if z else []) + ['t:200', '#', 't:%d' % (8000 if QUICK else 40000), 'tap:*', 't:500', 'tap:*', 't:2000', 'up', 'down', 't:500', '#', 't:300']
            run('scan choice %d from zone %d' % (scan, z), t, dict(CH, SIM_POKE='v1=4,x211=%d' % scan))
    # 3. every app and tool: opened with a fix, a call sign and stations heard, then every key, then typing a lot
    apps = list(range(0, 26)) + list(range(100, 111)) + list(range(200, 245))
    for a in apps:
        t = ['gps', 'gpsmove', 'mycall', 'aprsdemo', 'aprsenv', 't:300', 'open:%d' % a, 't:400']
        for k in KEYS: t += [k, 't:150']
        t += ['open:%d' % a, 't:200'] + ['7', 't:1100'] * 70 + ['ok', 't:300', 'open:%d' % a, 't:200'] + ['9'] * 70 + ['#', 't:200', 'ok', 't:500', 'back', 'back', 'back', 't:300']
        run('app %d: every key and long typing' % a, t, dict(CH, **APRS))
    # 3b. Tools > DMR check (1.3): on DMR and off it, on each RF section, receiving a made-up over, a slot it can't use,
    # sending, and with every count at its widest; its keys (5 the color code mode, 1 / 3 the gain, 7 the polarity, OK)
    for env in ({}, {'SIM_DMRCHK': '1'}, {'SIM_DMRCHK': '2', 'SIM_RFB': '1'}, {'SIM_DMRCHK': '1', 'SIM_RFB': '1', 'SIM_CODEC': '1'}, {'SIM_DMRCHK': '3', 'SIM_CODEC': '1'}):
        for dmr in (['sk1'] * 4, []):
            t = ['gps', 't:300'] + dmr + ['t:300', 'open:110', 't:1500']
            for k in ('5', 't:1700', '5', 't:1700', '5', 't:1700', '1', '1', '3', '7', 'ok', 't:600', 'PTT', 't:2500', 'PTTUP', 't:1200', 'PTT', 't:300', '5', '7', '1', 'PTTUP', 't:400'): t.append(k)
            t += ['3'] * 70 + ['1'] * 140 + ['t:300', 'back', 't:200', 'open:110', 't:300', 'sk1', 't:600', 'sk1', 't:600', 'back', 'back', 't:300']
            run('DMR check %s %s' % (' '.join('%s=%s' % kv for kv in sorted(env.items())) or 'plain', 'on DMR' if dmr else 'off DMR'), t, dict(CH, SIM_POKE='f=1', **env))
    # 3c. channel mode (1.3): every zone ticked (0 on each row of the zone list), then Up and Down through all of them on
    # the home screen (the zone's name each time one is entered), the mode button held from each VFO mode, on both sides
    for side in ('A', 'B'):
        t = ['gps', 't:300'] + (['tap:*', 't:300'] if side == 'B' else []) + ['open:4']
        for row in range(len(lens) + 8): t += ['0', 't:1700', 'down']
        t += ['back', 'back', 't:300', 'open:4', 'down', 'ok', 'ok', 't:300']
        for i in range(120 if QUICK else 700): t += ['up', 't:60']
        for i in range(60 if QUICK else 300): t += ['down', 't:60', 'rx:15', 't:40']
        for m in range(12): t += ['sk1', 't:200'] * (m + 1) + ['hold:sk1', 't:400', 'up', 't:100', 'PTT', 't:100', 'PTTUP', 't:100']
        t += ['#', 't:%d' % (3000 if QUICK else 20000), '#', 't:300']
        run('channel mode: every zone ticked, side %s' % side, t, dict(CH, SIM_POKE='v1=4,x211=1'))
    # 3d. 1.5: the SSTV app's send page (#): every mode and picture, sent (the simulator runs the tones through without
    # waiting), a key in the middle of a picture and of the Morse ID after it (scankey), the refusals (no callsign, the
    # satellite band the app starts on, the TX limit, a digital VFO), with and without a start-up picture in the flash
    boot = os.path.join(WORK, 'boot.bin')
    img = bytearray(b'\xff' * (0x720000 + 16 + 240 * 320 * 2)); img[0x720000:0x720008] = b'WXBI' + struct.pack('<HH', 240, 320)
    img[0x720010:] = bytes((i * 7) & 255 for i in range(240 * 320 * 2))
    open(boot, 'wb').write(img)
    for flash in ('/nonexistent', boot):
        for poke, call in (('', ['mycall']), ('', []), ('v0=0,v11=1', ['mycall']), ('f=1,v0=1', ['mycall'])):
            t = ['gps'] + call + ['t:300', 'open:21', 't:300', '#', 't:300', 'ok', 't:200', 'back', 't:200', '1', '4', '5', '5', '2', 'ok', 't:1600', '#', 't:300']
            for m in range(7): t += ['ok' if m == 3 else 'down', 't:100', '*', 't:100']
            t += ['#', 't:300', 'scankey:40', 'ok', 't:300', 'down', 'scankey:300', '#', 't:300', 'back', 't:300', '#', 'up', 'ok', 't:2000', 'back', 'back', 't:300']
            env = dict(CH, SIM_FLASH=flash, **({'SIM_POKE': poke} if poke else {}))
            run('SSTV send page, %s, %s%s' % ('a start-up picture' if flash == boot else 'no picture', 'callsign' if call else 'no callsign', ', ' + poke if poke else ''), t, env)
    # 4. Settings: every group, every row stepped through its values (both ways)
    for g in range(9):
        t = ['gps', 't:300', 'ok', 'p1', 'ok'] + ['down'] * g + ['ok', 't:200']
        for row in range(14):
            t += ['ok'] * (20 if QUICK else 215) + ['t:100', 'p1', 'p1', '#', 't:100', 'back', 't:100']
            t += ['ok', 'p1', 'ok'] + ['down'] * g + ['ok'] + ['down'] * (row + 1) + ['t:100']
        run('Settings group %d' % g, t, CH)
    # 5. random keys from several starting points
    for seed in range(4 if QUICK else 24):
        rng = random.Random(seed)
        start = ['gps', 'mycall', 'aprsdemo', 't:300'] + (['open:%d' % rng.choice(apps)] if seed % 3 else [])
        run('random keys, seed %d' % seed, start + mash(rng, 300 if QUICK else 1500), dict(CH, **APRS, SIM_POKE='v1=4,x211=%d' % (seed % 3)))
    print('FAILED: %d' % fails if fails else 'asan_ui: nothing found')
    sys.exit(1 if fails else 0)
main()
