// Network loop test: a PPP peer (like pppd) against net.c: LCP, IPCP, ping, HTTP, rigctld, the computer's page (UDP 8074)
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../src/net.h"
#include "../src/ui.h"
#include "../src/rf.h"
#include "../src/gps.h"
#include "../src/pocsag.h"
#include "../src/aprs.h"
#include "../src/sstv.h"
radio_view_t rv; rf_status_t rf; gps_t gps;
static int keyed;
void ui_key(int k) { keyed = k; } void ui_refresh(void) {} void radio_vfo(uint32_t hz) { rv.hz = hz; }
int radio_ptt(int d) { rv.tx = (uint8_t)d; return 1; } uint32_t rf_rx_max(void) { return 740000000; }
int iddb_find(uint32_t id, char *c, char *n) { if (id == 3187654) { strcpy(c, "N0CALL"); return 1; } return 0; }
// the lists for the computer's page
page_t pages[NPAGERMSG]; int npages; uint32_t pocsag_syncs; station_t stations[NSTATIONS]; int nstations;
static int sv_busy_line; int port_line_busy(void) { return sv_busy_line; }
// the CAT lists (rigctld) and the FLEX sync counter: not under test here
uint32_t cat_get(int which) { return rv.hz; }
int cat_set_hz(int which, uint32_t hz) { rv.hz = hz; return 1; }
int cat_split(int on) { return 0; }
int cat_vfo(int b) { return 0; }
uint16_t cat_tone(int rx, int set, uint16_t t) { return 0; }
int cat_md(int set) { return 4; }
uint32_t flex_syncs;
const char *sstv_mode(void) { return "Martin M1"; } int sstv_busy(void) { return 1; } int sstv_pct(void) { return 42; } uint32_t sstv_count(void) { return 3; }
// what the radio sent, deframed
static uint8_t fr[64][1600]; static int fl[64], nf; static uint8_t cur[1600]; static int cn, esc;
static int maxout;		// the longest net_out frame: ob is 1300 bytes, so no frame may be longer
static uint16_t fcs16(uint16_t f, uint8_t c) { f ^= c; for (int i = 0; i < 8; i++) f = (f & 1) ? (f >> 1) ^ 0x8408 : f >> 1; return f; }
void net_out(const uint8_t *p, int n)
{
	if (n > maxout) maxout = n;
	for (int i = 0; i < n; i++) { uint8_t c = p[i];
		if (c == 0x7E) { if (cn) { uint16_t f = 0xFFFF; for (int j = 0; j < cn; j++) f = fcs16(f, cur[j]); if (f != 0xF0B8) printf("BAD FCS out\n"); else if (cn < 2 || cn > (int)sizeof cur) printf("BAD frame length %d\n", cn);	// sweep app: cn-2 and cur were both unbounded
			else if (nf < 64) { memcpy(fr[nf], cur, cn - 2); fl[nf++] = cn - 2; } } cn = 0; continue; }
		if (c == 0x7D) { esc = 1; continue; } if (esc) { c ^= 0x20; esc = 0; } if (cn < (int)sizeof cur) cur[cn++] = c; }	// sweep app: a long frame must not overflow cur
}
static void send_raw(const uint8_t *b, int n)
{
	uint8_t t[1600]; int m = 0; memcpy(t, b, (size_t)n); m = n;
	uint16_t f = 0xFFFF; for (int i = 0; i < m; i++) f = fcs16(f, t[i]); f = ~f; t[m++] = f; t[m++] = f >> 8;
	net_byte(0x7E); for (int i = 0; i < m; i++) { if (t[i] == 0x7E || t[i] == 0x7D || t[i] < 0x20) { net_byte(0x7D); net_byte(t[i] ^ 0x20); } else net_byte(t[i]); } net_byte(0x7E);
}
static void send(uint16_t proto, const uint8_t *d, int n)
{
	uint8_t b[1600]; int m = 0; b[m++] = 0xFF; b[m++] = 3; b[m++] = proto >> 8; b[m++] = proto; memcpy(b + m, d, n); m += n;
	send_raw(b, m);
}
static int proto(int i) { return fr[i][2] << 8 | fr[i][3]; }
static uint8_t *body(int i) { return fr[i] + 4; }
static uint32_t tseq(int i) { uint8_t *t = body(i) + 20; return (uint32_t)t[4] << 24 | (uint32_t)t[5] << 16 | (uint32_t)t[6] << 8 | t[7]; }
static int tdata(int i) { uint8_t *p = body(i); int tl = p[2] << 8 | p[3], off = (p[20 + 12] >> 4) * 4; return tl - 20 - off; }
static uint32_t sum(uint32_t s, const uint8_t *p, int n) { for (int i = 0; i + 1 < n; i += 2) s += p[i] << 8 | p[i + 1]; if (n & 1) s += p[n - 1] << 8; return s; }
static uint16_t fold(uint32_t s) { while (s >> 16) s = (s & 0xFFFF) + (s >> 16); return ~s; }
static void ip(uint8_t pr, const uint8_t *d, int n)
{
	uint8_t b[1600] = { 0x45, 0, (20 + n) >> 8, 20 + n, 0, 1, 0x40, 0, 64, pr, 0, 0, 10, 73, 0, 2, 10, 73, 0, 1 };
	uint16_t c = fold(sum(0, b, 20)); b[10] = c >> 8; b[11] = c; memcpy(b + 20, d, n); send(0x21, b, 20 + n);
}
static uint32_t mseq = 1000, theirs; static uint16_t mport = 50000, mwin = 0x4000;
static void tcp(int port, uint8_t flags, const char *d, int n)
{
	uint8_t t[1500] = { 0 }; t[0] = mport >> 8; t[1] = mport; t[2] = port >> 8; t[3] = port;
	t[4] = mseq >> 24; t[5] = mseq >> 16; t[6] = mseq >> 8; t[7] = mseq; t[8] = theirs >> 24; t[9] = theirs >> 16; t[10] = theirs >> 8; t[11] = theirs;
	t[12] = 0x50; t[13] = flags; t[14] = (uint8_t)(mwin >> 8); t[15] = (uint8_t)mwin; memcpy(t + 20, d, n);
	uint8_t ph[12] = { 10, 73, 0, 2, 10, 73, 0, 1, 0, 6, (20 + n) >> 8, 20 + n };
	uint16_t c = fold(sum(sum(0, ph, 12), t, 20 + n)); t[16] = c >> 8; t[17] = c;
	ip(6, t, 20 + n); mseq += n + ((flags & 3) ? 1 : 0);
}
// read the radio's TCP replies: collect data, ack it
static char got[8000]; static int gn, gfin;
static void collect(int port)
{
	for (int i = 0; i < nf; i++) {
		if (proto(i) != 0x21 || body(i)[9] != 6) continue; uint8_t *p = body(i); int tl = p[2] << 8 | p[3];
		if (fold(sum(0, p, 20))) printf("BAD IP SUM\n");
		uint8_t *t = p + 20; int off = (t[12] >> 4) * 4, dn = tl - 20 - off;
		uint8_t ph[12] = { 10, 73, 0, 1, 10, 73, 0, 2, 0, 6, (tl - 20) >> 8, tl - 20 }; if (fold(sum(sum(0, ph, 12), t, tl - 20))) printf("BAD TCP SUM\n");
		uint32_t s = t[4] << 24 | t[5] << 16 | t[6] << 8 | t[7];
		if (t[13] & 2) theirs = s + 1;
		if (dn > 0 && s == theirs && gn + dn <= (int)sizeof got) { memcpy(got + gn, t + off, dn); gn += dn; theirs += dn; }	// sweep app: bound the collected body
		if ((t[13] & 1) && s + dn == theirs) { theirs++; gfin = 1; }
	}
	nf = 0;
}
int main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);	// the abort must not swallow the progress lines
	rv.hz = 146520000; strcpy(rv.name, "SIMPLEX"); rv.level = 7; rv.src = 3187654; rv.battery_mv = 7900; rv.battery = 80; rf.dbm = -91;
	// a Configure-Request whose 1090 option bytes fill the 1100 byte input frame: the ack echoes
	// them, and escaping every byte below 0x20 needs 2180 bytes of the 1300 byte output buffer
	nf = 0; maxout = 0;
	uint8_t big[1094]; int bn = 0; big[bn++] = 1; big[bn++] = 7; big[bn++] = 4; big[bn++] = 0x46;	// Configure-Request, len 1094
	while (bn < (int)sizeof big) { big[bn++] = 1; big[bn++] = 2; }	// 545 accepted two-byte options
	send(0xC021, big, bn);
	printf("configure-ack: %d frames out, longest %d bytes (ob is 1300)\n", nf, maxout);
	if (maxout > 1300) { printf("FAIL: output buffer overflow\n"); return 1; }
	nf = 0;
	gps.fix = 1; gps.lat_e5 = 4075500; gps.lon_e5 = -7398400;
	net_reset();		// the ack test above left a request outstanding; start the handshake clean
	// LCP: an auth option is rejected, then a clean request opens the link
	uint8_t lr[] = { 1, 1, 0, 24, 2, 6, 0, 0, 0, 0, 5, 6, 0x12, 0x34, 0x56, 0x78, 7, 2, 8, 2, 3, 4, 0xC0, 0x23 };
	send(0xC021, lr, sizeof lr);
	printf("lcp reply code %d (4 = reject auth), sent %d frames\n", body(0)[0], nf); nf = 0;
	uint8_t lc[] = { 1, 2, 0, 10, 5, 6, 0x12, 0x34, 0x56, 0x78 };	// magic number only
	send(0xC021, lc, sizeof lc);
	int lcp_id = 0; for (int i = 0; i < nf; i++) if (body(i)[0] == 1) lcp_id = body(i)[1];
	printf("lcp ack code %d, our request id %d\n", body(0)[0], lcp_id); nf = 0;
	uint8_t la[] = { 2, (uint8_t)lcp_id, 0, 4 }; send(0xC021, la, 4);	// ack the peer's request: lcp_open
	int ipid = 0; for (int i = 0; i < nf; i++) if (proto(i) == 0x8021 && body(i)[0] == 1) ipid = body(i)[1];
	printf("ipcp request id %d\n", ipid); nf = 0;
	// IPCP: DNS options are rejected, then the peer's address request is acked
	uint8_t ir[] = { 1, 5, 0, 22, 3, 6, 0, 0, 0, 0, 0x81, 6, 0, 0, 0, 0, 0x83, 6, 0, 0, 0, 0 };
	send(0x8021, ir, sizeof ir); printf("ipcp: code %d (reject dns)\n", body(0)[0]); nf = 0;
	uint8_t inak[] = { 1, 6, 0, 10, 3, 6, 0, 0, 0, 0 }; send(0x8021, inak, 10);
	printf("ipcp: code %d (nak) gives %d.%d.%d.%d\n", body(0)[0], body(0)[6], body(0)[7], body(0)[8], body(0)[9]); nf = 0;
	uint8_t ir3[] = { 1, 7, 0, 10, 3, 6, 10, 73, 0, 2 }; send(0x8021, ir3, 10);
	printf("ipcp: code %d (ack peer)\n", body(0)[0]); nf = 0;
	uint8_t ia[] = { 2, (uint8_t)ipid, 0, 4 }; send(0x8021, ia, 4); printf("up: %d\n", net_up()); nf = 0;
	// a three byte payload FF 03 00 leaves n = -1 after the protocol parse: the Protocol-Reject
	// path must not copy a negative length
	nf = 0; maxout = 0; uint8_t neg[3] = { 0xFF, 0x03, 0x00 }; send_raw(neg, 3);
	printf("short reject: %d frames out, longest %d bytes\n", nf, maxout); nf = 0;
	// ping
	uint8_t e[40] = { 8, 0, 0, 0, 0x12, 0x34, 0, 1 }; for (int i = 8; i < 40; i++) e[i] = i; uint16_t c = fold(sum(0, e, 40)); e[2] = c >> 8; e[3] = c;
	ip(1, e, 40); printf("ping reply: %d frames, type %d, sum ok %d, data same %d\n", nf, body(0)[20], fold(sum(0, body(0) + 20, 40)) == 0, !memcmp(body(0) + 28, e + 8, 32)); nf = 0;
	// HTTP status.json
	tcp(80, 2, 0, 0); collect(80); tcp(80, 0x10, 0, 0);
	const char *rq = "GET /status.json HTTP/1.1\r\nHost: 10.73.0.1\r\n\r\n"; tcp(80, 0x18, rq, strlen(rq)); collect(80);
	tcp(80, 0x11, 0, 0); collect(80);
	got[gn] = 0; printf("--- status (fin %d)\n%s\n", gfin, got);
	// HTTP page: several segments
	mport++; mseq = 5000; gn = 0; gfin = 0; tcp(80, 2, 0, 0); collect(80); tcp(80, 0x10, 0, 0);
	rq = "GET / HTTP/1.1\r\n\r\n"; tcp(80, 0x18, rq, strlen(rq));
	for (int r = 0; r < 10 && !gfin; r++) { collect(80); tcp(80, 0x10, 0, 0); net_poll(1100); }
	tcp(80, 0x11, 0, 0); collect(80);
	got[gn] = 0; printf("--- page: %d bytes, fin %d, ends with '%s'\n", gn, gfin, got + gn - 16);
	// one tcp_output call sends at most one data segment, and net_poll offers the next one while the line is free:
	// otherwise a page crawls one MSS per delayed ACK (or per 1 s retransmit) and stalls the main loop
	mport++; mseq = 5500; gn = 0; gfin = 0; tcp(80, 2, 0, 0); collect(80); tcp(80, 0x10, 0, 0);
	rq = "GET / HTTP/1.1\r\n\r\n"; tcp(80, 0x18, rq, strlen(rq));
	printf("page request: %d frames in one tcp_output call\n", nf);
	if (nf != 1 || proto(0) != 0x21 || body(0)[9] != 6 || tdata(0) <= 0) { printf("FAIL: one tcp_output call sent %d frames\n", nf); return 1; }
	uint32_t want = tseq(0) + (uint32_t)tdata(0);
	for (int p = 0; p < 2; p++) {
		nf = 0; net_poll(10);
		printf("free poll %d: %d frames\n", p + 1, nf);
		if (nf != 1 || proto(0) != 0x21 || body(0)[9] != 6) { printf("FAIL: a free poll sent %d frames, wanted 1 data segment at seq %u\n", nf, want); return 1; }
		if (tseq(0) != want || tdata(0) <= 0) { printf("FAIL: segment %u does not continue at %u\n", tseq(0), want); return 1; }
		want += (uint32_t)tdata(0);
	}
	nf = 0; sv_busy_line = 1; net_poll(10); sv_busy_line = 0;
	printf("busy poll: %d frames\n", nf);
	if (nf != 0) { printf("FAIL: a busy line still sent %d frames\n", nf); return 1; }
	mwin = 0; tcp(80, 0x10, 0, 0); mwin = 0x4000;		// an ack with a zero window: no room to send
	nf = 0; net_poll(10);
	printf("zero window poll: %d frames\n", nf);
	if (nf != 0) { printf("FAIL: a full window still sent %d frames\n", nf); return 1; }
	collect(80);
	// the lists: six pages (two replies), one station with a position west of Greenwich, one without
	npages = 6; for (int i = 0; i < 6; i++) { pages[i].ric = 1000 + i; pages[i].func = 3; pages[i].hour = 12; pages[i].minute = 5 * i; pages[i].baud = i ? 12 : 5; strcpy(pages[i].text, "A \"quoted\" page \\ and forty-one characters!"); pages[i].text[40] = 0; }
	nstations = 2; strcpy(stations[0].call, "N0CALL-9"); stations[0].lat_e5 = -5; stations[0].lon_e5 = -7398400; stations[0].count = 4; strcpy(stations[0].text, "hello");
	strcpy(stations[1].call, "N0CALL"); stations[1].lat_e5 = 0x7FFFFFFF;
	static const char *lists[] = { "/pages.json", "/pages.json?i=4", "/pages.json?i=99", "/pages.json?i=4294967295", "/pages.json?i=-1", "/aprs.json?i=4294967295", "/sstv.json", "/audio?on=1" };
	for (int k = 0; k < (int)(sizeof lists / sizeof lists[0]); k++) {
		char q[64]; mport++; mseq = 20000; gn = 0; gfin = 0; tcp(80, 2, 0, 0); collect(80); tcp(80, 0x10, 0, 0);
		sprintf(q, "GET %s HTTP/1.0\r\n\r\n", lists[k]); tcp(80, 0x18, q, strlen(q));
		for (int r = 0; r < 5 && !gfin; r++) { collect(80); tcp(80, 0x10, 0, 0); net_poll(10); }
		tcp(80, 0x11, 0, 0); collect(80); got[gn] = 0; char *j = strstr(got, "\r\n\r\n"); printf("%s (fin %d): %s\n", lists[k], gfin, j ? j + 4 : "NO BODY");
	}
	// listening: a half of audio, then the status packet, nothing while the computer sends
	nf = 0; int16_t au[256]; for (int i = 0; i < 256; i++) au[i] = (int16_t)(((i % 32) - 16) * 500);
	net_audio(au, 256); printf("audio on %d: %d frame, %c, %d bytes to port %d\n", net_audio_on(), nf, body(0)[28], (body(0)[24] << 8 | body(0)[25]) - 8, body(0)[22] << 8 | body(0)[23]);
	nf = 0; sv_busy_line = 1; net_poll(1000); printf("line busy: %d frames\n", nf); sv_busy_line = 0; net_poll(10); printf("line free: %d frame, %c\n", nf, nf ? body(0)[28] : '-');
	for (int i = 0; i < 46; i++) net_poll(1000); printf("audio after 46 s: %d\n", net_audio_on()); nf = 0;
	// an SSTV row: ten packets of 24 pixels or less, at 20 ms or more
	static uint16_t row[SSTV_W]; for (int i = 0; i < SSTV_W; i++) row[i] = (uint16_t)(i * 7); net_sstv_row(row, 10, 11);
	int bad = 0, px = 0; for (int i = 0; i < 50; i++) net_poll(10);
	for (int i = 0; i < nf; i++) { uint8_t *d = body(i) + 28; if (proto(i) != 0x21 || body(i)[9] != 17) continue; int o = d[3] ? 4 : 16, m = ((body(i)[24] << 8 | body(i)[25]) - 8 - o) / 2; for (int k = 0; k < m; k++) if ((d[o + 2 * k] << 8 | d[o + 2 * k + 1]) != row[d[3] + k]) bad++; px += m; }
	printf("sstv row: %d pixels, %d wrong\n", px, bad); nf = 0;
	// key + tune
	mport++; mseq = 7000; gn = 0; gfin = 0; tcp(80, 2, 0, 0); collect(80); tcp(80, 0x10, 0, 0);
	rq = "GET /tune?mhz=162.55 HTTP/1.1\r\n\r\n"; tcp(80, 0x18, rq, strlen(rq)); collect(80); printf("tune -> %u\n", rv.hz);
	mport++; mseq = 8000; tcp(80, 2, 0, 0); collect(80); tcp(80, 0x10, 0, 0);
	rq = "GET /key?k=13 HTTP/1.1\r\n\r\n"; tcp(80, 0x18, rq, strlen(rq)); collect(80); printf("key -> %d\n", keyed);
	// rigctld
	mport++; mseq = 9000; gn = 0; gfin = 0; tcp(4532, 2, 0, 0); collect(4532); tcp(4532, 0x10, 0, 0);
	const char *rc = "f\nF 144390000.000000\nf\nm\nl STRENGTH\n\\chk_vfo\n"; tcp(4532, 0x18, rc, strlen(rc)); collect(4532); tcp(4532, 0x10, 0, 0);
	rc = "\\dump_state\n"; tcp(4532, 0x18, rc, strlen(rc)); collect(4532); tcp(4532, 0x10, 0, 0);
	rc = "q\n"; tcp(4532, 0x18, rc, strlen(rc)); collect(4532);
	got[gn] = 0; printf("--- rigctl (fin %d)\n%s---\n", gfin, got);
	// a closed port: reset
	mport++; tcp(23, 2, 0, 0); { uint8_t *t = body(0) + 20; printf("port 23: flags %02X (14 = RST+ACK)\n", t[13]); } nf = 0;
	return 0;
}
