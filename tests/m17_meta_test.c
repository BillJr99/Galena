// Copyright (C) 2026 Manuel - EA7JRS. SPDX-License-Identifier: GPL-3.0-or-later
// M17's LSF META read on the PC (src/m17meta.c, and the LSF read in src/m17.c): GNSS positions and texts made the way
// OpenRTX makes them (its gnssData_t bit fields and LinkSetupFrame::setGnssData, its MetaText::getBlock, written again
// here from that code) read back right; ours read by the same rules; then over the LSF: the LICH's six pieces put
// together, CRC, TYPE's subtype, and the LSF applied to the receiver's state (callsigns, CAN, GPS, text).
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include "../src/m17meta.h"
#include "../src/m17.h"

int voice_room(void) { return 1; }
void voice_out(const int16_t *p) { (void)p; }
void voice_idle_check(void) {}
uint32_t board_ticks(void) { return 0; }
void m17_test_data(int r, const uint8_t *d) { (void)r; (void)d; }	// (src/m17.c, -DM17_TEST: no air frames here)
void m17_lsf_apply_t(const uint8_t *l);	// (src/m17.c, -DM17_TEST: the LSF read, without the demodulator)
void m17_rx_end_t(void);	// (src/m17.c, -DM17_TEST: the end-of-call cleanup EOT and the timeout share)
static int fails, n;
static void check(const char *what, int ok) { n++; if (ok) printf("ok   %s\n", what); else { printf("FAIL %s\n", what); fails++; } }

// OpenRTX's layout (GCC bit fields, little-endian, as on its ARM radios)
typedef struct __attribute__((packed)) {
	uint8_t station_type : 4, data_src : 4;
	uint8_t bearing_1 : 1, radius : 3, radius_valid : 1, velocity_valid : 1, alt_valid : 1, coords_valid : 1;
	uint8_t bearing_2 : 8;
	int8_t latitude_bytes[3], longitude_bytes[3];
	uint16_t altitude : 16;
	uint16_t speed_1 : 8, : 4, speed_2 : 4;
	uint8_t : 8;
} ortx_gnss_t;
static int32_t fixp(int32_t coord_e6, int unit) { int64_t t = coord_e6; t *= (1 << 23) - 1; t /= unit * 1000000; return (int32_t)t; }
static void ortx_gnss(uint8_t out[14], int32_t lat_e6, int32_t lon_e6, int alt_m, int course, int speed_kmh, int type)
{
	ortx_gnss_t g; memset(&g, 0, sizeof g);
	g.data_src = 1; g.station_type = (uint8_t)type;
	g.coords_valid = 1; g.alt_valid = 1; g.velocity_valid = 1; g.radius_valid = 0; g.radius = 1;
	g.bearing_1 = (uint8_t)((course >> 8) & 1); g.bearing_2 = (uint8_t)(course & 0xFF);
	int32_t la = fixp(lat_e6, 90), lo = fixp(lon_e6, 180);
	for (int i = 0; i < 3; i++) { g.latitude_bytes[i] = (int8_t)*((uint8_t *)&la + 2 - i); g.longitude_bytes[i] = (int8_t)*((uint8_t *)&lo + 2 - i); }
	uint16_t sp = (uint16_t)(speed_kmh * 2); g.speed_1 = (uint16_t)(sp >> 4); g.speed_2 = (uint16_t)(sp & 15);
	uint16_t alt = (uint16_t)(1000 + alt_m * 2); g.altitude = __builtin_bswap16(alt);
	memcpy(out, &g, 14);
}
static void ortx_text_block(uint8_t out[14], const char *text, int index)
{
	memset(out, 0, 14);
	int len = (int)strlen(text), blocks = (len + 12) / 13;
	out[0] = (uint8_t)(((0x0f >> (4 - blocks)) << 4) | (1 << index));
	memset(out + 1, ' ', 13);
	int off = index * 13; if (off < len) memcpy(out + 1, text + off, (size_t)(len - off < 13 ? len - off : 13));
}
static int near(int32_t a, int32_t b, int tol) { return abs(a - b) <= tol; }

// what the LSF's pieces in the LICH give the receiver (as m17.c puts them together)
static int lsf_meta(const uint8_t lsf[30], uint8_t meta[14], int *sub)
{
	uint8_t l[30];
	for (int cnt = 0; cnt < 6; cnt++) { uint8_t sym[192]; uint8_t d[16] = { 0 }; m17_frame_stream(sym, lsf, cnt, (uint16_t)cnt, d);
		int8_t p[184]; for (int k = 0; k < 184; k++) { int x = sym[8 + k]; p[k] = (int8_t)(x == 1 ? 3 : x == 0 ? 1 : x == 2 ? -1 : -3); }
		uint8_t lich[6], data[16]; uint16_t fn; if (!(m17_decode_stream(p, lich, &fn, data) & 2)) return 0; memcpy(l + 5 * cnt, lich, 5); }
	uint16_t c = m17_crc(l, 28); if (l[28] != (uint8_t)(c >> 8) || l[29] != (uint8_t)c) return 0;
	uint16_t type = (uint16_t)(l[12] << 8 | l[13]);
	if (type >> 3 & 3) return 0;
	*sub = type >> 5 & 3; memcpy(meta, l + 14, 14); return 1;
}

// a voice LSF with a META field and the TYPE subtype set, the CRC again (what the transmitter's LSF carries)
static void lsf_with_meta(uint8_t lsf[30], const char *src, const uint8_t meta[14], int sub)
{
	m17_lsf(lsf, src, "@ALL", 3);
	lsf[13] |= (uint8_t)(sub << 5); memcpy(lsf + 14, meta, 14);
	uint16_t c = m17_crc(lsf, 28); lsf[28] = (uint8_t)(c >> 8); lsf[29] = (uint8_t)c;
}

int main(void)
{
	uint8_t m[14]; m17_gnss_t g;
	// OpenRTX's: a point at sea (45 N 10 W), a handheld; Buenos Aires (south, west), mobile; the date line; altitude below sea level
	ortx_gnss(m, 45000000, -10000000, 12, 271, 40, 2);
	check("OpenRTX's: decoded", m17_gnss_decode(m, &g));
	check("  latitude 45.00000 N (to 1e-5)", near(g.lat_e5, 4500000, 1));
	check("  longitude 10.00000 W", near(g.lon_e5, -1000000, 2));
	check("  altitude 12 m, course 271, 40 km/h, handheld", g.alt_m == 12 && g.course == 271 && g.speed_kmh == 40 && g.type == 2);
	ortx_gnss(m, -34603700, -58381600, 25, 5, 100, 1);
	check("OpenRTX's: south and west", m17_gnss_decode(m, &g) && near(g.lat_e5, -3460370, 1) && near(g.lon_e5, -5838160, 2) && g.type == 1 && g.course == 5 && g.speed_kmh == 100);
	ortx_gnss(m, 89999900, 179999900, -100, 359, 0, 0);
	check("OpenRTX's: near the pole and the date line, -100 m", m17_gnss_decode(m, &g) && near(g.lat_e5, 8999990, 1) && near(g.lon_e5, 17999990, 2) && g.alt_m == -100 && g.course == 359);
	m[1] &= 0x7F;
	check("position flag off: no position", !m17_gnss_decode(m, &g));
	memset(m, 0, 14);
	check("all zero: no position", !m17_gnss_decode(m, &g));
	// ours, read back by the same rules (and by OpenRTX's: a Q1.23 coordinate of the same degrees)
	m17_gnss_t o = { 4040000, -3730000, 650, 123, 54, 2, 0 }, r;	// (at sea)
	m17_gnss_encode(m, &o);
	check("ours: read back", m17_gnss_decode(m, &r) && near(r.lat_e5, o.lat_e5, 1) && near(r.lon_e5, o.lon_e5, 2) && r.alt_m == 650 && r.course == 123 && r.speed_kmh == 54 && r.type == 2);
	{ int32_t la = (int32_t)((uint32_t)m[3] << 16 | m[4] << 8 | m[5]); if (la & 0x800000) la -= 0x1000000;
	  check("ours: OpenRTX's Q1.23 for 40.4 N", near(la, fixp(40400000, 90), 1)); }
	m17_gnss_t o2 = { -3460370, 15112000, -32768, -1, -1, 0, 0 };
	m17_gnss_encode(m, &o2);
	check("ours without altitude or speed: flags off", m17_gnss_decode(m, &r) && r.alt_m == -32768 && r.course == -1 && r.speed_kmh == -1 && (m[1] & 0x60) == 0);
	// texts: one block, two, four; blocks in any order; a block of another message starts again
	m17_text_t t; memset(&t, 0, sizeof t);
	ortx_text_block(m, "QRV 145.500", 0);
	check("text, one block", m17_text_add(&t, m) && !strcmp(t.text, "QRV 145.500"));
	const char *two = "N0CALL portable JJ00";
	uint8_t b0[14], b1[14]; ortx_text_block(b0, two, 0); ortx_text_block(b1, two, 1);
	check("text, two blocks: not whole after the first", !m17_text_add(&t, b0));
	check("  whole after the second", m17_text_add(&t, b1) && !strcmp(t.text, two));
	check("  the second first, then the first", !m17_text_add(&t, b1) && m17_text_add(&t, b0) && !strcmp(t.text, two));
	m17_text_add(&t, b0);
	check("  repeated, the text stays whole meanwhile", t.done && !strcmp(t.text, two));
	const char *four = "M17 on the DM-32 with WaveX, APRS+ firmware, hello!";
	int ok = 1; for (int i = 3; i >= 0; i--) { ortx_text_block(m, four, i); int w = m17_text_add(&t, m); if ((i == 0) != w) ok = 0; }
	check("text, four blocks, last to first", ok && !strcmp(t.text, four));
	m[0] = 0x35;			// a bit outside the mask
	check("a block whose bit is not in its mask: refused", !m17_text_add(&t, m));
	m[0] = 0x00;
	check("control byte 0 (an empty META): nothing", !m17_text_add(&t, m));
	// over the LSF (TYPE subtype 1, the CRC again: what the transmitter's LSF carries)
	uint8_t lsf[30]; m17_lsf(lsf, "N0CALL", "@ALL", 3);
	m17_gnss_encode(m, &o);
	lsf[13] |= 1 << 5; memcpy(lsf + 14, m, 14); { uint16_t c = m17_crc(lsf, 28); lsf[28] = (uint8_t)(c >> 8); lsf[29] = (uint8_t)c; }
	uint8_t got[14]; int sub = -1;
	check("over the LICH: subtype 1 and the META whole", lsf_meta(lsf, got, &sub) && sub == 1 && !memcmp(got, m, 14));
	check("  CAN still 3, voice", ((lsf[12] << 8 | lsf[13]) >> 7 & 15) == 3 && ((lsf[12] << 8 | lsf[13]) >> 1 & 3) == 2);
	// the LSF applied to the receiver's state: the GNSS subtype sets m17.gps, the text subtype m17_meta_text()
	memset(&m17, 0, sizeof m17);
	m17_lsf_apply_t(lsf);
	check("the LSF read: callsigns, CAN, lsf_ok", !strcmp(m17.src, "N0CALL") && !strcmp(m17.dst, "@ALL") && m17.can == 3 && m17.lsf_ok == 1);
	check("  the GNSS position and its sequence", m17.gps_seq == 1 && near(m17.gps.lat_e5, o.lat_e5, 1) && near(m17.gps.lon_e5, o.lon_e5, 2) && m17.gps.alt_m == 650 && m17.gps.course == 123 && m17.gps.speed_kmh == 54 && m17.gps.type == 2);
	check("  no text yet", !strcmp(m17_meta_text(), ""));
	uint8_t tl[30]; ortx_text_block(m, "QRV 145.500", 0); lsf_with_meta(tl, "N0CALL", m, 0);
	m17_lsf_apply_t(tl);
	check("the LSF read: the text subtype reads the text", !strcmp(m17_meta_text(), "QRV 145.500") && m17.gps_seq == 1);
	m17_lsf_apply_t(lsf);
	check("  a new GNSS LSF counts the sequence up", m17.gps_seq == 2 && !strcmp(m17_meta_text(), "QRV 145.500"));
	ortx_text_block(m, "HELLO", 0); lsf_with_meta(tl, "N1ABC", m, 0);
	m17_lsf_apply_t(tl);
	check("  a new callsign starts a new text", !strcmp(m17.src, "N1ABC") && !strcmp(m17_meta_text(), "HELLO") && m17.gps_seq == 2);
	check("  H1: a new callsign clears the old position", m17.gps.flags == 0);
	// no-fix META: subtype 1 with the position flag off never counts
	{ uint32_t seq0 = m17.gps_seq; uint8_t nf[30]; ortx_gnss(m, 0, 0, 0, 0, 0, 0); m[1] &= (uint8_t)~0x80;
	  lsf_with_meta(nf, "N1ABC", m, 1);
	  { uint16_t c = m17_crc(nf, 28); nf[28] = (uint8_t)(c >> 8); nf[29] = (uint8_t)c; }
	  m17_lsf_apply_t(nf);
	  check("  no-fix META: the sequence does not move", m17.gps_seq == seq0); }
	// M1: a new first block with the same block count restarts the text and clears done
	{ const char *first = "FIRST MESSAGE HERE";	// 18 chars: want 3
	uint8_t f0[14], f1[14]; ortx_text_block(f0, first, 0); ortx_text_block(f1, first, 1);
	m17_text_add(&t, f0);
	check("  M1: same count, done", m17_text_add(&t, f1) && !strcmp(t.text, first));
	const char *nm = "NEW MESSAGE HERE!";	// 17 chars: want 3, another message
	uint8_t n0[14], n1[14]; ortx_text_block(n0, nm, 0); ortx_text_block(n1, nm, 1);
	check("  M1: a new first block restarts the text", !m17_text_add(&t, n0) && !t.done);
	check("  M1: and the new message completes", m17_text_add(&t, n1) && !strcmp(t.text, nm)); }
	// M2: encrypted LSFs, subtype 2/3, adversarial bytes, the invalid marker, course > 359
	{ uint8_t el[30]; lsf_with_meta(el, "N1ABC", m, 0); el[13] |= 0x18;
	{ uint16_t c = m17_crc(el, 28); el[28] = (uint8_t)(c >> 8); el[29] = (uint8_t)c; }
	uint32_t seq = m17.gps_seq; int fl = m17.gps.flags; char keep[53]; strcpy(keep, m17_meta_text());
	m17_lsf_apply_t(el);
	check("  M2: an encrypted LSF changes nothing", m17.gps_seq == seq && m17.gps.flags == fl && !strcmp(m17_meta_text(), keep));
	lsf_with_meta(el, "N1ABC", m, 2);
	{ uint16_t c = m17_crc(el, 28); el[28] = (uint8_t)(c >> 8); el[29] = (uint8_t)c; }
	m17_lsf_apply_t(el);
	check("  M2: extended-callsign subtype changes nothing", m17.gps_seq == seq && m17.gps.flags == fl && !strcmp(m17_meta_text(), keep));
	lsf_with_meta(el, "N1ABC", m, 3);
	{ uint16_t c = m17_crc(el, 28); el[28] = (uint8_t)(c >> 8); el[29] = (uint8_t)c; }
	m17_lsf_apply_t(el);
	check("  M2: reserved subtype changes nothing", m17.gps_seq == seq && m17.gps.flags == fl && !strcmp(m17_meta_text(), keep)); }
	{ m17_text_t u; memset(&u, 0, sizeof u);
	uint8_t ab[14]; memset(ab, 0, 14); ab[0] = 0x11; ab[1] = 0x00; ab[2] = 0xFF; ab[3] = 0x80; ab[4] = 0x41; ab[5] = 0x7F;
	check("  M2: adversarial bytes map safely", m17_text_add(&u, ab) && u.text[0] == ' ' && u.text[1] == '?' && u.text[2] == '?' && u.text[3] == 'A' && u.text[4] == '?'); }
	m17_gnss_encode(m, &o); m[3] = 0x80; m[4] = 0; m[5] = 0;
	check("  M2: la == -0x800000: no position", !m17_gnss_decode(m, &g));
	m17_gnss_encode(m, &o); m[6] = 0x80; m[7] = 0; m[8] = 0;
	check("  M2: lo == -0x800000: no position", !m17_gnss_decode(m, &g));
	ortx_gnss(m, 45000000, -10000000, 12, 400, 50, 2);
	check("  M2: course 400: course and speed refused", m17_gnss_decode(m, &g) && g.course == -1 && g.speed_kmh == -1 && near(g.lat_e5, 4500000, 1));
	// L1: a valid (0,0) is a position
	{ m17_gnss_t z = { 0, 0, 0, 0, 0, 2, 0 }; m17_gnss_encode(m, &z);
	check("  L1: position (0,0) with the validity bit: a position", m17_gnss_decode(m, &g) && g.lat_e5 == 0 && g.lon_e5 == 0); }
	// L2: half units round, not truncate
	m17_gnss_encode(m, &o); m[9] = 0x03; m[10] = 0xE7; m[11] = 0x00; m[12] = 0x10;
	check("  L2: half units round (-0.5 m, +0.5 km/h)", m17_gnss_decode(m, &g) && g.alt_m == -1 && g.speed_kmh == 1);
	// H1: EOT and the 400 ms timeout drop a half-received text, but keep a finished text and position
	{ uint8_t p0[14]; ortx_text_block(p0, "PARTIAL BLOCK ONE TWO", 0); lsf_with_meta(tl, "N0CALL", p0, 0);
	m17_lsf_apply_t(tl);
	check("  H1: a partial text is not shown", !strcmp(m17_meta_text(), ""));
	m17_lsf_apply_t(lsf);	// N0CALL GNSS: the same station, a position, the text still partial
	check("  H1: the same station keeps position with a partial text", m17.gps.flags != 0 && !strcmp(m17_meta_text(), ""));
	m17_rx_end_t();	// EOT or the 400 ms timeout
	check("  H1: the ended call drops the partial text but keeps the position", !strcmp(m17_meta_text(), "") && m17.gps.flags != 0 && near(m17.gps.lat_e5, o.lat_e5, 1));
	{ uint8_t r1[14]; ortx_text_block(r1, "AFTER THE CALL ONE TWO", 1); lsf_with_meta(tl, "N0CALL", r1, 0);
	m17_lsf_apply_t(tl);	// a later block must not splice with the dropped partial
	check("  H1: no later block splices with the drop", !strcmp(m17_meta_text(), "")); } }
	{ const char *fin = "SAME STATION DONE!";	// 18 chars: want 3
	uint8_t q0[14], q1[14]; ortx_text_block(q0, fin, 0); ortx_text_block(q1, fin, 1);
	lsf_with_meta(tl, "N0CALL", q0, 0); m17_lsf_apply_t(tl);
	lsf_with_meta(tl, "N0CALL", q1, 0); m17_lsf_apply_t(tl);
	check("  H1: a finished text shows", !strcmp(m17_meta_text(), fin));
	m17_rx_end_t();
	check("  H1: the ended call keeps a finished text and position", !strcmp(m17_meta_text(), fin) && m17.gps.flags != 0 && near(m17.gps.lat_e5, o.lat_e5, 1)); }
	printf(fails ? "m17_meta_test: %d of %d failed\n" : "m17_meta_test: all %d passed\n", fails ? fails : n, n);
	return fails != 0;
}
