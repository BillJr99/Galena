// SPDX-License-Identifier: GPL-3.0-or-later
// Tests/ships AIS: the AIS message fields (src/ais.c), the HDLC framing (src/hdlc.c) and the 9600 bit/s GMSK
// receiver (src/fsk9600.c) against made-up frames from a modulator, with noise, a carrier offset, a wrong CRC,
// every message type, and a cut and an overlong frame. Pure C on the PC: no board, no radio.
//
// The line carries NRZI levels: a data 0 toggles the level, a data 1 holds it. The flag 0x7E (data 01111110) is
// therefore the levels 00000001 after an idle level of 1.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../src/ais.h"
#include "../src/hdlc.h"
#include "../src/fsk9600.h"

static int fails, checks;
#define CHECK(c, m) do { checks++; if (!(c)) { printf("FAIL %s\n", m); fails++; } else printf("ok   %s\n", m); } while (0)

static uint32_t rng = 12345;
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static double noise(void) { double u = (rnd() + 1.0) / (4294967296.0 + 2.0), v = (rnd() + 1.0) / (4294967296.0 + 2.0); return sqrt(-2 * log(u)) * cos(6.283185307 * v); }

// ---- the message fields ----

static uint8_t msg[80];
static void put(uint32_t at, uint8_t n, uint32_t v)	// n bits, most significant first
{
	for (uint32_t i = at; i < at + n; i++) {
		uint32_t b = (v >> (at + n - 1 - i)) & 1u;
		if (b) msg[i / 8u] |= (uint8_t)(1u << (7u - i % 8u));
	}
}

static void text_put(uint32_t at, uint8_t chars, const char *s)
{
	for (uint8_t i = 0; i < chars; i++) {
		char c = s[i];
		uint8_t v;
		if (!c) break;
		v = c >= ' ' && c <= '?' ? (uint8_t)(c - ' ' + 32) : c >= '@' && c <= '_' ? (uint8_t)(c - '@') : 32;
		put(at + 6u * i, 6, v);
	}
}

static void hdr(uint8_t type, uint32_t mmsi) { memset(msg, 0, sizeof msg); put(0, 6, type); put(8, 30, mmsi); }

// ---- the line: NRZI levels ----

// The line carries NRZI levels: a data 0 toggles the level, a data 1 holds it. The encoder writes levels
// (hdlc_enc_t's put), so the flag 0x7E after an idle level of 1 is the levels 00000001.
static void flag_levels_from(uint8_t level, uint8_t out[8])
{
	for (int i = 0; i < 8; i++) {
		if (!((HDLC_FLAG >> (7 - i)) & 1u)) level ^= 1u;
		out[i] = level;
	}
}

// The closing flag's levels, from whatever level the frame's last bit left the line at
static void closing_flag_levels(const uint8_t *data, uint32_t nbits, uint8_t out[8])
{
	uint8_t level = (data[(nbits - 1) >> 3] >> ((nbits - 1) & 7u)) & 1u;
	flag_levels_from(level, out);
}

// The frame's data bits (with the FCS and the stuffing) from the encoder's levels
static int frame_data_bits(const uint8_t *lev, uint32_t n, uint8_t *out)
{
	uint8_t prev = 1;
	int nb = 0;
	for (uint32_t i = 0; i < n; i++) {
		out[nb++] = (uint8_t)(lev[i] == prev ? 1 : 0);
		prev = lev[i];
	}
	return nb;
}

// Emit data bits as levels from a given level
static int emit(const uint8_t *bits, int n, uint8_t level, uint8_t *out)
{
	for (int i = 0; i < n; i++) {
		if (!bits[i]) level ^= 1u;
		out[i] = level;
	}
	return level;
}

// ---- the air: GMSK BT 0.4, +/-2.4 kHz, the discriminator's 32 kHz samples ----
// The modeled radio of M17Forge's own host test (tests/host/data9600Test.c): a Gaussian FSK at 96 kHz complex,
// a carrier offset, noise, a 15 kHz channel filter, a limiter discriminator, then the tap's own low pass and rate.

#define AIR_FS		96000
#define AIR_SPB		10		// samples a bit at 96 kHz
#define AIR_RATE	32000

static int16_t *au;
static int cau;
static size_t air_line(const uint8_t *frame, size_t n, uint8_t *bits);
static size_t air_radio(const uint8_t *bits, size_t nb, double ebn0, double off_hz, double ppm, double gain, int16_t **out);

// The line's bits: the 24-bit lead-in, one opening flag, the frame, two closing flags
static size_t air_line(const uint8_t *frame, size_t n, uint8_t *bits)
{
	uint8_t buf[1024];
	hdlc_enc_t e;
	size_t k = 0;

	hdlc_enc_init(&e, buf, sizeof buf);
	for (int i = 0; i < 24; i++) bits[k++] = (uint8_t)((i / 2) & 1);	// 00110011... : a level change every 2nd bit
	e.level = bits[k - 1];
	hdlc_enc_flags(&e, 1);
	hdlc_enc_frame(&e, frame, n);
	hdlc_enc_flags(&e, 2);
	for (uint32_t i = 0; i < e.nbits; i++) bits[k++] = (uint8_t)((buf[i >> 3] >> (i & 7u)) & 1u);
	return k;
}

static size_t air_radio(const uint8_t *bits, size_t nb, double ebn0, double off_hz, double ppm, double gain, int16_t **out)
{
	size_t lead = 60, tail = 40, total = (lead + nb + tail) * AIR_SPB;
	double dev = 2400, bt = 0.4;
	double g[4 * AIR_SPB + 1], gs = 0, h[65], hs = 0, sigma = sqrt(log(2)) / (2 * 3.14159265 * bt) * AIR_SPB;
	double *i = calloc(total + 70, 8), *q = calloc(total + 70, 8), *d = calloc(total + 70, 8), ph = 0;
	double amp = sqrt(2.0 * pow(10, ebn0 / 10) / AIR_SPB);	// noise of unit variance a rail
	for (int k = 0; k <= 4 * AIR_SPB; k++) gs += g[k] = exp(-0.5 * ((k - 2 * AIR_SPB) / sigma) * ((k - 2 * AIR_SPB) / sigma));
	double fc = 7500.0 / AIR_FS;				// a 15 kHz wide channel filter
	for (int k = 0; k <= 64; k++) {
		double x = k - 32;
		hs += h[k] = (x == 0 ? 2 * fc : sin(2 * 3.14159265 * fc * x) / (3.14159265 * x)) * (0.54 + 0.46 * cos(3.14159265 * x / 32));
	}
	for (size_t t = 0; t < total; t++) {
		double f = 0;
		bool on = t >= lead * AIR_SPB && t < (lead + nb) * AIR_SPB;
		if (on) {
			for (int k = 0; k <= 4 * AIR_SPB; k++) {
				long b = ((long)(t - lead * AIR_SPB) - k + 2 * AIR_SPB);
				b = b < 0 ? 0 : b / AIR_SPB;
				if (b >= (long)nb) b = (long)nb - 1;
				f += g[k] / gs * (bits[b] ? 1 : -1);
			}
		}
		ph += 2 * 3.14159265 * (f * dev + off_hz) / AIR_FS;
		i[t] = (on ? amp * cos(ph) : 0) + noise();
		q[t] = (on ? amp * sin(ph) : 0) + noise();
	}
	double pi = 0, pq = 0;
	for (size_t t = 0; t < total; t++) {
		double a = 0, b = 0;
		for (int k = 0; k <= 64 && (size_t)k <= t; k++) { a += h[k] / hs * i[t - (size_t)k]; b += h[k] / hs * q[t - (size_t)k]; }
		d[t] = atan2(b * pi - a * pq, a * pi + b * pq) * AIR_FS / (2 * 3.14159265);	// Hz
		pi = a; pq = b;
	}
	// The tap: its own low pass (two poles) and rate
	double step = (double)AIR_FS / AIR_RATE * (1 + ppm * 1e-6), y1 = 0, y2 = 0, pos = 0;
	size_t m = 0;
	int16_t *o = malloc((size_t)(total / step + 4) * 2);
	for (size_t t = 0; t < total; t++) {
		double py = y2;
		y1 += 0.48 * (d[t] - y1);
		y2 += 0.48 * (y1 - y2);
		while (pos <= (double)t) {
			double v = (py + (y2 - py) * (pos - (double)t + 1)) * gain;
			o[m++] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
			pos += step;
		}
	}
	free(i); free(q); free(d);
	*out = o;
	return m;
}

static uint8_t lev[8192];
static uint8_t fbuf[80];
static size_t flen;
static int got;
static void sink(const uint8_t *f, size_t n, void *ctx)
{
	(void)ctx;
	if (n <= sizeof fbuf) { memcpy(fbuf, f, n); flen = n; got++; }
}

static int run_air(const uint8_t *frame, size_t n, double ebn0, double off_hz, double ppm)
{
	uint8_t bits[4096];
	int16_t *s;
	size_t nb, m;
	fsk9600_t d;
	got = 0; flen = 0;
	nb = air_line(frame, n, bits);
	m = air_radio(bits, nb, ebn0, off_hz, ppm, 2.0, &s);
	fsk9600_init(&d, AIR_RATE, sink, NULL);
	for (size_t at = 0; at < m; at += 100)		// as a tap gives them
		fsk9600_rx(&d, s + at, m - at < 100 ? m - at : 100);
	free(s);
	return got;
}

// One AIS burst as the line carries it: the 24-bit lead-in, the opening flag, the frame, the closing flag
static int ais_line(const uint8_t *frame, size_t n, uint8_t *line, uint8_t *data_out, uint32_t *data_n)
{
	uint8_t data[256], lv[256], fl[8];
	hdlc_enc_t e;
	hdlc_enc_init(&e, data, sizeof data);
	if (!hdlc_enc_frame(&e, frame, n))
		return 0;
	uint8_t last = 1;
	for (uint32_t i = 0; i < e.nbits; i++) {
		lv[i] = (data[i >> 3] >> (i & 7u)) & 1u;
		last = lv[i];
	}
	if (data_out) { memcpy(data_out, data, sizeof data); *data_n = e.nbits; }
	uint8_t db[256];
	int ndb = frame_data_bits(lv, e.nbits, db);
	int nl = 0;
	// the lead-in: 24 bits of 0,0,1,1,... (M17Forge's line_bits)
	uint8_t lead[24];
	for (int i = 0; i < 24; i++) lead[i] = (uint8_t)((i / 2) & 1);
	nl += emit(lead, 24, 1, line + nl);
	uint8_t l = line[nl - 1];
	flag_levels_from(l, fl);
	memcpy(line + nl, fl, 8); nl += 8;
	l = line[nl - 1];
	l = emit(db, ndb, l, line + nl); nl += ndb;
	flag_levels_from(l, fl);
	memcpy(line + nl, fl, 8); nl += 8;
	return nl;
}

int main(void)
{
	// ---- every message type ----
	hdr(1, 366999999u);
	put(38, 4, 4); put(50, 10, 511); put(61, 28, 0); put(89, 27, 0); put(116, 12, 898); put(128, 9, 200);
	{
		ais_msg_t m;
		CHECK(ais_parse(msg, 21, &m) && m.type == 1 && m.mmsi == 366999999u && m.status == 4, "a type 1 position report parses");
		CHECK(m.speed_x10 == 511 && m.course_x10 == 898 && m.heading == 200, "a type 1 speed, course and heading");
	}
	hdr(2, 366111111u);
	put(38, 4, 0); put(50, 10, 205); put(61, 28, 10860000); put(89, 27, 5430000); put(116, 12, 123); put(128, 9, 90);
	{
		ais_msg_t m;
		CHECK(ais_parse(msg, 21, &m) && m.mmsi == 366111111u, "a type 2 parses");
		CHECK((m.have & AIS_HAVE_POS) && m.lon_e6 == 18100000 && m.lat_e6 == 9050000, "a type 2 position: 1/10000 minute to micro-degrees");
		CHECK(m.speed_x10 == 205 && m.course_x10 == 123 && m.heading == 90, "a type 2 speed, course and heading");
	}
	hdr(3, 366222222u);
	put(38, 4, 8); put(50, 10, 1023); put(61, 28, 181 * 600000); put(89, 27, 91 * 600000); put(116, 12, 3600); put(128, 9, 511);
	{
		ais_msg_t m;
		CHECK(ais_parse(msg, 21, &m), "a type 3 parses");
		CHECK(!(m.have & AIS_HAVE_POS), "a type 3's 181/91 degree position is not available");
		CHECK(m.speed_x10 == AIS_SPEED_NONE && m.course_x10 == AIS_COURSE_NONE && m.heading == AIS_HEADING_NONE, "a type 3's unknown speed, course and heading");
	}
	hdr(4, 366333333u);
	put(79, 28, 10860000); put(107, 27, 5430000);
	{
		ais_msg_t m;
		CHECK(ais_parse(msg, 21, &m) && (m.have & AIS_HAVE_POS), "a type 4 base station position");
	}
	hdr(5, 366444444u);
	text_put(112, 20, "TEST SHIP"); put(232, 8, 60); text_put(302, 20, "PHILADELPHIA");
	{
		ais_msg_t m;
		CHECK(ais_parse(msg, 53, &m) && !strcmp(m.name, "TEST SHIP") && !strcmp(m.dest, "PHILADELPHIA") && m.ship_type == 60, "a type 5 name, type and destination");
	}
	hdr(18, 366555555u);
	put(46, 10, 120); put(57, 28, 10860000); put(85, 27, 5430000); put(112, 12, 450); put(124, 9, 270);
	{
		ais_msg_t m;
		CHECK(ais_parse(msg, 21, &m) && m.speed_x10 == 120 && m.course_x10 == 450 && m.heading == 270, "a type 18 class B position report");
	}
	hdr(19, 366666666u);
	put(46, 10, 50); put(57, 28, 10860000); put(85, 27, 5430000); put(112, 12, 90); put(124, 9, 180);
	text_put(143, 20, "CLASS B"); put(263, 8, 36);
	{
		ais_msg_t m;
		CHECK(ais_parse(msg, 39, &m) && !strcmp(m.name, "CLASS B") && m.ship_type == 36, "a type 19 class B position report with its name");
	}
	hdr(21, 366777777u);
	put(38, 5, 3); text_put(43, 20, "BUOY"); put(164, 28, 10860000); put(192, 27, 5430000);
	{
		ais_msg_t m;
		CHECK(ais_parse(msg, 34, &m) && m.ship_type == 3 && !strcmp(m.name, "BUOY") && (m.have & AIS_HAVE_POS), "a type 21 aid to navigation");
	}
	hdr(24, 366888888u);
	put(38, 2, 0); text_put(40, 20, "STATIC");
	{
		ais_msg_t m;
		CHECK(ais_parse(msg, 20, &m) && !strcmp(m.name, "STATIC"), "a type 24 part A name");
	}
	hdr(24, 366900001u);
	put(38, 2, 1); put(40, 8, 50); put(90, 42, 0);
	{
		ais_msg_t m;
		CHECK(ais_parse(msg, 20, &m) && m.ship_type == 50, "a type 24 part B type");
	}
	hdr(27, 366900002u);
	{
		ais_msg_t m;
		CHECK(ais_parse(msg, 21, &m) && m.type == 27 && m.mmsi == 366900002u, "a type 27 heard: the MMSI and the number");
	}
	hdr(0, 366900003u);
	CHECK(!ais_parse(msg, 21, &(ais_msg_t){0}), "a type 0 is not a message");
	hdr(1, 0);
	CHECK(!ais_parse(msg, 21, &(ais_msg_t){0}), "an MMSI of 0 is not a message");
	hdr(5, 366444445u);
	CHECK(!ais_parse(msg, 21, &(ais_msg_t){0}), "a type 5 shorter than 422 bits is refused");
	hdr(5, 366444446u);
	CHECK(ais_parse(msg, AIS_MSG_MAX, &(ais_msg_t){0}), "a type 5 of the longest length parses");
	hdr(1, 366900004u);
	CHECK(!ais_parse(msg, AIS_MSG_MAX + 1, &(ais_msg_t){0}), "a frame past AIS_MSG_MAX is refused");

	// ---- the AIVDM sentence ----
	{
		hdr(1, 366999999u);
		char s[AIS_SENTENCE_MAX];
		size_t n = ais_sentence(msg, 21, 'A', 0, 0, s);
		uint8_t sum = 0;
		for (size_t i = 1; s[i] && s[i] != '*'; i++) sum ^= (uint8_t)s[i];
		CHECK(n > 7 && !strncmp(s, "!AIVDM,1,1,,A,", 14), "the sentence's head");
		{
			char hex[3] = { s[n - 2], s[n - 1], 0 };
			CHECK((uint8_t)strtol(hex, 0, 16) == sum, "the sentence's checksum");
		}
		CHECK(ais_sentence(msg, 53, 'B', 3, 0, s) > 0, "a type 5 splits into two sentences");
		CHECK(ais_sentence(msg, 53, 'B', 3, 1, s) > 0, "its second part");
		CHECK(ais_sentence(msg, 53, 'B', 3, 2, s) == 0, "no third part");
	}

	// ---- HDLC ----
	{
		uint8_t data[64], fl[8], lc[8];
		hdlc_enc_t e;
		hdlc_enc_init(&e, data, sizeof data);
		hdr(1, 366999999u);
		CHECK(hdlc_enc_frame(&e, msg, 21), "a frame encodes");
		flag_levels_from(1, fl);
		hdlc_dec_t d;
		hdlc_dec_init(&d);
		int flag = 0;
		for (int i = 0; i < 8; i++) flag |= hdlc_dec_bit(&d, fl[i]);
		CHECK(flag == 0 && d.in_frame, "an opening flag is read");
		size_t got0 = 0;
		for (uint32_t i = 0; i < e.nbits; i++) {
			size_t n = hdlc_dec_bit(&d, (data[i >> 3] >> (i & 7u)) & 1u);
			if (n) got0 = n;
		}
		closing_flag_levels(data, e.nbits, lc);
		size_t cl = 0;
		for (int i = 0; i < 8; i++) { size_t n = hdlc_dec_bit(&d, lc[i]); if (n) cl = n; }
		CHECK(cl == 21, "the closing flag ends the frame");
		CHECK(got0 == 0, "the frame comes back at the closing flag, not before");
		hdlc_dec_init(&d);
		for (int i = 0; i < 8; i++) hdlc_dec_bit(&d, fl[i]);
		data[3] ^= 0x5A;					// a bit wrong
		size_t bad_n = 0;
		for (uint32_t i = 0; i < e.nbits; i++) { size_t n = hdlc_dec_bit(&d, (data[i >> 3] >> (i & 7u)) & 1u); if (n) bad_n = n; }
		closing_flag_levels(data, e.nbits, lc);
		for (int i = 0; i < 8; i++) { size_t n = hdlc_dec_bit(&d, lc[i]); if (n) bad_n = 1; }
		CHECK(bad_n == 0 && d.fcs_errors == 1, "a wrong CRC is refused");
		hdlc_dec_init(&d);
		for (int i = 0; i < 8; i++) hdlc_dec_bit(&d, fl[i]);
		for (int k = 0; k < 12; k++) hdlc_dec_bit(&d, 1);	// a cut frame
		CHECK(hdlc_dec_bit(&d, 0) == 0 && d.aborts == 1, "a cut frame aborts");
	}

	// ---- the 9600 bit/s GMSK receiver ----
	{
		hdr(1, 366999999u);
		CHECK(run_air(msg, 21, 25, 0, 0) == 1 && flen == 21, "a clean frame is received whole");
		CHECK(run_air(msg, 21, 18, 0, 0) == 1, "the same frame at 18 dB");
		CHECK(run_air(msg, 21, 25, 600, 0) >= 1, "a carrier 600 Hz off");
		CHECK(run_air(msg, 21, 25, 0, 200) >= 1, "a sender 200 ppm off");
		CHECK(run_air(msg, 21, 25, -600, -200) >= 1, "a carrier -600 Hz and -200 ppm off");
		// one bit of the frame turned over: the FCS fails
		msg[5] ^= 0x01;
		CHECK(run_air(msg, 21, 25, 0, 0) == 0, "a wrong CRC is refused on the air");
		msg[5] ^= 0x01;
		// a cut frame: the tail ends early
		{
			uint8_t bits[4096];
			size_t nb = air_line(msg, 21, bits);
			int16_t *sa;
			size_t m = air_radio(bits, nb - 100, 25, 0, 0, 2.0, &sa);
			fsk9600_t d;
			got = 0; flen = 0;
			fsk9600_init(&d, AIR_RATE, sink, NULL);
			for (size_t at = 0; at < m; at += 100) fsk9600_rx(&d, sa + at, m - at < 100 ? m - at : 100);
			free(sa);
			CHECK(got == 0, "a cut frame is refused");
		}
		{
			// an overlong frame: 1600 bits of alternating levels after the opening flag
			uint8_t bits[4096];
			size_t nb = air_line(msg, 21, bits);
			int16_t *sa;
			// the line's first 24+8+21*8+8 bits are the burst; replace the frame with a long one
			(void)nb;
			memset(bits, 0, sizeof bits);
			size_t k = 0;
			for (int i = 0; i < 24; i++) bits[k++] = (uint8_t)((i / 2) & 1);
			for (int i = 0; i < 8; i++) bits[k++] = (uint8_t)((HDLC_FLAG >> (7 - i)) & 1u ? 1 : 1);
			for (int i = 0; i < 1600; i++) bits[k++] = (uint8_t)(i & 1);
			size_t m = air_radio(bits, k, 25, 0, 0, 2.0, &sa);
			fsk9600_t d;
			got = 0; flen = 0;
			fsk9600_init(&d, AIR_RATE, sink, NULL);
			for (size_t at = 0; at < m; at += 100) fsk9600_rx(&d, sa + at, m - at < 100 ? m - at : 100);
			free(sa);
			CHECK(got == 0, "an overlong frame is refused");
		}
		{
			// noise alone: a random line
			uint8_t bits[4096];
			size_t k = 0;
			for (int i = 0; i < 2048; i++) bits[k++] = (uint8_t)(rnd() & 1);
			int16_t *sa;
			size_t m = air_radio(bits, k, 0, 0, 0, 0.2, &sa);
			fsk9600_t d;
			got = 0; flen = 0;
			fsk9600_init(&d, AIR_RATE, sink, NULL);
			for (size_t at = 0; at < m; at += 100) fsk9600_rx(&d, sa + at, m - at < 100 ? m - at : 100);
			free(sa);
			CHECK(got == 0, "noise alone gives no frame");
		}
	}

	printf("%d checks, %d failed\n", checks, fails);
	return fails != 0;
}
