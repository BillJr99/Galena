// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: a tiny IP host on the cable. PPP (RFC 1661/1662: HDLC-like framing, FCS-16, LCP, IPCP RFC 1332),
// IPv4 with ICMP echo, and a small TCP (passive opens only, a few connections, go-back-N retransmits) that serves
// the status page (port 80) and rigctld (port 4532). Everything runs in the main loop (port_poll).
#include <string.h>
#include "net.h"
#include "version.h"
#include "ui.h"
#include "radio.h"
#include "rf.h"
#include "gps.h"
#include "iddb.h"
#include "pocsag.h"
#include "flex.h"
#include "aprs.h"
#include "sstv.h"
#include "port.h"

#define MY_IP   0x0A490001u		// 10.73.0.1
#define PEER_IP 0x0A490002u		// 10.73.0.2
#define MSS 536
static int ncmp(const char *a, const char *b, int n) { for (int i = 0; i < n; i++) { if (a[i] != b[i]) return 1; if (!a[i]) return 0; } return 0; }
static const char *sstr(const char *h, const char *n) { int l = 0; while (n[l]) l++; for (; *h; h++) if (!ncmp(h, n, l)) return h; return 0; }

static uint32_t hits, clock_ms, heard_ms;
uint32_t net_hits(void) { return hits; }

// ---- PPP framing ----
static uint16_t fcs16(uint16_t f, uint8_t c) { f ^= c; for (int i = 0; i < 8; i++) f = (f & 1) ? (uint16_t)((f >> 1) ^ 0x8408) : (uint16_t)(f >> 1); return f; }
static uint8_t ob[1300]; static int on, oerr; static uint16_t ofcs;
static void o_byte(uint8_t c)
{
	if (oerr) return;
	if (on > (int)sizeof ob - 2) { oerr = 1; return; }		// no room for the escaped pair: drop the frame
	ofcs = fcs16(ofcs, c); if (c == 0x7E || c == 0x7D || c < 0x20) { ob[on++] = 0x7D; c ^= 0x20; } ob[on++] = c;
}
static void o_bytes(const uint8_t *p, int n) { while (n-- > 0) o_byte(*p++); }
static void o_begin(uint16_t proto) { on = 0; oerr = 0; ofcs = 0xFFFF; ob[on++] = 0x7E; o_byte(0xFF); o_byte(0x03); o_byte((uint8_t)(proto >> 8)); o_byte((uint8_t)proto); }
static void o_end(void) { uint16_t f = (uint16_t)~ofcs; o_byte((uint8_t)f); o_byte((uint8_t)(f >> 8)); if (!oerr && on < (int)sizeof ob) ob[on++] = 0x7E; if (!oerr) net_out(ob, on); }

// ---- LCP and IPCP ----
enum { LCP, IPCP };
static struct { uint8_t acked_us, acked_them, id, sent; uint16_t t; } cp[2];	// t: ms since our Configure-Request
static uint8_t lcp_open, ip_open;
int net_up(void) { return ip_open; }
static void cp_send(int w, uint8_t code, uint8_t id, const uint8_t *d, int n)
{
	uint8_t h[4] = { code, id, (uint8_t)((n + 4) >> 8), (uint8_t)(n + 4) };
	o_begin(w == LCP ? 0xC021 : 0x8021); o_bytes(h, 4); o_bytes(d, n); o_end();
}
static void cp_req(int w)
{
	static const uint8_t ip[6] = { 3, 6, 10, 73, 0, 1 };
	cp[w].id++; cp[w].t = 0; cp[w].sent = 1;
	cp_send(w, 1, cp[w].id, w == IPCP ? ip : 0, w == IPCP ? 6 : 0);	// LCP: no options (MRU 1500, ACCM all, no magic)
}
static void cp_reset(int w) { cp[w].acked_us = cp[w].acked_them = cp[w].sent = 0; cp[w].t = 0; if (w == LCP) lcp_open = 0; ip_open = 0; }
void net_reset(void) { cp_reset(LCP); cp_reset(IPCP); heard_ms = 0; }
static void tcp_drop_all(void);
static void cp_opened(int w)
{
	if (w == LCP && !lcp_open) { lcp_open = 1; cp_reset(IPCP); cp_req(IPCP); }
	if (w == IPCP && !ip_open) { ip_open = 1; tcp_drop_all(); }
}
static void cp_in(int w, const uint8_t *p, int n)
{
	if (n < 4) return;
	int len = p[2] << 8 | p[3];
	if (len < 4 || len > n) return;
	uint8_t code = p[0], id = p[1]; const uint8_t *d = p + 4; int dn = len - 4;
	if (w == IPCP && !lcp_open) return;
	switch (code) {
	case 1: {					// Configure-Request
		static uint8_t rej[64], nak[16]; int rn = 0, nn = 0;
		for (int i = 0; i + 2 <= dn;) {
			int t = d[i], l = d[i + 1];
			if (l < 2 || i + l > dn) return;
			int ok = w == LCP ? (t == 1 || t == 2 || t == 5 || t == 7 || t == 8) : t == 3 && l == 6;
			if (!ok) { if (rn + l <= (int)sizeof rej) { memcpy(rej + rn, d + i, (size_t)l); rn += l; } }
			else if (w == IPCP) {
				uint32_t a = (uint32_t)d[i + 2] << 24 | (uint32_t)d[i + 3] << 16 | (uint32_t)d[i + 4] << 8 | d[i + 5];
				if (a != PEER_IP) { static const uint8_t give[6] = { 3, 6, 10, 73, 0, 2 }; memcpy(nak + nn, give, 6); nn = 6; }
			}
			i += l;
		}
		if (w == LCP && lcp_open) { cp_reset(LCP); cp_reset(IPCP); }	// the peer starts over
		if (w == IPCP && ip_open) cp_reset(IPCP);
		if (rn) { cp_send(w, 4, id, rej, rn); return; }
		if (nn) { cp_send(w, 3, id, nak, nn); return; }
		if (w == IPCP && !dn) { static const uint8_t give[6] = { 3, 6, 10, 73, 0, 2 }; cp_send(w, 3, id, give, 6); return; }	// tell it its address
		cp_send(w, 2, id, d, dn);
		cp[w].acked_them = 1;
		if (!cp[w].sent) cp_req(w);
		break;
	}
	case 2: if (id == cp[w].id) cp[w].acked_us = 1; break;		// Configure-Ack
	case 3: case 4: cp_req(w); break;				// Nak / Reject: ours is minimal, ask again
	case 5: cp_send(w, 6, id, 0, 0); cp_reset(w); if (w == LCP) cp_reset(IPCP); return;	// Terminate-Request
	case 9: if (w == LCP && lcp_open && dn >= 4) { static uint8_t e[64]; int m = dn > 64 ? 64 : dn; memcpy(e, d, (size_t)m); memset(e, 0, 4); cp_send(LCP, 10, id, e, m); } return;	// Echo
	default: return;
	}
	if (cp[w].acked_us && cp[w].acked_them) cp_opened(w);
}

// ---- IPv4 ----
static uint32_t sum16(uint32_t s, const uint8_t *p, int n) { for (int i = 0; i + 1 < n; i += 2) s += (uint32_t)(p[i] << 8 | p[i + 1]); if (n & 1) s += (uint32_t)p[n - 1] << 8; return s; }
static uint16_t fold(uint32_t s) { while (s >> 16) s = (s & 0xFFFF) + (s >> 16); return (uint16_t)~s; }
static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void put32(uint8_t *p, uint32_t v) { put16(p, v >> 16); put16(p + 2, v); }
static uint32_t get16(const uint8_t *p) { return (uint32_t)(p[0] << 8 | p[1]); }
static uint32_t get32(const uint8_t *p) { return get16(p) << 16 | get16(p + 2); }
static void ip_send(uint8_t proto, const uint8_t *h, int hn, const uint8_t *d, int dn)	// h: the transport header (checksum done)
{
	static uint16_t ident;
	uint8_t ip[20] = { 0x45, 0 };
	put16(ip + 2, (uint32_t)(20 + hn + dn)); put16(ip + 4, ++ident); ip[8] = 64; ip[9] = proto;
	put32(ip + 12, MY_IP); put32(ip + 16, PEER_IP);
	put16(ip + 10, fold(sum16(0, ip, 20)));
	o_begin(0x0021); o_bytes(ip, 20); o_bytes(h, hn); o_bytes(d, dn); o_end();
}

// ---- TCP ----
#define NCONN 3
#define DYN 768
typedef struct {
	uint8_t st, fin_want, fin_sent, peer_fin;	// st: 0 free, 1 SYN received, 2 open
	uint16_t lport, rport, rwin, rtx_ms, tries;
	uint32_t iss, una, nxt, rcv;
	uint8_t in[256]; int in_n;
	uint8_t dyn[DYN]; int dyn_n; const char *body; int body_n; int acked;	// what to send: dyn then body; acked: bytes acked
} tcb_t;
static tcb_t tc[NCONN];
static void tcp_drop_all(void) { memset(tc, 0, sizeof tc); }
static void seg(tcb_t *c, uint32_t seq, uint8_t flags, const uint8_t *d, int n, int mss)
{
	uint8_t h[24]; int hn = mss ? 24 : 20;
	put16(h, c->lport); put16(h + 2, c->rport); put32(h + 4, seq); put32(h + 8, (flags & 0x10) ? c->rcv : 0);
	h[12] = (uint8_t)((hn / 4) << 4); h[13] = flags; put16(h + 14, sizeof c->in - (uint32_t)c->in_n); put16(h + 16, 0); put16(h + 18, 0);
	if (mss) { h[20] = 2; h[21] = 4; put16(h + 22, MSS); }
	uint8_t ph[12]; put32(ph, MY_IP); put32(ph + 4, PEER_IP); ph[8] = 0; ph[9] = 6; put16(ph + 10, (uint32_t)(hn + n));
	uint32_t s = sum16(0, ph, 12); s = sum16(s, h, hn);
	s = sum16(s, d, n);
	put16(h + 16, fold(s));
	ip_send(6, h, hn, d, n);
}
static void rst_to(uint16_t lport, uint16_t rport, uint32_t seq, uint32_t ack, int with_ack)
{
	tcb_t t; memset(&t, 0, sizeof t); t.lport = lport; t.rport = rport; t.rcv = ack; t.in_n = (int)sizeof t.in;
	seg(&t, seq, (uint8_t)(0x04 | (with_ack ? 0x10 : 0)), 0, 0, 0);
}
static int total(const tcb_t *c) { return c->dyn_n + c->body_n; }
static void tcp_output(tcb_t *c, int force_ack)
{
	if (c->st != 2) return;
	int sent_any = 0, data = 0;
	for (;;) {
		if (c->fin_sent) break;
		if (data >= 1) break;		// one data segment per call: net_out waits for a quiet line and blocks, so the
									// next ACK or poll sends the rest instead of stalling the main loop for the whole response
		int off = c->acked + (int)(c->nxt - c->una);
		int left = total(c) - off, inflight = (int)(c->nxt - c->una);
		int room = (int)c->rwin - inflight;
		if (left <= 0) {
			if (c->fin_want) { seg(c, c->nxt, 0x11, 0, 0, 0); c->nxt++; c->fin_sent = 1; sent_any = 1; }
			break;
		}
		int n = left < MSS ? left : MSS; if (n > room) n = room;
		if (n <= 0) break;
		static uint8_t b[MSS];
		for (int i = 0; i < n; i++) { int k = off + i; b[i] = k < c->dyn_n ? c->dyn[k] : (uint8_t)c->body[k - c->dyn_n]; }
		seg(c, c->nxt, (uint8_t)(0x18 | (n == left && c->fin_want ? 0x01 : 0)), b, n, 0);
		c->nxt += (uint32_t)n; sent_any = 1; data++;
		if (n == left && c->fin_want) { c->nxt++; c->fin_sent = 1; break; }
	}
	if (!sent_any && force_ack) seg(c, c->nxt, 0x10, 0, 0, 0);
	if (sent_any && c->rtx_ms == 0xFFFF) c->rtx_ms = 0;
}
static void add(tcb_t *c, const char *s, int n) { if (n < 0) n = (int)strlen(s); if (c->dyn_n + n > DYN) n = DYN - c->dyn_n; memcpy(c->dyn + c->dyn_n, s, (size_t)n); c->dyn_n += n; }

// ---- small text helpers ----
static char *u2s(char *p, uint32_t v) { char t[11]; int n = 0; do t[n++] = (char)('0' + v % 10); while (v /= 10); while (n) *p++ = t[--n]; *p = 0; return p; }
static char *i2s(char *p, int32_t v) { if (v < 0) { *p++ = '-'; v = -v; } return u2s(p, (uint32_t)v); }
static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *jstr(char *p, const char *s, int max) { *p++ = '"'; for (int i = 0; i < max && s[i]; i++) *p++ = (s[i] == '"' || s[i] == '\\' || s[i] < ' ') ? '?' : s[i]; *p++ = '"'; *p = 0; return p; }
static const char *mode_str(void) { static const char *const n[] = { "FM", "DMR", "P25", "NXDN", "NXDN96", "dPMR", "YSF", "M17", "D-STAR", "SSB" }; return rv.am ? "AM" : n[rv.mode < 10 ? rv.mode : 0]; }
static uint32_t parse_u(const char *s, int *frac_digits)	// "146.52" with *frac_digits on return; stops at a non-digit
{
	uint32_t v = 0; int f = -1;
	for (; *s; s++) {
		if (*s == '.' && f < 0) { f = 0; continue; }
		if (*s < '0' || *s > '9') break;
		if (f >= 0) { if (f >= 6) continue; f++; }
		v = v * 10 + (uint32_t)(*s - '0');
	}
	*frac_digits = f < 0 ? 0 : f;
	return v;
}

// ---- the status page (port 80) ----
static const char page[] =
"<!doctype html><html><head><meta name=viewport content=\"width=device-width,initial-scale=1\"><title>WaveX DM-32</title><style>"
"body{margin:0;background:#000;color:#fff;font:16px -apple-system,Segoe UI,Helvetica,sans-serif;display:flex;justify-content:center}"
".w{width:340px;padding:18px}.c{background:#1c1c1e;border-radius:18px;padding:14px 16px;margin-bottom:12px}"
".l{color:#8e8e93;font-size:12px;letter-spacing:.06em}.f{font-size:44px;font-weight:600}.n{font-size:20px;font-weight:600}"
".p{display:inline-block;border-radius:14px;padding:3px 10px;margin:6px 6px 0 0;font-weight:600}"
".b{display:flex;gap:3px;margin-top:10px}.b i{flex:1;height:10px;border-radius:3px;background:#3a3a3c}.b i.on{background:#30d158}"
".k{display:grid;grid-template-columns:repeat(3,1fr);gap:8px}.k button,.t button{background:#2c2c2e;color:#fff;border:0;border-radius:12px;"
"padding:12px 0;font-size:17px}.t{display:flex;gap:8px}.t input{flex:1;background:#2c2c2e;color:#fff;border:0;border-radius:12px;padding:10px;font-size:17px}"
"</style></head><body><div class=w><div class=c><div class=l id=nm>WAVEX DM-32</div><div class=f id=fq>---</div>"
"<span class=p style=background:#0a84ff id=md>-</span><span class=p style=background:#ff9f0a id=sq>-</span>"
"<span class=p style=background:#30d158 id=st>-</span><div class=b id=bars></div></div>"
"<div class=c><div class=l>CALLER</div><div class=n id=cl>-</div></div>"
"<div class=c><div class=l>RADIO</div><div id=rd>-</div></div>"
"<div class=c><div class=l>TUNE (MHZ)</div><div class=t><input id=mh inputmode=decimal><button onclick=tune()>Go</button></div></div>"
"<div class=c><div class=k id=kp></div></div></div><script>"
"var K=[['1',2],['2',3],['3',4],['4',5],['5',6],['6',7],['7',8],['8',9],['9',10],['*',11],['0',1],['#',12],['\\u25B2',15],['OK',13],['\\u25BC',16],['P1',17],['Back',14],['P2',18]];"
"var kp=document.getElementById('kp');K.forEach(function(k){var b=document.createElement('button');b.textContent=k[0];b.onclick=function(){fetch('/key?k='+k[1])};kp.appendChild(b)});"
"var br=document.getElementById('bars');for(var i=0;i<12;i++)br.appendChild(document.createElement('i'));"
"function $(i){return document.getElementById(i)}function tune(){fetch('/tune?mhz='+$('mh').value)}"
"function up(){fetch('/status.json').then(function(r){return r.json()}).then(function(s){"
"$('fq').textContent=(s.hz/1e6).toFixed(4);$('nm').textContent=(s.name||'VFO').toUpperCase();$('md').textContent=s.mode;$('sq').textContent='SQ '+s.sq;"
"$('st').textContent=s.tx?'TX':s.rx?'RX':'Idle';$('st').style.background=s.tx?'#ff453a':'#30d158';"
"[].forEach.call(br.children,function(e,i){e.className=i<s.level?'on':''});"
"$('cl').textContent=s.call||(s.src?('ID '+s.src):'-');"
"$('rd').textContent='Battery '+(s.bat_mv/1000).toFixed(2)+' V ('+s.bat+'%) \\u00B7 '+(s.gps?('GPS '+s.lat.toFixed(4)+', '+s.lon.toFixed(4)):'No GPS fix')+' \\u00B7 '+s.dbm+' dBm \\u00B7 v'+s.ver})"
".catch(function(){}).then(function(){setTimeout(up,1000)})}up()</script></body></html>";

static char *e5(char *p, int32_t v)		// 4912345 -> "49.12345"
{
	if (v < 0 && v > -100000) p = cat(p, "-");
	p = i2s(p, v / 100000); p = cat(p, ".");
	int32_t f = v % 100000; if (f < 0) f = -f; char t[8]; u2s(t, (uint32_t)f + 100000); return cat(p, t + 1);
}
// the lists for the computer's page (tools/wavex_net.py), four at a time from ?i= (a reply has to fit
// the connection's buffer): /pages.json the pager's pages (newest first), /aprs.json the stations heard, /sstv.json
static const char *query(const char *path, const char *key);
static int list_from(const char *path) { int f; const char *v = query(path, "i"); if (!v) return 0; int i = (int)parse_u(v, &f); return i < 0 ? 0 : i; }	// ?i=4294967295 would wrap to -1 and index pages[-1]
static void pages_json(char *p, int i0)	// up to four; fewer when the texts are long (FLEX: 200 characters), the buffer is 512
{
	char *p0 = p;
	p = cat(p, "{\"n\":"); p = u2s(p, (uint32_t)npages); p = cat(p, ",\"syncs\":"); p = u2s(p, pocsag_syncs + flex_syncs); p = cat(p, ",\"p\":[");
	for (int i = i0; i < npages && i < i0 + 4; i++) {
		const page_t *g = &pages[i];
		if (i > i0 && (int)(p - p0) + 110 + (int)strlen(g->text) > 500) break;	// the next one would not fit: the client asks again from here
		if (i > i0) p = cat(p, ",");
		p = cat(p, "{\"r\":"); p = u2s(p, g->ric); p = cat(p, ",\"f\":"); p = u2s(p, g->func);
		p = cat(p, ",\"bd\":"); p = u2s(p, (uint32_t)g->baud * 100 + (g->baud == 5 ? 12 : 0));
		p = cat(p, ",\"h\":"); p = u2s(p, g->hour); p = cat(p, ",\"m\":"); p = u2s(p, g->minute); p = cat(p, ",\"t\":"); p = jstr(p, g->text, (int)sizeof g->text - 1); p = cat(p, "}");
	}
	cat(p, "]}");
}
static void aprs_json(char *p, int i0)
{
	p = cat(p, "{\"n\":"); p = u2s(p, (uint32_t)nstations); p = cat(p, ",\"p\":[");
	for (int i = i0; i < nstations && i < i0 + 4; i++) {
		const station_t *st = &stations[i];
		if (i > i0) p = cat(p, ",");
		p = cat(p, "{\"c\":"); p = jstr(p, st->call, 9);
		if (st->lat_e5 != 0x7FFFFFFF) { p = cat(p, ",\"la\":"); p = e5(p, st->lat_e5); p = cat(p, ",\"lo\":"); p = e5(p, st->lon_e5); }
		p = cat(p, ",\"h\":"); p = u2s(p, st->hour); p = cat(p, ",\"m\":"); p = u2s(p, st->minute); p = cat(p, ",\"k\":"); p = u2s(p, st->count);
		p = cat(p, ",\"t\":"); p = jstr(p, st->text, 27); p = cat(p, "}");
	}
	cat(p, "]}");
}
static void sstv_json(char *p)
{
	p = cat(p, "{\"mode\":"); p = jstr(p, sstv_mode(), 12); p = cat(p, ",\"busy\":"); p = u2s(p, (uint32_t)sstv_busy());
	p = cat(p, ",\"pct\":"); p = u2s(p, (uint32_t)sstv_pct()); p = cat(p, ",\"count\":"); p = u2s(p, sstv_count()); cat(p, "}");
}

// SSTV rows to the computer as they are decoded (UDP to 10.73.0.2 port 8074). The line is sent by polling, so
// a row waits here (two rows: PD sends them in pairs) and goes out 24 pixels a packet, one packet per net_poll: the
// main loop is never held long enough to miss receive audio (two 32 ms halves). A row that finds both places taken is
// skipped (the computer fills the gap). A packet goes out only when the computer isn't sending (port_write would
// wait for the line) and 20 ms after the last one. Packet: 'S', y0, y1 (the picture's rows y0..y1-1), x0, [12 bytes:
// the mode, when x0 is 0], then RGB565 pixels, high byte first.
static void udp_out(const uint8_t *d, int k)	// to the computer, port 8074 (no UDP checksum)
{
	uint8_t u[8]; put16(u, 8074); put16(u + 2, 8074); put16(u + 4, (uint32_t)(8 + k)); put16(u + 6, 0);
	ip_send(17, u, 8, d, k);
}
#define SV_CH 24
static uint16_t sv_px[2][SSTV_W]; static uint8_t sv_y0[2], sv_y1[2], sv_n, sv_x; static uint16_t sv_wait;
void net_sstv_row(const uint16_t *px, int y0, int y1)
{
	if (!ip_open || sv_n >= 2) return;
	int k = sv_n++;
	memcpy(sv_px[k], px, sizeof sv_px[k]); sv_y0[k] = (uint8_t)y0; sv_y1[k] = (uint8_t)y1;
}
static void sv_send(void)
{
	static uint8_t d[4 + 12 + 2 * SV_CH];
	int k = 0, n = SSTV_W - sv_x < SV_CH ? SSTV_W - sv_x : SV_CH;
	d[k++] = 'S'; d[k++] = sv_y0[0]; d[k++] = sv_y1[0]; d[k++] = sv_x;
	if (!sv_x) { const char *m = sstv_mode(); int e = 0; for (int i = 0; i < 12; i++) { if (!e && !m[i]) e = 1; d[k++] = e ? 0 : (uint8_t)m[i]; } }
	for (int i = 0; i < n; i++) { uint16_t v = sv_px[0][sv_x + i]; d[k++] = (uint8_t)(v >> 8); d[k++] = (uint8_t)v; }
	udp_out(d, k);
	sv_x = (uint8_t)(sv_x + n);
	if (sv_x >= SSTV_W) { sv_x = 0; if (--sv_n) { memcpy(sv_px[0], sv_px[1], sizeof sv_px[0]); sv_y0[0] = sv_y0[1]; sv_y1[0] = sv_y1[1]; } }
}

// Listening on the computer: while /audio?on=1 is fresh (45 s; the computer asks again every 30 s) each 32 ms half
// of FM receive audio with the squelch open goes out as IMA ADPCM, 4 bits a sample (256 samples: 128 bytes, 16 ms on
// the line): 'A', sequence, the predictor and step index it starts from (a lost packet costs only itself), the codes
// two a byte, low nibble first. Every second, squelch open or not, a short status: 'T', hz, rx, tx, level, sq, dBm,
// battery mV and %, mode (255: AM), caller ID. The computer stays quiet meanwhile (the line is the PTT line).
static uint16_t au_left; static int au_pred, au_idx; static uint16_t au_seq, au_tms;
int net_audio_on(void) { return ip_open && au_left; }
static const int8_t ima_idx[16] = { -1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8 };
static const uint16_t ima_step[89] = { 7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60,
	66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
	724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428,
	4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623,
	27086, 29794, 32767 };
static int ima_code(int x)
{
	int step = ima_step[au_idx], diff = x - au_pred, code = 0, dq = step >> 3;
	if (diff < 0) { code = 8; diff = -diff; }
	if (diff >= step) { code |= 4; diff -= step; dq += step; }
	step >>= 1; if (diff >= step) { code |= 2; diff -= step; dq += step; }
	step >>= 1; if (diff >= step) { code |= 1; dq += step; }
	au_pred += code & 8 ? -dq : dq;
	if (au_pred > 32767) au_pred = 32767; else if (au_pred < -32768) au_pred = -32768;
	au_idx += ima_idx[code]; if (au_idx < 0) au_idx = 0; else if (au_idx > 88) au_idx = 88;
	return code;
}
void net_audio(const int16_t *s, int n)
{
	static uint8_t d[6 + 128];
	if (!net_audio_on() || n > 256) return;
	d[0] = 'A'; put16(d + 1, au_seq++); put16(d + 3, (uint32_t)(uint16_t)au_pred); d[5] = (uint8_t)au_idx;
	for (int i = 0; i + 1 < n; i += 2) { int a = ima_code(s[i]); d[6 + i / 2] = (uint8_t)(a | ima_code(s[i + 1]) << 4); }
	udp_out(d, 6 + n / 2);
}
static void audio_status(void)
{
	uint8_t d[20];
	d[0] = 'T'; put32(d + 1, rv.hz); d[5] = (uint8_t)rv.rx; d[6] = (uint8_t)rv.tx; d[7] = (uint8_t)rv.level; d[8] = (uint8_t)rv.sq;
	put16(d + 9, (uint32_t)(uint16_t)(int16_t)rf.dbm); put16(d + 11, (uint32_t)rv.battery_mv); d[13] = (uint8_t)rv.battery;
	d[14] = rv.am ? 255 : (uint8_t)rv.mode; put32(d + 15, rv.src); d[19] = 0;
	udp_out(d, 20);
}

static void status_json(char *p)
{
	char call[8] = "", name[16];
	if (rv.src && !iddb_find(rv.src, call, name)) call[0] = 0;
	p = cat(p, "{\"hz\":"); p = u2s(p, rv.hz); p = cat(p, ",\"tx_hz\":"); p = u2s(p, rv.tx_hz);
	p = cat(p, ",\"mode\":\""); p = cat(p, mode_str()); p = cat(p, "\",\"name\":"); p = jstr(p, rv.name, 16);
	p = cat(p, ",\"rx\":"); p = u2s(p, rv.rx); p = cat(p, ",\"tx\":"); p = u2s(p, rv.tx);
	p = cat(p, ",\"sq\":"); p = u2s(p, rv.sq); p = cat(p, ",\"level\":"); p = u2s(p, rv.level > 12 ? 12 : rv.level);
	p = cat(p, ",\"dbm\":"); p = i2s(p, rf.dbm); p = cat(p, ",\"src\":"); p = u2s(p, rv.src); p = cat(p, ",\"call\":"); p = jstr(p, call, 7);
	p = cat(p, ",\"tg\":"); p = u2s(p, rv.tg); p = cat(p, ",\"bat_mv\":"); p = u2s(p, rv.battery_mv); p = cat(p, ",\"bat\":"); p = u2s(p, rv.battery);
	p = cat(p, ",\"gps\":"); p = u2s(p, gps.fix ? 1 : 0); p = cat(p, ",\"lat\":"); p = e5(p, gps.lat_e5); p = cat(p, ",\"lon\":"); p = e5(p, gps.lon_e5);
	p = cat(p, ",\"ver\":\"" WAVEX_VERSION "\"}");
}
static const char *query(const char *path, const char *key)	// the value after key= in the query string
{
	const char *q = path; while (*q && *q != '?' && *q != ' ') q++;
	if (*q != '?') return 0;
	int kl = (int)strlen(key);
	for (q++; *q && *q != ' ';) {
		if (!ncmp(q, key, kl) && q[kl] == '=') return q + kl + 1;
		while (*q && *q != '&' && *q != ' ') q++;
		if (*q == '&') q++;
	}
	return 0;
}
static int is(const char *path, const char *p) { int n = (int)strlen(p); return !ncmp(path, p, n) && (path[n] == ' ' || path[n] == '?'); }
static void http(tcb_t *c)
{
	c->in[c->in_n < (int)sizeof c->in ? c->in_n : (int)sizeof c->in - 1] = 0;
	const char *r = (const char *)c->in;
	if (!sstr(r, "\r\n\r\n") && c->in_n < (int)sizeof c->in - 1) return;	// the whole request first
	c->in_n = 0; c->fin_want = 1; hits++;
	const char *path = !ncmp(r, "GET ", 4) ? r + 4 : 0;
	static char b[512]; const char *type = "application/json", *body = b; int code = 200;
	b[0] = 0;
	if (!path) { code = 405; cat(b, "{}"); }
	else if (is(path, "/") || is(path, "/index.html")) { type = "text/html; charset=utf-8"; body = page; }
	else if (is(path, "/status.json")) status_json(b);
	else if (is(path, "/pages.json")) pages_json(b, list_from(path));	// the computer's page
	else if (is(path, "/aprs.json")) aprs_json(b, list_from(path));
	else if (is(path, "/sstv.json")) sstv_json(b);
	else if (is(path, "/audio")) {				// ?on=1 listen (45 s, asked again), ?on=0 stop
		const char *v = query(path, "on"); au_left = v && *v == '1' ? 45000 : 0; au_tms = 1000;
		cat(b, au_left ? "{\"audio\":1}" : "{\"audio\":0}");
	}
	else if (is(path, "/key")) {
		const char *v = query(path, "k"); int f, k = v ? (int)parse_u(v, &f) : 0;
		if (k > 0 && k < K_PTT) { ui_key(k); cat(b, "{\"ok\":1}"); } else { code = 400; cat(b, "{\"ok\":0}"); }
	} else if (is(path, "/tune")) {
		const char *v = query(path, "mhz"); int f = 0; uint32_t m = v ? parse_u(v, &f) : 0, hz = m;
		for (int i = f; i < 6; i++) hz *= 10;
		if (v && hz >= 16000000 && hz <= rf_rx_max()) { radio_vfo(hz); ui_refresh(); cat(b, "{\"ok\":1}"); } else { code = 400; cat(b, "{\"ok\":0}"); }
	} else { code = 404; cat(b, "{\"error\":\"not found\"}"); }
	char h[160], *p = h;
	p = cat(p, "HTTP/1.0 "); p = u2s(p, (uint32_t)code); p = cat(p, code == 200 ? " OK" : code == 404 ? " Not Found" : " Bad Request");
	p = cat(p, "\r\nContent-Type: "); p = cat(p, type); p = cat(p, "\r\nContent-Length: "); p = u2s(p, (uint32_t)strlen(body));
	p = cat(p, "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n");
	add(c, h, (int)(p - h));
	if (body == page) { c->body = page; c->body_n = (int)sizeof page - 1; } else add(c, b, -1);
}

// ---- rigctld (port 4532): hamlib's network protocol, the commands programs use ----
// With the CAT's state (src/cat.inc): VFO A and B, split (I / S: satellites, Gpredict, the APRS LoRa+ Rotor box in
// rigctl mode), the mode (M: FM, USB, AM), CTCSS (C, U TONE / TSQL). get_func and set_func say TONE and TSQL (0x30)
static const char dump_state[] =
"0\n2\n2\n16000000.000000 1300000000.000000 0x1ff -1 -1 0x10000003 0x3\n0 0 0 0 0 0 0\n"
"16000000.000000 1300000000.000000 0x1ff 1000 5000 0x10000003 0x3\n0 0 0 0 0 0 0\n"
"0x1ff 1000\n0 0\n0x1ff 12500\n0x1ff 25000\n0 0\n0\n0\n0\n0\n0\n0\n0x30\n0x30\n0x40000000\n0x0\n0x0\n0x0\n";
static uint32_t rig_hz(const char *a) { uint32_t v = 0; for (const char *q = a; *q >= '0' && *q <= '9' && v < 400000000u; q++) v = v * 10 + (uint32_t)(*q - '0'); return v; }	// "146520000.000000" -> Hz
static int rig_md(const char *a) { return !ncmp(a, "FM", 2) || !ncmp(a, "PKTFM", 5) ? 4 : !ncmp(a, "USB", 3) || !ncmp(a, "PKTUSB", 6) ? 2 : !ncmp(a, "AM", 2) ? 5 : 0; }
static char *rig_mode(char *p) { int m = cat_md(-1); p = cat(p, m == 5 ? "AM\n10000\n" : m == 2 ? "USB\n3000\n" : "FM\n12500\n"); return p; }
static void rig_line(tcb_t *c, char *l)
{
	char o[48], *p = o;
	while (*l == ' ' || *l == '+' || *l == ';' || *l == '|') l++;
	const char *a = l; while (*a && *a != ' ') a++; while (*a == ' ') a++;	// the argument
	if (!ncmp(l, "\\dump_state", 11)) { add(c, dump_state, -1); return; }
	if (!ncmp(l, "\\chk_vfo", 8)) { add(c, "0\n", 2); return; }
	if (!ncmp(l, "\\get_powerstat", 14)) { add(c, "1\n", 2); return; }
	static const struct { const char *n; char k; } longs[] = {
		{ "\\get_freq", 'f' }, { "\\set_freq", 'F' }, { "\\get_mode", 'm' }, { "\\set_mode", 'M' }, { "\\get_ptt", 't' }, { "\\set_ptt", 'T' },
		{ "\\get_vfo", 'v' }, { "\\set_vfo", 'V' }, { "\\get_level", 'l' }, { "\\set_level", 'L' }, { "\\get_split_vfo", 's' }, { "\\set_split_vfo", 'S' },
		{ "\\get_split_freq", 'i' }, { "\\set_split_freq", 'I' }, { "\\get_split_mode", 'x' }, { "\\set_split_mode", 'X' },
		{ "\\get_ctcss_tone", 'c' }, { "\\set_ctcss_tone", 'C' }, { "\\get_func", 'u' }, { "\\set_func", 'U' } };
	char k = l[0];
	if (l[0] == '\\') {
		k = 0;
		for (unsigned i = 0; i < sizeof longs / sizeof longs[0]; i++) { int n = (int)strlen(longs[i].n); if (!ncmp(l, longs[i].n, n) && (l[n] == ' ' || !l[n])) { k = longs[i].k; break; } }
		if (!k) { add(c, "RPRT -4\n", -1); return; }
	}
	switch (k) {
	case 'f': p = u2s(p, rv.tx ? rv.tx_hz : cat_get(0)); cat(p, "\n"); break;
	case 'F': cat(o, cat_set_hz(0, rig_hz(a)) ? "RPRT 0\n" : "RPRT -1\n"); break;
	case 'i': p = u2s(p, cat_get(2)); cat(p, "\n"); break;
	case 'I': cat(o, cat_set_hz(2, rig_hz(a)) ? "RPRT 0\n" : "RPRT -1\n"); break;	// the split's transmit frequency: VFO B
	case 'm': case 'x': rig_mode(o); break;
	case 'M': case 'X': { int m = rig_md(a); cat(o, m && cat_md(m) ? "RPRT 0\n" : "RPRT -1\n"); break; }
	case 't': cat(o, rv.tx ? "1\n" : "0\n"); break;
	case 'T': if (*a == '0') { radio_ptt(0); ui_refresh(); cat(o, "RPRT 0\n"); } else if (radio_ptt(1)) { ui_refresh(); cat(o, "RPRT 0\n"); } else cat(o, "RPRT -1\n"); break;
	case 'v': cat(o, cat_vfo(-1) ? "VFOB\n" : "VFOA\n"); break;
	case 'V': if (sstr(a, "VFOB") || sstr(a, "Sub")) cat_vfo(1); else if (sstr(a, "VFOA") || sstr(a, "Main")) cat_vfo(0); cat(o, "RPRT 0\n"); break;
	case 's': cat(o, cat_split(-1) ? "1\nVFOB\n" : "0\nVFOA\n"); break;
	case 'S': cat_split(*a == '1'); cat(o, "RPRT 0\n"); break;
	case 'c': p = u2s(p, cat_tone(0, -1, 0)); cat(p, "\n"); break;
	case 'C': { uint32_t t = rig_hz(a); if (t && (t < 600 || t > 2600)) { cat(o, "RPRT -1\n"); break; } cat_tone(0, 1, (uint16_t)t); cat(o, "RPRT 0\n"); break; }	// 0.1 Hz; 0 off
	case 'u': if (*a == '?') cat(o, "TONE TSQL\n"); else if (sstr(a, "TSQL")) cat(o, cat_tone(1, -1, 0) ? "1\n" : "0\n"); else if (sstr(a, "TONE")) cat(o, cat_tone(0, -1, 0) ? "1\n" : "0\n"); else cat(o, "RPRT -1\n"); break;
	case 'U': { if (*a == '?') { cat(o, "TONE TSQL\n"); break; }
		const char *v = a; while (*v && *v != ' ') v++; while (*v == ' ') v++; int on = *v == '1';
		if (sstr(a, "TSQL")) { uint16_t t = cat_tone(0, -1, 0); cat_tone(1, 1, on ? (t ? t : 1000) : 0); cat(o, "RPRT 0\n"); }	// (TSQL listens for the tone sent)
		else if (sstr(a, "TONE")) { cat_tone(0, 1, on ? 1 : 0); cat(o, "RPRT 0\n"); }	// (1: the tone already set)
		else cat(o, "RPRT -1\n");
		break; }
	case 'l': if (*a == '?') cat(o, "STRENGTH\n"); else if (sstr(a, "STRENGTH")) { p = i2s(p, rf.dbm + 73); cat(p, "\n"); } else cat(o, "0\n"); break;	// dB over S9
	case 'L': cat(o, "RPRT 0\n"); break;
	case 'q': case 'Q': c->fin_want = 1; return;
	case 0: return;
	default: cat(o, "RPRT -4\n"); break;
	}
	add(c, o, -1);
}
static void rigctl(tcb_t *c)
{
	for (;;) {
		int e = 0; while (e < c->in_n && c->in[e] != '\n') e++;
		if (e == c->in_n) { if (c->in_n == (int)sizeof c->in) c->in_n = 0; return; }
		c->in[e] = 0; if (e && c->in[e - 1] == '\r') c->in[e - 1] = 0;
		if (c->acked == total(c)) { c->dyn_n = 0; c->body_n = 0; c->acked = 0; }	// all sent: start the buffer over
		rig_line(c, (char *)c->in); hits++;
		memmove(c->in, c->in + e + 1, (size_t)(c->in_n - e - 1)); c->in_n -= e + 1;
	}
}

static void tcp_in(const uint8_t *t, int n)
{
	if (n < 20) return;
	int off = (t[12] >> 4) * 4; if (off < 20 || off > n) return;
	uint32_t sp = get16(t), dp = get16(t + 2), seq = get32(t + 4), ack = get32(t + 8); uint8_t fl = t[13];
	const uint8_t *d = t + off; int dn = n - off;
	tcb_t *c = 0, *fr = 0;
	for (int i = 0; i < NCONN; i++) { if (tc[i].st && tc[i].rport == sp && tc[i].lport == dp) c = &tc[i]; else if (!tc[i].st && !fr) fr = &tc[i]; }
	if (!c) {
		if (fl & 0x04) return;
		if ((fl & 0x12) == 0x02 && (dp == 80 || dp == 4532) && fr) {
			memset(fr, 0, sizeof *fr); c = fr;
			c->st = 1; c->lport = (uint16_t)dp; c->rport = (uint16_t)sp; c->rcv = seq + 1; c->rwin = (uint16_t)get16(t + 14);
			c->iss = clock_ms * 2654435761u + sp; c->una = c->iss; c->nxt = c->iss + 1; c->rtx_ms = 0;
			seg(c, c->iss, 0x12, 0, 0, 1);
			return;
		}
		if (fl & 0x10) rst_to((uint16_t)dp, (uint16_t)sp, ack, 0, 0); else rst_to((uint16_t)dp, (uint16_t)sp, 0, seq + (uint32_t)dn + ((fl & 0x02) ? 1u : 0u), 1);
		return;
	}
	if (fl & 0x04) { memset(c, 0, sizeof *c); return; }
	if (fl & 0x02) { if (c->st == 1) seg(c, c->iss, 0x12, 0, 0, 1); return; }
	c->rwin = (uint16_t)get16(t + 14);
	if (fl & 0x10) {
		if (c->st == 1 && ack == c->iss + 1) { c->st = 2; c->una = ack; c->rtx_ms = 0xFFFF; c->tries = 0; }
		if (c->st == 2 && (int32_t)(ack - c->una) > 0 && (int32_t)(ack - c->nxt) <= 0) {
			int bytes = (int)(ack - c->una);
			if (c->fin_sent && ack == c->nxt) bytes--;
			c->acked += bytes; if (c->acked > total(c)) c->acked = total(c);
			c->una = ack; c->tries = 0; c->rtx_ms = c->una == c->nxt ? 0xFFFF : 0;
		}
	}
	if (c->st != 2) return;
	int want_ack = 0;
	if (dn > 0) {
		if (seq == c->rcv) {
			int room = (int)sizeof c->in - c->in_n, m = dn < room ? dn : room;
			memcpy(c->in + c->in_n, d, (size_t)m); c->in_n += m; c->rcv += (uint32_t)m;
			if (c->lport == 80) http(c); else rigctl(c);
		}
		want_ack = 1;
	}
	if ((fl & 0x01) && seq + (uint32_t)dn == c->rcv && !c->peer_fin) { c->rcv++; c->peer_fin = 1; c->fin_want = 1; want_ack = 1; }
	else if (fl & 0x01) want_ack = 1;
	tcp_output(c, want_ack);
	if (c->fin_sent && c->una == c->nxt && c->peer_fin) memset(c, 0, sizeof *c);	// both ways closed
}

static void ip_in(const uint8_t *p, int n)
{
	if (n < 20 || (p[0] >> 4) != 4) return;
	int hl = (p[0] & 15) * 4, tl = (int)get16(p + 2);
	if (hl < 20 || tl > n || tl < hl || fold(sum16(0, p, hl)) != 0) return;
	if (get32(p + 16) != MY_IP || (get16(p + 6) & 0x3FFF)) return;	// ours, not a fragment
	const uint8_t *d = p + hl; int dn = tl - hl;
	if (p[9] == 1 && dn >= 8 && d[0] == 8) {				// ICMP echo request
		static uint8_t e[600]; if (dn > (int)sizeof e) return;
		memcpy(e, d, (size_t)dn); e[0] = 0; e[2] = e[3] = 0; put16(e + 2, fold(sum16(0, e, dn)));
		ip_send(1, e, dn, 0, 0); hits++;
	} else if (p[9] == 6) {
		uint8_t ph[12]; memcpy(ph, p + 12, 8); ph[8] = 0; ph[9] = 6; put16(ph + 10, (uint32_t)dn);
		if (fold(sum16(sum16(0, ph, 12), d, dn)) != 0) return;
		tcp_in(d, dn);
	}
}

// ---- input ----
static uint8_t ib[1100]; static int in_n, esc, ovf;
static void frame_in(void)
{
	uint16_t f = 0xFFFF; for (int i = 0; i < in_n; i++) f = fcs16(f, ib[i]);
	if (f != 0xF0B8 || in_n < 4) return;
	const uint8_t *p = ib; int n = in_n - 2;
	if (p[0] == 0xFF && p[1] == 0x03) { p += 2; n -= 2; }
	uint16_t proto; if (p[0] & 1) { proto = p[0]; p++; n--; } else { proto = (uint16_t)(p[0] << 8 | p[1]); p += 2; n -= 2; }
	if (n < 0) return;		// a short frame (FF 03 plus FCS) leaves nothing to dispatch
	heard_ms = 1;
	if (proto == 0xC021) cp_in(LCP, p, n);
	else if (proto == 0x8021) cp_in(IPCP, p, n);
	else if (proto == 0x0021) { if (ip_open) ip_in(p, n); }
	else if (lcp_open) {						// Protocol-Reject (IPv6, CCP...)
		static uint8_t r[66]; put16(r, proto); int m = n > 64 ? 64 : n; memcpy(r + 2, p, (size_t)m);
		static uint8_t rid; cp_send(LCP, 8, ++rid, r, m + 2);
	}
}
void net_byte(int c)
{
	if (c == 0x7E) { if (in_n && !ovf) frame_in(); in_n = 0; esc = 0; ovf = 0; return; }
	if (c == 0x7D) { esc = 1; return; }
	if (esc) { c ^= 0x20; esc = 0; }
	if (in_n < (int)sizeof ib) ib[in_n++] = (uint8_t)c; else ovf = 1;
}
void net_poll(uint32_t ms)
{
	clock_ms += ms;
	if (sv_n) {						// an SSTV row going out
		if (!ip_open) sv_n = sv_x = 0;
		else if ((sv_wait = (uint16_t)(sv_wait + ms)) >= 20 && !port_line_busy()) { sv_wait = 0; sv_send(); }
	}
	if (au_left) {						// listening on the computer: its status every second
		au_left = au_left > ms ? (uint16_t)(au_left - ms) : 0;
		if (ip_open && (au_tms = (uint16_t)(au_tms + ms)) >= 1000 && !port_line_busy()) { au_tms = 0; audio_status(); }
	}
	if (heard_ms) {							// the computer is there: keep asking until each layer opens
		heard_ms += ms;
		for (int w = LCP; w <= IPCP; w++) {
			if (w == IPCP && !lcp_open) break;
			if (!cp[w].acked_us && (cp[w].t += (uint16_t)ms) >= 1000) cp_req(w);
		}
		if (heard_ms > 120000u) { net_reset(); tcp_drop_all(); }	// two minutes of nothing: the link is gone
	}
	for (int i = 0; i < NCONN; i++) {
		tcb_t *c = &tc[i];
		if (c->st == 2 && !port_line_busy()) {			// one data segment per poll: tcp_output sends at most
			int off = c->acked + (int)(c->nxt - c->una);	// one, so the main loop blocks for one segment at most
			if (total(c) - off > 0 && (int)(c->nxt - c->una) < c->rwin)
				tcp_output(c, 0);
		}
		if (!c->st || c->rtx_ms == 0xFFFF) continue;
		if ((c->rtx_ms += (uint16_t)ms) < 1000) continue;
		if (++c->tries > 6) { memset(c, 0, sizeof *c); continue; }
		c->rtx_ms = 0;
		if (c->st == 1) { seg(c, c->iss, 0x12, 0, 0, 1); continue; }
		if (c->fin_sent && c->acked == total(c)) { seg(c, c->nxt - 1, 0x11, 0, 0, 0); continue; }	// only the FIN is out
		c->nxt = c->una; c->fin_sent = 0; tcp_output(c, 0);		// go back and send again
	}
}
