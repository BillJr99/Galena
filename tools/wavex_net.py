# SPDX-License-Identifier: GPL-3.0-or-later
# WaveX DM-32 "Cable port = Network" without pppd or a dial-up connection (Windows): this script speaks PPP to the
# radio on the cable (LCP, IPCP, IPv4, a small TCP client) and makes it reachable on this computer:
#   http://127.0.0.1:8073      the page (wavex_page.html): the radio live, the pager's history, the APRS stations on a
#                              map, the SSTV pictures (kept as PNG); kept in wavex-dm32-data in the home folder (--data)
#   http://127.0.0.1:8075      the radio's own page (and /status.json, /key, /tune, /pages.json, /aprs.json, /sstv.json)
#   127.0.0.1:4532             rigctld (Hamlib NET rigctl) for gpredict, WSJT-X, CQRLOG ...
# usage:  python wavex_net.py COM31            (Ctrl+C to stop)
#         python wavex_net.py COM31 --test     (brings the link up, pings, reads /status.json, then stops)
# Needs pyserial. On the radio: Settings > Scan & more > Cable = Network.
import argparse, json, os, queue, random, re, socket, struct, sys, threading, time, zlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse, parse_qs
import serial

RADIO_IP, MY_IP = bytes([10, 73, 0, 1]), bytes([10, 73, 0, 2])
MSS = 536
lock = threading.RLock()


def log(*a):
    print(time.strftime('%H:%M:%S'), *a, flush=True)


def fcs16(data, f=0xFFFF):
    for c in data:
        f ^= c
        for _ in range(8):
            f = (f >> 1) ^ 0x8408 if f & 1 else f >> 1
    return f


def csum(data):
    if len(data) & 1:
        data += b'\0'
    s = sum(struct.unpack('!%dH' % (len(data) // 2), data))
    while s >> 16:
        s = (s & 0xFFFF) + (s >> 16)
    return ~s & 0xFFFF


class Link:
    """PPP over the serial port: framing, LCP, IPCP, IPv4."""

    def __init__(self, port):
        self.s = serial.Serial(port, 115200, timeout=0.05)
        self.wlock = threading.Lock()
        self.cp = {0xC021: dict(id=0, us=False, them=False, t=0.0), 0x8021: dict(id=0, us=False, them=False, t=0.0)}
        self.lcp_up = self.ip_up = False
        self.ident = random.randrange(65536)
        self.conns = {}          # our local TCP port -> Conn
        self.pings = {}
        self.on_udp = None
        self.udp_n = 0
        self.alive = True
        threading.Thread(target=self.reader, daemon=True).start()
        threading.Thread(target=self.ticker, daemon=True).start()

    # ---- framing
    def send(self, proto, payload):
        fr = b'\xff\x03' + struct.pack('!H', proto) + payload
        f = fcs16(fr) ^ 0xFFFF
        fr += bytes([f & 255, f >> 8])
        out = bytearray(b'\x7e')
        for c in fr:
            if c < 0x20 or c in (0x7E, 0x7D):
                out += bytes([0x7D, c ^ 0x20])
            else:
                out.append(c)
        out.append(0x7E)
        with self.wlock:
            self.s.write(out)

    def _stop_on_fault(self, why: str):
        """A daemon thread that raises ends silently: alive, lcp_up and ip_up keep their old values, so /api/status
        keeps saying the link is up. Take down() under the lock (it clears both flags and drops the connections), then
        stop the loops."""
        try:
            with lock:
                self.down(why)
        finally:
            self.alive = False

    def reader(self):
        buf, esc = bytearray(), False
        try:
            while self.alive:
                data = self.s.read(512)
                for c in data:
                    if c == 0x7E:
                        if len(buf) >= 4:
                            self.frame(bytes(buf))
                        buf.clear(); esc = False
                    elif c == 0x7D:
                        esc = True
                    else:
                        if esc:
                            c ^= 0x20; esc = False
                        if len(buf) < 2000:
                            buf.append(c)
        except Exception as e:
            log('link: the radio stopped answering:', e)
            self._stop_on_fault('the cable was lost')

    def frame(self, b):
        if fcs16(b) != 0xF0B8:
            return
        b = b[:-2]
        if b[:2] == b'\xff\x03':
            b = b[2:]
        if b[0] & 1:
            proto, b = b[0], b[1:]
        else:
            proto, b = struct.unpack('!H', b[:2])[0], b[2:]
        with lock:
            if proto in (0xC021, 0x8021):
                self.control(proto, b)
            elif proto == 0x0021 and self.ip_up:
                self.ip_in(b)

    # ---- LCP / IPCP
    def cp_req(self, proto):
        st = self.cp[proto]
        st['id'] = (st['id'] + 1) & 255; st['t'] = time.time()
        opts = b'\x03\x06' + MY_IP if proto == 0x8021 else b''
        self.send(proto, struct.pack('!BBH', 1, st['id'], 4 + len(opts)) + opts)

    def control(self, proto, p):
        if len(p) < 4:
            return
        code, ident, ln = p[0], p[1], struct.unpack('!H', p[2:4])[0]
        data, st = p[4:ln], self.cp[proto]
        if proto == 0x8021 and not self.lcp_up:
            return
        if code == 1:                                    # Configure-Request: the radio's are minimal, accept them
            self.send(proto, struct.pack('!BBH', 2, ident, 4 + len(data)) + data)
            st['them'] = True
            if not st['id']:
                self.cp_req(proto)
        elif code == 2 and ident == st['id']:
            st['us'] = True
        elif code in (3, 4):                             # Nak / Reject
            self.cp_req(proto)
        elif code == 5:                                  # Terminate-Request
            self.send(proto, struct.pack('!BBH', 6, ident, 4))
            self.down('the radio closed the link')
            return
        elif code == 9 and proto == 0xC021:              # Echo-Request
            self.send(proto, struct.pack('!BBH', 10, ident, 4 + len(data)) + b'\0\0\0\0' + data[4:])
        if st['us'] and st['them']:
            if proto == 0xC021 and not self.lcp_up:
                self.lcp_up = True; log('PPP: LCP open'); self.cp_req(0x8021)
            elif proto == 0x8021 and not self.ip_up:
                self.ip_up = True; log('PPP: IP up, the radio is 10.73.0.1')

    def down(self, why):
        if self.lcp_up:
            log('PPP down:', why)
        self.lcp_up = self.ip_up = False
        for st in self.cp.values():
            st.update(id=0, us=False, them=False)
        for c in list(self.conns.values()):
            c.close_local()
        self.conns.clear()

    def ticker(self):
        try:
            while self.alive:
                time.sleep(0.2)
                with lock:
                    for proto in (0xC021, 0x8021):
                        if proto == 0x8021 and not self.lcp_up:
                            break
                        st = self.cp[proto]
                        if not st['us'] and time.time() - st['t'] > 1.0:
                            self.cp_req(proto)
                    for c in list(self.conns.values()):
                        c.tick()
        except Exception as e:
            log('link: the ticker stopped:', e)
            self._stop_on_fault('the timer thread failed')

    # ---- IPv4
    def ip_send(self, proto, payload):
        self.ident = (self.ident + 1) & 0xFFFF
        h = struct.pack('!BBHHHBBH4s4s', 0x45, 0, 20 + len(payload), self.ident, 0, 64, proto, 0, MY_IP, RADIO_IP)
        h = h[:10] + struct.pack('!H', csum(h)) + h[12:]
        self.send(0x0021, h + payload)

    def ip_in(self, p):
        if len(p) < 20 or p[0] >> 4 != 4:
            return
        hl, tl = (p[0] & 15) * 4, struct.unpack('!H', p[2:4])[0]
        d = p[hl:tl]
        if p[9] == 1 and len(d) >= 8 and d[0] == 0:      # echo reply
            seq = struct.unpack('!H', d[6:8])[0]
            if seq in self.pings:
                self.pings[seq] = time.time() - self.pings[seq]
        elif p[9] == 6 and len(d) >= 20:
            sport, dport = struct.unpack('!HH', d[:4])
            c = self.conns.get(dport)
            if c and c.rport == sport:
                c.seg_in(d)
        elif p[9] == 17 and len(d) >= 12:                # SSTV rows, audio, status (port 8074)
            self.udp_n += 1
            if os.environ.get('WAVEX_DEBUG'):
                log('UDP', len(d), 'bytes to port', struct.unpack('!H', d[2:4])[0], d[8:14].hex())
            if struct.unpack('!H', d[2:4])[0] == 8074 and self.on_udp:
                self.on_udp(d[8:])
        elif os.environ.get('WAVEX_DEBUG'):
            log('IP proto', p[9], len(d), 'bytes')

    def ping(self, seq):
        icmp = struct.pack('!BBHHH', 8, 0, 0, 0x5758, seq) + b'WaveX-ping'
        icmp = icmp[:2] + struct.pack('!H', csum(icmp)) + icmp[4:]
        self.pings[seq] = time.time()
        self.ip_send(1, icmp)

    def tcp_send(self, lport, rport, seq, ack, flags, data=b'', mss=False):
        opt = struct.pack('!BBH', 2, 4, MSS) if mss else b''
        hl = 20 + len(opt)
        # a small window: the radio sends by polling, and a short segment keeps its main loop free for the receive
        # audio (SSTV, POCSAG and APRS decode while the page is open)
        h = struct.pack('!HHIIBBHHH', lport, rport, seq, ack, (hl // 4) << 4, flags, 256, 0, 0) + opt
        ph = MY_IP + RADIO_IP + struct.pack('!BBH', 0, 6, hl + len(data))
        c = csum(ph + h + data)
        self.ip_send(6, h[:16] + struct.pack('!H', c) + h[18:] + data)


class Conn:
    """One TCP connection to the radio, for one local socket. Stop-and-wait on our side (the requests are small)."""

    def __init__(self, link, sock, rport):
        self.link, self.sock, self.rport = link, sock, rport
        self.lport = random.randrange(40000, 60000)
        while self.lport in link.conns:
            self.lport = random.randrange(40000, 60000)
        self.iss = random.randrange(1 << 32)
        self.snd_una, self.snd_nxt, self.rcv_nxt = self.iss, (self.iss + 1) & 0xFFFFFFFF, 0
        self.state, self.pending, self.inflight, self.rwin = 'SYN', bytearray(), b'', 256
        self.local_eof, self.fin_sent, self.peer_fin, self.t, self.tries = False, False, False, time.time(), 0
        self.http = rport == 80
        self.hbuf = bytearray()
        link.conns[self.lport] = self
        link.tcp_send(self.lport, rport, self.iss, 0, 0x02, mss=True)
        threading.Thread(target=self.local_reader, daemon=True).start()

    def local_reader(self):
        try:
            while True:
                d = self.sock.recv(4096)
                with lock:
                    if not d:
                        self.local_eof = True; self.output(); return
                    if self.http:                        # the radio keeps 256 bytes of a request: send it a short one
                        if self.hbuf is None:
                            continue
                        self.hbuf += d
                        if b'\r\n\r\n' not in self.hbuf:
                            continue
                        line = bytes(self.hbuf).split(b'\r\n', 1)[0].split(b' ')
                        path = line[1] if len(line) > 1 else b'/'
                        d, self.hbuf = b'GET ' + path + b' HTTP/1.0\r\nHost: 10.73.0.1\r\n\r\n', None
                    self.pending += d
                    self.output()
        except OSError:
            with lock:
                self.abort()

    def output(self):
        if self.state != 'OPEN' or self.inflight:
            return
        if self.pending:
            n = max(1, min(MSS, self.rwin, len(self.pending)))
            self.inflight = bytes(self.pending[:n]); del self.pending[:n]
            self.xmit()
        elif self.local_eof and not self.fin_sent:
            self.fin_sent = True; self.inflight = b''
            self.link.tcp_send(self.lport, self.rport, self.snd_nxt, self.rcv_nxt, 0x11)
            self.snd_nxt = (self.snd_nxt + 1) & 0xFFFFFFFF; self.t = time.time()

    def xmit(self):
        self.t = time.time()
        self.link.tcp_send(self.lport, self.rport, self.snd_una, self.rcv_nxt, 0x18, self.inflight)
        self.snd_nxt = (self.snd_una + len(self.inflight)) & 0xFFFFFFFF

    def seg_in(self, d):
        seq, ack = struct.unpack('!II', d[4:12])
        fl, win, off = d[13], struct.unpack('!H', d[14:16])[0], (d[12] >> 4) * 4
        data = d[off:]
        if fl & 0x04:                                    # reset: no room on the radio, or closed
            self.abort(); return
        self.rwin = win
        if self.state == 'SYN':
            if fl & 0x12 == 0x12 and ack == (self.iss + 1) & 0xFFFFFFFF:
                self.state, self.rcv_nxt, self.snd_una, self.tries = 'OPEN', (seq + 1) & 0xFFFFFFFF, ack, 0
                self.link.tcp_send(self.lport, self.rport, self.snd_nxt, self.rcv_nxt, 0x10)
                self.output()
            return
        if fl & 0x10 and ((ack - self.snd_una) & 0xFFFFFFFF) and ((self.snd_nxt - ack) & 0xFFFFFFFF) < (1 << 31):
            self.snd_una, self.tries = ack, 0
            if ack == self.snd_nxt:
                self.inflight = b''
        if data and seq == self.rcv_nxt:
            try:
                self.sock.sendall(data)
            except OSError:
                pass
            self.rcv_nxt = (self.rcv_nxt + len(data)) & 0xFFFFFFFF
        if fl & 0x01 and (seq + len(data)) & 0xFFFFFFFF == self.rcv_nxt and not self.peer_fin:
            self.peer_fin = True; self.rcv_nxt = (self.rcv_nxt + 1) & 0xFFFFFFFF
            try:
                self.sock.shutdown(socket.SHUT_WR)
            except OSError:
                pass
            if self.http:                                 # HTTP/1.0: the answer is complete, close our side too
                self.local_eof = True
        if data or fl & 0x01:
            self.link.tcp_send(self.lport, self.rport, self.snd_nxt, self.rcv_nxt, 0x10)
        self.output()
        if self.fin_sent and self.peer_fin and self.snd_una == self.snd_nxt:
            self.finish()

    def tick(self):
        if time.time() - self.t < 1.0:
            return
        if self.state == 'SYN' or self.inflight or (self.fin_sent and self.snd_una != self.snd_nxt):
            self.tries += 1
            if self.tries > 8:
                self.abort(); return
            if self.state == 'SYN':
                self.t = time.time(); self.link.tcp_send(self.lport, self.rport, self.iss, 0, 0x02, mss=True)
            elif self.inflight:
                self.xmit()
            else:
                self.t = time.time(); self.link.tcp_send(self.lport, self.rport, (self.snd_nxt - 1) & 0xFFFFFFFF, self.rcv_nxt, 0x11)
        elif self.state == 'OPEN' and self.pending and self.rwin == 0:
            self.t = time.time(); self.output()

    def close_local(self):
        try:
            self.sock.close()
        except OSError:
            pass

    def abort(self):
        self.close_local(); self.link.conns.pop(self.lport, None)

    def finish(self):
        self.close_local(); self.link.conns.pop(self.lport, None)


def serve(link, lport, rport):
    srv = socket.socket(); srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(('127.0.0.1', lport)); srv.listen(8)
    log('listening on 127.0.0.1:%d -> radio port %d' % (lport, rport))
    while True:
        s, _ = srv.accept()
        with lock:
            if not link.ip_up:
                s.close(); continue
            Conn(link, s, rport)


# ---- the page's data: polled from the radio (through the proxy on --radio-http), kept in the data folder ----
HERE = os.path.dirname(os.path.abspath(__file__))
radio_lock = threading.Lock()                            # one request to the radio at a time (it has 3 connections)


def radio_get(port, path, timeout=10):
    """GET path from the radio through the local proxy; the JSON answer, or None."""
    with radio_lock:
        try:
            c = socket.create_connection(('127.0.0.1', port), timeout=timeout)
            c.sendall(b'GET ' + path.encode() + b' HTTP/1.0\r\n\r\n')
            out = b''
            while True:
                d = c.recv(4096)
                if not d:
                    break
                out += d
            c.close()
            body = out.split(b'\r\n\r\n', 1)[1] if b'\r\n\r\n' in out else b''
            return json.loads(body.decode('latin-1')) if body else None
        except (OSError, ValueError, IndexError):
            return None


def png(w, h, rgb):
    def chunk(t, d):
        return struct.pack('!I', len(d)) + t + d + struct.pack('!I', zlib.crc32(t + d) & 0xFFFFFFFF)
    raw = b''.join(b'\0' + bytes(rgb[y * w * 3:(y + 1) * w * 3]) for y in range(h))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('!IIBBBBB', w, h, 8, 2, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b''))


class Store:
    """The pager's pages and the APRS stations, kept across runs (JSON files in the data folder)."""

    def __init__(self, folder):
        self.folder = folder
        self.lock = threading.Lock()
        self.pages = self.load('pocsag.json', [])
        self.stations = self.load('aprs.json', {})
        self.keys = set(self.page_key(p) for p in self.pages)
        self.status, self.status_t, self.sstv = {}, 0.0, {}

    def load(self, name, empty):
        try:
            with open(os.path.join(self.folder, name), encoding='utf-8') as f:
                return json.load(f)
        except (OSError, ValueError):
            return empty

    def save(self, name, data):
        tmp = os.path.join(self.folder, name + '.tmp')
        with open(tmp, 'w', encoding='utf-8') as f:
            json.dump(data, f, ensure_ascii=False)
        os.replace(tmp, os.path.join(self.folder, name))

    @staticmethod
    def page_key(p):
        return '%s|%s|%s|%s|%s' % (p.get('r'), p.get('f'), p.get('h'), p.get('m'), p.get('t'))

    def add_pages(self, newest_first):
        """The radio's pages, newest first; returns how many were new (they stop at the first one already kept)."""
        new = []
        for p in newest_first:
            k = self.page_key(p)
            if k in self.keys:
                break
            new.append(p)
        if not new:
            return 0
        now = time.strftime('%Y-%m-%d %H:%M:%S')
        with self.lock:
            for p in reversed(new):
                p['ts'] = now
                self.keys.add(self.page_key(p)); self.pages.append(p)
            self.save('pocsag.json', self.pages)
        log('POCSAG: %d new page(s)' % len(new))
        return len(new)

    def add_stations(self, lst):
        now, changed = time.strftime('%Y-%m-%d %H:%M:%S'), False
        with self.lock:
            for s in lst:
                c = s.get('c') or '?'
                old = self.stations.get(c)
                if old and old.get('k') == s.get('k') and old.get('la') == s.get('la') and old.get('lo') == s.get('lo'):
                    continue
                st = old or {'first': now, 'track': []}
                st.update({k: v for k, v in s.items()}); st['last'] = now
                if 'la' in s and (not st['track'] or st['track'][-1][:2] != [s['la'], s['lo']]):
                    st['track'].append([s['la'], s['lo'], now]); del st['track'][:-200]
                self.stations[c] = st; changed = True
            if changed:
                self.save('aprs.json', self.stations)

    def clear(self, what):
        with self.lock:
            if what == 'pages':
                self.pages, self.keys = [], set(); self.save('pocsag.json', self.pages)
            elif what == 'aprs':
                self.stations = {}; self.save('aprs.json', self.stations)


W, H = 220, 176                                          # the picture as the radio sends it (its screen's size)


class Sstv:
    """The SSTV rows the radio sends while it decodes (UDP 8074) put back together; each picture saved as a PNG."""

    def __init__(self, folder):
        self.folder = folder
        self.lock = threading.Lock()
        self.cur = None
        self.ver = 0

    def start(self, mode):
        self.cur = dict(img=bytearray(W * H * 3), got=[False] * H, mode=mode or '', t=time.time(), last=time.time(),
                        ts=time.strftime('%Y%m%d_%H%M%S'), y=-1, rows=0)

    def feed(self, d):
        if len(d) < 4 or d[0] != ord('S'):
            return
        y0, y1, x0, i = d[1], d[2], d[3], 4
        mode = ''
        if x0 == 0:
            mode = d[4:16].split(b'\0', 1)[0].decode('latin-1'); i = 16
        px = d[i:]
        with self.lock:
            c = self.cur
            if c is None or (x0 == 0 and y0 + 4 < c['y']) or (x0 == 0 and mode and c['mode'] and mode != c['mode']):
                self.finish()
                self.start(mode)
                c = self.cur
            if mode:
                c['mode'] = mode
            c['last'] = time.time()
            c['y'] = max(c['y'], y0)
            for y in range(y0, min(y1, H)):
                o = (y * W + x0) * 3
                for j in range(0, len(px) - 1, 2):
                    if x0 + j // 2 >= W:
                        break
                    v = px[j] << 8 | px[j + 1]
                    r, g, b = v >> 11, (v >> 5) & 63, v & 31
                    c['img'][o:o + 3] = bytes(((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2))); o += 3
                if x0 + len(px) // 2 >= W and not c['got'][y]:
                    c['got'][y] = True; c['rows'] += 1
            self.ver += 1
            if y1 >= H and x0 + len(px) // 2 >= W:          # the last row: the picture is whole
                self.finish()

    def filled(self, c):
        img, got = bytearray(c['img']), c['got']
        prev = None
        for y in range(H):                               # rows that never came: the one above again
            if got[y]:
                prev = y
            elif prev is not None:
                img[y * W * 3:(y + 1) * W * 3] = img[prev * W * 3:(prev + 1) * W * 3]
        return img

    def finish(self):
        c, self.cur = self.cur, None
        if not c or c['rows'] < 20:                      # a start on noise: not kept
            return
        name = 'sstv_%s_%s.png' % (c['ts'], re.sub(r'[^A-Za-z0-9]+', '', c['mode']) or 'SSTV')
        with open(os.path.join(self.folder, name), 'wb') as f:
            f.write(png(W, H, self.filled(c)))
        self.ver += 1
        log('SSTV: picture saved', name)

    def tick(self):
        with self.lock:
            if self.cur and time.time() - self.cur['last'] > 20:   # nothing for 20 s: that picture is over
                self.finish(); self.ver += 1

    def live_png(self):
        with self.lock:
            if not self.cur:
                return None
            return png(W, H, self.filled(self.cur))

    def info(self):
        with self.lock:
            c = self.cur
            live = dict(active=True, mode=c['mode'], rows=c['rows'], y=c['y']) if c else dict(active=False)
        files = sorted((f for f in os.listdir(self.folder) if f.endswith('.png')), reverse=True)
        return dict(ver=self.ver, live=live, images=files[:60], total=len(files))


IMA_IDX = [-1, -1, -1, -1, 2, 4, 6, 8] * 2
IMA_STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107,
            118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
            1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
            6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
            32767]
MODES = ['FM', 'DMR', 'P25', 'NXDN', 'NXDN96', 'dPMR', 'YSF', 'M17', 'D-STAR', 'SSB']


class Audio:
    """The radio's FM receive audio (IMA ADPCM in UDP 8074, 'A' packets) to the page's listeners as 16-bit PCM, 8 kHz;
    and the short status ('T') the radio sends every second meanwhile (the page isn't asking it anything then)."""

    def __init__(self, store):
        self.store, self.lock, self.listeners = store, threading.Lock(), []
        self.hp_x = self.hp_y = 0.0
        self.last_t = 0.0                                # the last status packet
        self.packets = 0

    def feed(self, d):
        if d[:1] == b'T' and len(d) >= 19:
            hz, rx, tx, lv, sq, dbm, mv, bat, mode, src = struct.unpack('!IBBBBhHBBI', d[1:19])
            st = dict(self.store.status)
            st.update(hz=hz, tx_hz=hz, rx=rx, tx=tx, level=lv, sq=sq, dbm=dbm, bat_mv=mv, bat=bat, src=src,
                      mode='AM' if mode == 255 else MODES[mode] if mode < len(MODES) else 'FM')
            if not src:
                st['call'] = ''
            self.store.status, self.store.status_t, self.last_t = st, time.time(), time.time()
            return
        if d[:1] != b'A' or len(d) < 7:
            return
        self.packets += 1
        pred, idx = struct.unpack('!h', d[3:5])[0], min(d[5], 88)
        out = bytearray()
        hx, hy = self.hp_x, self.hp_y
        for b in d[6:]:
            for code in (b & 15, b >> 4):
                step = IMA_STEP[idx]
                dq = step >> 3
                if code & 4: dq += step
                if code & 2: dq += step >> 1
                if code & 1: dq += step >> 2
                pred = max(-32768, min(32767, pred - dq if code & 8 else pred + dq))
                idx = max(0, min(88, idx + IMA_IDX[code]))
                hy = pred - hx + 0.995 * hy; hx = pred           # the DC away
                out += struct.pack('<h', int(max(-32768, min(32767, hy))))
        self.hp_x, self.hp_y = hx, hy
        with self.lock:
            for q in self.listeners:
                if q.qsize() < 50:
                    q.put(bytes(out))

    def listen(self):
        q = queue.Queue()
        with self.lock:
            self.listeners.append(q)
        return q

    def leave(self, q):
        with self.lock:
            if q in self.listeners:
                self.listeners.remove(q)

    def streaming(self):
        return bool(self.listeners) and time.time() - self.last_t < 3


def audio_keeper(link, port, audio):
    """While someone listens on the page: ask the radio for its audio again every 30 s (it stops after 45 s)."""
    on, asked = False, 0.0
    while link.alive:
        time.sleep(0.5)
        want = bool(audio.listeners) and link.ip_up
        if want and (not on or time.time() - asked > 30):
            r = radio_get(port, '/audio?on=1')
            if r:
                if not on:
                    log('audio: on')
                on, asked = True, time.time()
        elif not want and on:
            radio_get(port, '/audio?on=0'); on = False; log('audio: off')


def poller(link, port, store, sstv, audio=None):
    t_pages = t_aprs = t_sstv = 0.0
    while link.alive:
        time.sleep(0.5)
        sstv.tick()
        if not link.ip_up:
            continue
        now = time.time()
        # a picture coming in: nothing asked of the radio at all. Its cable's RX line is its PTT line, so it waits for
        # a quiet line before sending, and while it waits it misses receive audio (the picture slips)
        if audio is not None and audio.streaming():      # listening: the radio sends its status itself
            continue
        if sstv.cur is not None and now - sstv.cur['last'] < 4:
            store.sstv = dict(store.sstv, busy=1, mode=sstv.cur['mode'], pct=sstv.cur['y'] * 100 // H)
            continue
        busy = bool(store.sstv.get('busy'))
        if now - store.status_t >= (3.0 if busy else 1.5):
            s = radio_get(port, '/status.json')
            if s:
                store.status, store.status_t = s, now
        if now - t_sstv >= 3:
            t_sstv = now
            s = radio_get(port, '/sstv.json')
            if s is not None:
                store.sstv = s
        if busy:                                         # a picture coming in: only what it needs
            continue
        if now - t_pages >= 4:
            t_pages = now
            got, i = [], 0
            while True:
                r = radio_get(port, '/pages.json?i=%d' % i)
                if not r:
                    break
                store.syncs = r.get('syncs', 0)
                k = len(r.get('p', []))                  # 1 to 4: the radio sends fewer when the texts are long (FLEX)
                got += r.get('p', [])
                if k == 0 or i + k >= r.get('n', 0) or store.page_key(got[-1]) in store.keys:
                    break
                i += k
            if got:
                store.add_pages(got)
        if now - t_aprs >= 10:
            t_aprs = now
            got, i = [], 0
            while True:
                r = radio_get(port, '/aprs.json?i=%d' % i)
                if not r:
                    break
                got += r.get('p', [])
                i += 4
                if i >= r.get('n', 0):
                    break
            if got:
                store.add_stations(got)


def web(a, link, store, sstv, audio):
    page_file = os.path.join(HERE, 'wavex_page.html')

    class H(BaseHTTPRequestHandler):
        def log_message(self, *x):
            pass

        def send(self, code, body, ctype='application/json; charset=utf-8', extra=None):
            if isinstance(body, (dict, list)):
                body = json.dumps(body, ensure_ascii=False).encode('utf-8')
            elif isinstance(body, str):
                body = body.encode('utf-8')
            self.send_response(code)
            self.send_header('Content-Type', ctype); self.send_header('Content-Length', str(len(body)))
            self.send_header('Cache-Control', 'no-store')
            for k, v in (extra or {}).items():
                self.send_header(k, v)
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            u = urlparse(self.path); q = {k: v[0] for k, v in parse_qs(u.query).items()}
            p = u.path
            if p in ('/', '/index.html'):
                try:
                    with open(page_file, encoding='utf-8') as f:
                        return self.send(200, f.read(), 'text/html; charset=utf-8')
                except OSError:
                    return self.send(500, 'wavex_page.html missing', 'text/plain')
            if p == '/api/status':
                s = dict(store.status); s['link'] = link.ip_up; s['age'] = round(time.time() - store.status_t, 1)
                s['sstv'] = store.sstv; s['syncs'] = getattr(store, 'syncs', 0); s['udp'] = link.udp_n; s['audio'] = audio.packets; s['listen'] = audio.streaming()
                return self.send(200, s)
            if p == '/api/pages':
                return self.send(200, store.pages)
            if p == '/api/aprs':
                return self.send(200, list(store.stations.values()))
            if p == '/api/sstv':
                return self.send(200, sstv.info())
            if p == '/api/key' and 'k' in q:
                return self.send(200, radio_get(a.radio_http, '/key?k=%d' % int(q['k'])) or {'ok': 0})
            if p == '/api/tune' and 'mhz' in q:
                m = re.sub(r'[^0-9.]', '', q['mhz'])
                return self.send(200, radio_get(a.radio_http, '/tune?mhz=' + m) or {'ok': 0})
            if p == '/api/clear' and q.get('what') in ('pages', 'aprs'):
                store.clear(q['what']); return self.send(200, {'ok': 1})
            if p == '/api/audio':                       # raw 16-bit PCM, 8 kHz, mono, for as long as the page reads
                self.send_response(200)
                self.send_header('Content-Type', 'application/octet-stream'); self.send_header('Cache-Control', 'no-store')
                self.end_headers()
                q = audio.listen()
                try:
                    while True:
                        try:
                            self.wfile.write(q.get(timeout=2)); self.wfile.flush()
                        except queue.Empty:
                            pass
                except OSError:
                    pass
                finally:
                    audio.leave(q)
                return
            if p == '/sstv/live.png':
                b = sstv.live_png()
                return self.send(200, b, 'image/png') if b else self.send(404, {'error': 'no picture'})
            m = re.fullmatch(r'/sstv/(sstv_[A-Za-z0-9_]+\.png)', p)
            if m:
                try:
                    with open(os.path.join(sstv.folder, m.group(1)), 'rb') as f:
                        b = f.read()
                except OSError:
                    return self.send(404, {'error': 'not found'})
                extra = {'Content-Disposition': 'attachment; filename="%s"' % m.group(1)} if 'dl' in q else None
                return self.send(200, b, 'image/png', extra)
            if p == '/radio':
                return self.send(302, '', 'text/plain', {'Location': 'http://127.0.0.1:%d/' % a.radio_http})
            self.send(404, {'error': 'not found'})

    srv = ThreadingHTTPServer(('127.0.0.1', a.http), H)
    srv.daemon_threads = True
    srv.serve_forever()




def wait_up(link, secs):
    end = time.time() + secs
    while time.time() < end and not link.ip_up:
        time.sleep(0.1)
    return link.ip_up


def main():
    ap = argparse.ArgumentParser(description='WaveX DM-32 network on the cable, for Windows')
    ap.add_argument('port'); ap.add_argument('--http', type=int, default=8073); ap.add_argument('--rig', type=int, default=4532)
    ap.add_argument('--radio-http', type=int, default=8075, help="the radio's own page and JSON")
    ap.add_argument('--data', default=os.path.join(os.path.expanduser('~'), 'wavex-dm32-data'),
                    help='the history and the SSTV pictures')
    ap.add_argument('--test', action='store_true')
    a = ap.parse_args()
    link = Link(a.port)
    log('waiting for the radio on', a.port, '(Settings > Scan & more > Cable = Network)')
    if a.test:
        if not wait_up(link, 15):
            log('no PPP answer: is Cable set to Network on the radio?'); sys.exit(1)
        with lock:
            link.ping(1)
        time.sleep(1.5)
        r = link.pings.get(1)
        log('ping 10.73.0.1:', '%.0f ms' % (r * 1000) if r is not None and r < 100 else 'no answer')
        threading.Thread(target=serve, args=(link, a.radio_http, 80), daemon=True).start()
        time.sleep(0.3)
        for path in ('/status.json', '/pages.json', '/aprs.json', '/sstv.json'):
            log('GET', path, '->', radio_get(a.radio_http, path))
        return
    os.makedirs(os.path.join(a.data, 'sstv'), exist_ok=True)
    store, sstv = Store(a.data), Sstv(os.path.join(a.data, 'sstv'))
    audio = Audio(store)
    link.on_udp = lambda d: (audio.feed if d[:1] in (b'A', b'T') else sstv.feed)(d)
    threading.Thread(target=serve, args=(link, a.radio_http, 80), daemon=True).start()
    threading.Thread(target=serve, args=(link, a.rig, 4532), daemon=True).start()
    threading.Thread(target=web, args=(a, link, store, sstv, audio), daemon=True).start()
    threading.Thread(target=poller, args=(link, a.radio_http, store, sstv, audio), daemon=True).start()
    threading.Thread(target=audio_keeper, args=(link, a.radio_http, audio), daemon=True).start()
    log('the page: http://127.0.0.1:%d   (history and pictures in %s)' % (a.http, a.data))
    was = None
    try:
        while True:
            time.sleep(0.5)
            if link.ip_up != was:
                was = link.ip_up
                if was:
                    log('ready: open http://127.0.0.1:%d   (rigctld: 127.0.0.1:%d)' % (a.http, a.rig))
    except KeyboardInterrupt:
        link.alive = False


if __name__ == '__main__':
    main()
