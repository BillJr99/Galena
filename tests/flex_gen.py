#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# FLEX 1600 bps 2-level encoder and test-signal generator for tests/flex_test.c (pure Python 3, no packages).
# Writes, for each case, NAME.raw (8 kHz mono int16 little-endian, like the radio's receive audio) and NAME.exp (the
# "capcode|text" lines a decoder should give, in order), and cases.txt: "NAME minimum-percent-found".
#   python3 tests/flex_gen.py OUTDIR
# The encoder follows the FLEX frame as multimon-ng's demod_flex.c / demod_flex_next.c read it (and gen_flex.c writes
# it), but is separate code: BCH(31,21) here is written from the generator polynomial, not from either.
import math, os, random, struct, sys

G = 0x769                      # x^10 + x^9 + x^8 + x^6 + x^5 + x^3 + 1, the BCH(31,21) generator (as POCSAG)

def bch_rem(v):                # remainder of a polynomial (bit i = x^i) divided by G
    for i in range(30, 9, -1):
        if v >> i & 1: v ^= G << (i - 10)
    return v

def word(d21):
    """A 32-bit code word as sent: 21 data bits (data bit 0 first), 10 BCH bits, even parity. Returns the 32 bits in
    transmission order as a list."""
    m = int(format(d21 & 0x1FFFFF, '021b')[::-1], 2)       # data bit 0 is the highest power
    c = m << 10; c |= bch_rem(c)
    p = bin(c).count('1') & 1
    return [int(b) for b in format(c, '031b')] + [p]

def nib(d):                    # the 4-bit check of the FIW and vector words: five nibbles and bit 20 add up to 0xF
    s = (d >> 4 & 15) + (d >> 8 & 15) + (d >> 12 & 15) + (d >> 16 & 15) + (d >> 20 & 1)
    return d | ((15 - s) & 15)

def fiw(cycle, frame): return nib(cycle << 4 | frame << 8)

def vector(typ, a, n): return nib(typ << 4 | a << 7 | n << 14)
def instr_vector(frame, slot): return nib(1 << 4 | 0 << 7 | frame << 10 | slot << 17)

def alpha_words(text, frag=3, cont=0, num=0, full=None):
    """Header word and content words for one fragment (7-bit characters, ETX filler; a first fragment starts with the
    signature)."""
    ch = [ord(c) & 0x7F for c in text]
    first = frag == 3
    sig = (~sum(ord(c) & 0x7F for c in (full or text))) & 0x7F
    slots = ([sig] if first else []) + ch
    while len(slots) % 3: slots.append(3)
    words = [slots[i] | slots[i + 1] << 7 | slots[i + 2] << 14 for i in range(0, len(slots), 3)]
    h = cont << 10 | frag << 11 | num << 13 | 1 << 19
    k = 0
    for w in [h] + words: k += (w & 0xFF) + (w >> 8 & 0xFF) + (w >> 16 & 0x1F)
    return h | ((~k) & 0x3FF), words

def build_frame(pages, cycle, frame, idle=0, errors=None):
    """pages: [(capcode, header, words)] or ('ins', capcode, deliver_frame, slot). Returns the 88 data words."""
    w = [idle] * 88
    n = len(pages); v0 = 1 + n
    w[0] = (0 << 8) | (v0 << 10)                         # BIW: addresses from word 1, vectors at v0
    pos = v0 + n
    for i, p in enumerate(pages):
        if p[0] == 'ins':
            w[1 + i] = p[1] + 0x8000; w[v0 + i] = instr_vector(p[2], p[3]); continue
        cap, hdr, words = p
        w[1 + i] = cap + 0x8000
        w[v0 + i] = vector(5, pos, 1 + len(words))
        w[pos] = hdr
        for j, x in enumerate(words): w[pos + 1 + j] = x
        pos += 1 + len(words)
        assert pos <= 88, "frame full"
    return w

def frame_bits(words, cycle, frame, preamble=0, flips=None, fiw_flips=()):
    """The bits of a frame: dotting, sync, dotting, FIW, sync 2, 88 interleaved code words. flips: {word index: bit
    positions (0-31, in sending order) to invert}, fiw_flips the same for the FIW."""
    bits = [(i & 1) for i in range(preamble)] + [(i & 1) for i in range(32)]
    s = 0x870C << 48 | 0xA6C6AAAA << 16 | (0x870C ^ 0xFFFF)
    bits += [1 - (s >> i & 1) for i in range(63, -1, -1)]    # the sync is sent inverted
    bits += [(i & 1) for i in range(16)]
    fw = word(fiw(cycle, frame))
    for q in fiw_flips: fw[q] ^= 1
    bits += fw
    bits += [(i & 1) for i in range(4)] + [int(b) for b in format(0xED84, '016b')] + [1 - (i & 1) for i in range(4)] + [int(b) for b in format(0x127B, '016b')]
    ws = [word(x) for x in words]
    for i, qs in (flips or {}).items():
        for q in qs: ws[i][q] ^= 1
    for blk in range(11):                                # 8 words interleaved: bit 0 of each, then bit 1 ...
        for b in range(32):
            for c in range(8): bits.append(ws[blk * 8 + c][b])
    return bits

def synth(bits, rng, amp=8000, drift=0.0, phase=0.0, noise=0.0, dc=0, inv=False, lp=None, hp=None, lead=0.6, tail=0.6):
    """8 kHz audio: the bits as +-amp (a 1 is the higher frequency, so positive), optionally inverted, band-limited,
    with a DC offset and Gaussian noise; lead/tail seconds of noise round it."""
    rate = 1600.0 * (1 + drift) / 8000.0
    n = int(len(bits) / rate) + 1
    out = []; lpy = 0.0; hpy = 0.0; hpx = 0.0
    a_lp = None if lp is None else 1 - math.exp(-2 * math.pi * lp / 8000.0)
    a_hp = None if hp is None else math.exp(-2 * math.pi * hp / 8000.0)
    def put(x):
        nonlocal lpy, hpy, hpx
        if a_lp is not None: lpy += a_lp * (x - lpy); x = lpy
        if a_hp is not None: hpy = a_hp * (hpy + x - hpx); hpx = x; x = hpy
        out.append(max(-32768, min(32767, int(x + dc + (rng.gauss(0, noise) if noise else 0)))))
    for _ in range(int(lead * 8000)): put(0)
    t = phase
    for _ in range(n):
        i = int(t)
        if i >= len(bits): break
        b = bits[i] ^ (1 if inv else 0)
        put(amp if b else -amp)
        t += rate
    for _ in range(int(tail * 8000)): put(0)
    return out

# ---- the cases ------------------------------------------------------------------------------------------------
def msg(rng, n):
    a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 .,:-()/"
    return ''.join(rng.choice(a) for _ in range(n)).strip() or 'x'

def single(cap, text, cycle=3, frame=17, num=0, idle=0, errs=0, rng=None):
    h, ws = alpha_words(text, 3, 0, num)
    flips = {i: rng.sample(range(32), errs) for i in range(4 + len(ws))} if errs else None	# errs bit errors in every word used
    return [(frame_bits(build_frame([(cap, h, ws)], cycle, frame, idle), cycle, frame, 120, flips, rng.sample(range(32), errs) if errs else ()), [(cap, text)])]

def fragmented(cap, text, sizes, cycle=3, frame=40, num=5, idle=0):
    out = []; exp = [(cap, text)]; pos = 0
    for i, sz in enumerate(sizes + [None]):		# fragment numbers: 3 (first), then 0, 1, 2, 0, ...
        part = text[pos:] if sz is None else text[pos:pos + sz]; pos += sz or 0
        last = sz is None
        h, ws = alpha_words(part, 3 if i == 0 else (i - 1) % 3, 0 if last else 1, num, text)
        out.append((frame_bits(build_frame([(cap, h, ws)], cycle, frame + i, idle), cycle, frame + i, 120 if i == 0 else 0), exp if last else []))
    return out

def multi(rng, cycle=2, frame=9):
    pages = []; exp = []
    for cap, n in ((1120103, 24), (1523020, 61), (1900999, 100)):
        t = msg(rng, n); h, ws = alpha_words(t, 3, 0, len(pages)); pages.append((cap, h, ws)); exp.append((cap, t))
    return [(frame_bits(build_frame(pages, cycle, frame), cycle, frame, 120), exp)]

def group(rng, cycle=1, frame=20):
    members = [1420033, 1420999, 1421111]; slot = 4; deliver = frame + 2; out = []
    pages = [('ins', m, deliver, slot) for m in members]
    out.append((frame_bits(build_frame(pages, cycle, frame), cycle, frame, 120), []))
    out.append((frame_bits(build_frame([], cycle, frame + 1), cycle, frame + 1), []))
    t = "A2 (DIA: ja) AMBU 17133 G v Voorneweg 3233TM Oostvoorne"
    h, ws = alpha_words(t, 3, 0, 0)
    out.append((frame_bits(build_frame([(2029568 + slot, h, ws)], cycle, deliver), cycle, deliver), [(members[0], t)]))
    return out

def render(frames, rng, name, outdir, minpct=100, **kw):
    """frames: [(bits, expected)] sent back to back (consecutive frames are 3000 bits apart)."""
    bits = []; exp = []
    for b, e in frames: bits += b; exp += e
    pcm = synth(bits, rng, **kw)
    with open(os.path.join(outdir, name + '.raw'), 'wb') as f: f.write(struct.pack('<%dh' % len(pcm), *pcm))
    with open(os.path.join(outdir, name + '.exp'), 'w') as f:
        for cap, t in exp: f.write('%09d|%s\n' % (cap, t))
    return '%s %d\n' % (name, minpct)

def main(outdir):
    os.makedirs(outdir, exist_ok=True)
    rng = random.Random(2000)
    man = []
    long1 = msg(rng, 198)
    man.append(render(single(1120103, "test"), rng, 'clean_short', outdir))
    man.append(render(single(1523020, long1), rng, 'clean_long198', outdir))
    man.append(render(single(1400521, msg(rng, 100), idle=0x1FFFFF), rng, 'idle_ones', outdir))
    man.append(render(fragmented(1400483, msg(rng, 150), [53, 41]), rng, 'frag_3parts', outdir))
    man.append(render(fragmented(1400141, "Test: Proefalarm Ochtend Brandweer Veiligheidsregio Rotterdam Rijnmond.", [60]), rng, 'frag_2parts', outdir))
    man.append(render(multi(rng), rng, 'three_pages', outdir))
    man.append(render(group(rng), rng, 'group_call', outdir))
    man.append(render(single(1523020, long1, errs=1, rng=rng), rng, 'bit_errors_1', outdir))
    man.append(render(single(1523020, long1, errs=2, rng=rng), rng, 'bit_errors_2', outdir))
    man.append(render(single(1523020, long1, errs=3, rng=rng), rng, 'bit_errors_3_info', outdir, minpct=0))
    man.append(render(single(1523020, long1), rng, 'inverted', outdir, inv=True))
    man.append(render(single(1523020, long1), rng, 'dc_pos3000', outdir, dc=3000))
    man.append(render(single(1523020, long1), rng, 'dc_neg6000', outdir, dc=-6000))
    for d in (-0.01, -0.003, 0.003, 0.01):
        man.append(render(single(1523020, long1), rng, 'drift_%+.3f' % d, outdir, drift=d))
    for ph in (0.0, 0.25, 0.5, 0.75, 0.9):
        man.append(render(single(1120103, "phase %.2f" % ph), rng, 'phase_%.2f' % ph, outdir, phase=-ph))
    man.append(render(single(1523020, long1), rng, 'lowpass_1000', outdir, lp=1000))
    man.append(render(single(1523020, long1), rng, 'lowpass_700', outdir, lp=700))
    man.append(render(single(1523020, long1), rng, 'highpass_30', outdir, hp=30))
    man.append(render(single(1523020, long1), rng, 'highpass_100', outdir, hp=100))
    for snr in (4, 3, 2.5, 2, 1.7, 1.5, 1.3):                       # amplitude over noise sigma
        man.append(render(single(1523020, long1), rng, 'noise_snr%g' % snr, outdir, noise=8000.0 / snr, minpct=100 if snr >= 2 else 0))
    man.append(render(single(1523020, long1), rng, 'noise_dc_inv', outdir, noise=8000.0 / 4, dc=2500, inv=True, drift=0.002))
    # back to back frames: 20 random messages, some fragmented, consecutive frames, noise and drift
    fr = []; cyc = 0; frm = 0
    for i in range(20):
        t = msg(rng, rng.choice((10, 40, 80, 120, 180)))
        if len(t) > 90 and rng.random() < 0.5:
            parts = fragmented(1100000 + i * 37, t, [rng.randrange(30, 60)], cyc, frm, num=i)
            fr += parts; frm += len(parts)
        else:
            h, ws = alpha_words(t, 3, 0, i)
            fr.append((frame_bits(build_frame([(1100000 + i * 37, h, ws)], cyc, frm), cyc, frm, 120 if not fr else 0), [(1100000 + i * 37, t)])); frm += 1
    man.append(render(fr, rng, 'stream20', outdir, noise=8000.0 / 5, dc=900, drift=0.001))
    # nothing but noise and a POCSAG-like pattern: no pages at all
    junk = [rng.randrange(2) for _ in range(40000)]
    man.append(render([(junk, [])], rng, 'no_flex_junk', outdir))
    man.append(render([([rng.randrange(2) for _ in range(20000)], [])], rng, 'no_flex_noise', outdir, noise=3000))
    open(os.path.join(outdir, 'cases.txt'), 'w').write(''.join(man))

if __name__ == '__main__':
    main(sys.argv[1])
