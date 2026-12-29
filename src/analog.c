// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: FM signalling, integer arithmetic.
//  DTMF decode: Goertzel at the eight tones over 205-sample blocks (25.6 ms); a digit is one low and one high tone
//  each well over the other tones of its group and over the block's energy share, twist within 8 dB, the same digit
//  in two blocks running, then a gap before the next.
//  MDC-1200 (format as in DM32-nxdn-p25's mdc1200.c): 1200 baud, mark 1200 Hz / space 1800 Hz differential; preamble
//  0x55, sync 07 09 2A 44 6F, 112 data bits interleaved 16 deep; 7 bytes (op, arg, unit, CRC-16 0x8408 inverted, 0)
//  and their parity (the bit and the bits 2, 5 and 6 before it).
//  Morse: the tone's envelope (the strongest of a few Goertzel bins) against a running floor; the dot length learns
//  from the marks; letters from a table.
#include "analog.h"
#include "mini.h"
#include "board.h"

an_heard_t an_heard;

// ---- Goertzel (Q14 coefficients: 2 cos(2 pi f / 8000)) ----
static int16_t coef(uint16_t f)
{
	static const struct { uint16_t f; int16_t c; } t[] = {
		{ 697, 27980 }, { 770, 26956 }, { 852, 25701 }, { 941, 24219 }, { 1209, 19073 }, { 1336, 16325 }, { 1477, 13085 }, { 1633, 9315 }, { 1200, 19261 }, { 1800, 5126 }, { 500, 30274 }, { 600, 29197 }, { 700, 27939 }, { 800, 26510 }, { 900, 24917 }, { 1000, 23170 }, { 1050, 22243 },
	};
	for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) if (t[i].f == f) return t[i].c;
	return 0;
}
typedef struct { int32_t s1, s2; int16_t c; } gz_t;
static inline void gz_step(gz_t *g, int32_t x) { int32_t s = x + (int32_t)(((int64_t)g->c * g->s1) >> 14) - g->s2; g->s2 = g->s1; g->s1 = s; }
static int64_t gz_pow(gz_t *g)
{
	int64_t a = g->s1, b = g->s2;
	int64_t p = a * a + b * b - ((a * b * g->c) >> 14);
	g->s1 = g->s2 = 0;
	return p < 0 ? 0 : p;
}

// ---- DTMF ----
static const uint16_t dt_f[8] = { 697, 770, 852, 941, 1209, 1336, 1477, 1633 };
static const char dt_key[4][4] = { { '1', '2', '3', 'A' }, { '4', '5', '6', 'B' }, { '7', '8', '9', 'C' }, { '*', '0', '#', 'D' } };
static gz_t dt[8];
static int dt_n, dt_ready;
static int64_t dt_e;
static char dt_last, dt_cand;
static int dt_gap;

int dtmf_pair(char key, uint16_t *low, uint16_t *high)
{
	for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++)
		if (dt_key[r][c] == key) { *low = dt_f[r]; *high = dt_f[4 + c]; return 1; }
	return 0;
}

static void dtmf_block(void)
{
	int64_t p[8];
	for (int i = 0; i < 8; i++) p[i] = gz_pow(&dt[i]);
	int lo = 0, hi = 4;
	for (int i = 1; i < 4; i++) if (p[i] > p[lo]) lo = i;
	for (int i = 5; i < 8; i++) if (p[i] > p[hi]) hi = i;
	int ok = p[lo] > 0 && p[hi] > 0;
	for (int i = 0; i < 4 && ok; i++) if (i != lo && p[i] * 8 > p[lo]) ok = 0;		// 9 dB over the rest of the group
	for (int i = 4; i < 8 && ok; i++) if (i != hi && p[i] * 8 > p[hi]) ok = 0;
	if (ok && (p[lo] > p[hi] * 6 || p[hi] > p[lo] * 6)) ok = 0;			// twist within ~8 dB
	// the two tones carry most of the block: their power against the energy (Goertzel power ~ N^2 A^2 / 4)
	if (ok && (p[lo] + p[hi]) * 4 < dt_e * 205) ok = 0;		// at least half of it
	char k = ok ? dt_key[lo][hi - 4] : 0;
	if (k && k == dt_cand) {
		if (k != dt_last) {
			int n = (int)strlen(an_heard.dtmf);
			if (n >= (int)sizeof an_heard.dtmf - 1) { memmove(an_heard.dtmf, an_heard.dtmf + 1, (size_t)n); n--; }
			an_heard.dtmf[n] = k; an_heard.dtmf[n + 1] = 0;
			an_heard.dtmf_count++; an_heard.seq++;
			dt_last = k;
		}
		dt_gap = 0;
	} else if (!k && ++dt_gap >= 2) dt_last = 0;					// a pause: the same digit may come again
	dt_cand = k;
}

// ---- MDC-1200 ----
static const uint8_t mdc_sync[5] = { 0x07, 0x09, 0x2A, 0x44, 0x6F };
static uint16_t mdc_crc(const uint8_t *p, int n)
{
	uint16_t c = 0;
	while (n--) { c ^= *p++; for (int i = 0; i < 8; i++) c = (uint16_t)((c >> 1) ^ ((c & 1) ? 0x8408u : 0)); }
	return (uint16_t)~c;
}
static void mdc_data(uint8_t op, uint8_t arg, uint16_t unit, uint8_t d[14])
{
	d[0] = op; d[1] = arg; d[2] = (uint8_t)(unit >> 8); d[3] = (uint8_t)unit;
	uint16_t c = mdc_crc(d, 4);
	d[4] = (uint8_t)c; d[5] = (uint8_t)(c >> 8); d[6] = 0;
	uint8_t sr = 0;
	for (int i = 0; i < 7; i++) {
		uint8_t par = 0;
		for (int j = 0; j < 8; j++) {
			sr = (uint8_t)((sr << 1) | ((d[i] >> j) & 1));
			par |= (uint8_t)(((sr ^ (sr >> 2) ^ (sr >> 5) ^ (sr >> 6)) & 1) << j);
		}
		d[7 + i] = par;
	}
}
static int il_pos(int n) { return (16 * n) % 112 + (16 * n) / 112; }	// bit n (low bit first) goes to air bit il_pos(n)
int mdc_tones(uint8_t op, uint8_t arg, uint16_t unit, uint8_t tones[26])
{
	uint8_t d[14], fr[26];
	mdc_data(op, arg, unit, d);
	memset(fr, 0, sizeof fr);
	for (int i = 0; i < 7; i++) fr[i] = 0x55;
	for (int i = 0; i < 5; i++) fr[7 + i] = mdc_sync[i];
	for (int n = 0; n < 112; n++) if ((d[n >> 3] >> (n & 7)) & 1) { int k = il_pos(n); fr[12 + (k >> 3)] |= (uint8_t)(0x80 >> (k & 7)); }
	memset(tones, 0, 26);
	int last = 1;
	for (int n = 0; n < 208; n++) {
		int bit = (fr[n >> 3] >> (7 - (n & 7))) & 1;
		if (bit == last) tones[n >> 3] |= (uint8_t)(1 << (n & 7));
		last = bit;
	}
	return 208;
}

// The receiver: mark and space energy over one bit's samples (sliding, I/Q against two tones), the difference low-
// passed; the bit clock locks to its zero crossings; each bit decided at the clock's middle. Differential: a mark
// bit repeats the last bit, a space flips it. The sync (or its complement) in the decoded stream starts a frame.
#define MDC_STEP ((int32_t)((1200LL << 24) / 8000))		// the bit clock: 2^24 a bit, this much a sample
static int32_t mi[7], mq[7], si[7], sq[7];		// the last 7 samples' products (one bit is 6.67 samples)
static int32_t smi, smq, ssi, ssq;
static int m_k, m_ph;					// oscillator phase (samples)
static int32_t m_clock, m_prev_d, m_acc;
static int m_last = 1;
static uint64_t m_shift;
static int m_collect, m_inv;
static uint8_t m_bits[14];
static int m_nb;
static const int16_t c12[20] = { 32767, 19260, -10126, -31163, -26509, 0, 26509, 31163, 10126, -19260, -32767, -19260, 10126, 31163, 26509, 0, -26509, -31163, -10126, 19260 };	// 1200 Hz: 20 samples = 3 cycles
static const int16_t s12[20] = { 0, 26509, 31163, 10126, -19260, -32767, -19260, 10126, 31163, 26509, 0, -26509, -31163, -10126, 19260, 32767, 19260, -10126, -31163, -26509 };
static const int16_t c18[40] = { 32767, 5126, -31163, -14876, 26509, 23170, -19260, -29196, 10126, 32364, 0, -32364, -10126, 29196, 19260, -23170, -26509, 14876, 31163, -5126, -32767, -5126, 31163, 14876, -26509, -23170, 19260, 29196, -10126, -32364, 0, 32364, 10126, -29196, -19260, 23170, 26509, -14876, -31163, 5126 };	// 1800 Hz: 40 samples = 9 cycles
static const int16_t s18[40] = { 0, 32364, 10126, -29196, -19260, 23170, 26509, -14876, -31163, 5126, 32767, 5126, -31163, -14876, 26509, 23170, -19260, -29196, 10126, 32364, 0, -32364, -10126, 29196, 19260, -23170, -26509, 14876, 31163, -5126, -32767, -5126, 31163, 14876, -26509, -23170, 19260, 29196, -10126, -32364 };

static void mdc_bit(int tone_mark)
{
	int bit = tone_mark ? m_last : !m_last;
	m_last = bit;
	if (m_collect) {
		int b = bit ^ m_inv;
		if (b) m_bits[m_nb >> 3] |= (uint8_t)(0x80 >> (m_nb & 7));
		if (++m_nb == 112) {
			m_collect = 0;
			uint8_t d[14] = { 0 };
			for (int n = 0; n < 112; n++) { int k = il_pos(n); if ((m_bits[k >> 3] >> (7 - (k & 7))) & 1) d[n >> 3] |= (uint8_t)(1 << (n & 7)); }
			uint16_t c = mdc_crc(d, 4);
			int good = d[4] == (uint8_t)c && d[5] == (uint8_t)(c >> 8);
			// one bit wrong in the six data bytes: the flip that makes the CRC and nearly all of the parity agree
			for (int f = 0; f < 48 && !good; f++) {
				uint8_t e[14];
				memcpy(e, d, 14);
				e[f >> 3] ^= (uint8_t)(1 << (f & 7));
				uint16_t ce = mdc_crc(e, 4);
				if (e[4] != (uint8_t)ce || e[5] != (uint8_t)(ce >> 8)) continue;
				uint8_t chk[14];
				mdc_data(e[0], e[1], (uint16_t)(e[2] << 8 | e[3]), chk);
				int bad = 0;
				for (int i = 7; i < 14; i++) for (uint8_t x = (uint8_t)(chk[i] ^ e[i]); x; x &= (uint8_t)(x - 1)) bad++;
				if (bad <= 4) { memcpy(d, e, 14); good = 1; }
			}
			if (good) {
				an_heard.mdc_op = d[0]; an_heard.mdc_arg = d[1]; an_heard.mdc_unit = (uint16_t)(d[2] << 8 | d[3]);
				an_heard.mdc_count++; an_heard.seq++;
			}
		}
		return;
	}
	m_shift = (m_shift << 1) | (uint64_t)bit;
	uint64_t w = m_shift & 0xFFFFFFFFFFull, s = 0x07092A446Full;
	int e0 = 0, e1 = 0;
	for (uint64_t x = w ^ s; x; x &= x - 1) e0++;
	for (uint64_t x = w ^ (s ^ 0xFFFFFFFFFFull); x; x &= x - 1) e1++;
	if (e0 <= 3 || e1 <= 3) { m_collect = 1; m_inv = e1 <= 3; m_nb = 0; memset(m_bits, 0, sizeof m_bits); }
}

static void mdc_sample(int32_t x)
{
	int k12 = m_k % 20, k18 = m_k % 40;
	m_k = (m_k + 1) % 40;
	int j = m_ph % 7;
	int32_t a = (x * c12[k12]) >> 15, b = (x * s12[k12]) >> 15, c = (x * c18[k18]) >> 15, d = (x * s18[k18]) >> 15;
	smi += a - mi[j]; smq += b - mq[j]; ssi += c - si[j]; ssq += d - sq[j];
	mi[j] = a; mq[j] = b; si[j] = c; sq[j] = d;
	m_ph++;
	int64_t pm = (int64_t)smi * smi + (int64_t)smq * smq, ps = (int64_t)ssi * ssi + (int64_t)ssq * ssq;
	// the mark share, -256 (space) .. 256 (mark); a tone change flips the state past +-64 (hysteresis)
	int32_t r = pm + ps > 0 ? (int32_t)((pm - ps) * 256 / (pm + ps)) : 0;
	m_acc += r;
	if ((m_prev_d >= 0 && r < -64) || (m_prev_d < 0 && r > 64)) {
		m_prev_d = r < 0 ? -1 : 1;
		// a change (late by half a bit in the energy window): put it at the clock's middle, so the clock's wrap
		// falls at the middle of the (late) bit
		m_clock -= (m_clock - (1 << 23)) / 6;
	}
	m_clock += MDC_STEP;
	if (m_clock >= (1 << 24)) {
		m_clock -= 1 << 24;
		mdc_bit(m_acc > 0);			// the bit's tone by the share summed over the bit
		m_acc = 0;
	}
}

// ---- Morse ----
static gz_t cw_g[6];
static int cw_n, cw_on, cw_len, cw_off, cw_dot = 6;	// lengths in 10 ms blocks; dot starts at 60 ms (20 WPM)
static int64_t cw_floor = 1, cw_peak = 1;
static char cw_sym[8]; static int cw_ns;
static const char *const morse = "ETIANMSURWDKGOHVF?L?PJBXCYZQ??54?3???2??+????16=/?????7???8?90";	// tree order
static void cw_letter(void)
{
	if (!cw_ns) return;
	int idx = 1;
	for (int i = 0; i < cw_ns; i++) idx = idx * 2 + (cw_sym[i] == '-');
	char ch = idx - 2 < 62 && idx >= 2 ? morse[idx - 2] : '?';
	cw_ns = 0;
	int n = (int)strlen(an_heard.cw);
	if (n >= (int)sizeof an_heard.cw - 1) { memmove(an_heard.cw, an_heard.cw + 1, (size_t)n); n--; }
	an_heard.cw[n] = ch; an_heard.cw[n + 1] = 0;
	an_heard.seq++;
}
static void cw_space(void)
{
	int n = (int)strlen(an_heard.cw);
	if (!n || an_heard.cw[n - 1] == ' ') return;
	if (n >= (int)sizeof an_heard.cw - 1) { memmove(an_heard.cw, an_heard.cw + 1, (size_t)n); n--; }
	an_heard.cw[n] = ' '; an_heard.cw[n + 1] = 0;
}
static void cw_block(void)	// every 80 samples (10 ms)
{
	int64_t best = 0;
	for (int i = 0; i < 6; i++) { int64_t p = gz_pow(&cw_g[i]); if (p > best) best = p; }
	if (best > cw_peak) cw_peak = best; else cw_peak -= cw_peak / 64;
	if (best < cw_floor) cw_floor = best; else cw_floor += (best - cw_floor) / 256 + 1;
	int on = best > cw_floor * 8 && best * 4 > cw_peak;
	if (on) {
		if (!cw_on && cw_off) {			// a gap ended: between letters (3 dots) or words (7)
			if (cw_off > 2 * cw_dot) cw_letter();
			if (cw_off > 5 * cw_dot) cw_space();
		}
		cw_on = 1; cw_len++; cw_off = 0;
	} else {
		if (cw_on) {				// a mark ended: dot or dash; the dot length follows the dots
			if (cw_len <= 2 * cw_dot) { if (cw_ns < 7) cw_sym[cw_ns++] = '.'; cw_dot = (cw_dot * 3 + cw_len) / 4; }
			else { if (cw_ns < 7) cw_sym[cw_ns++] = '-'; cw_dot = (cw_dot * 3 + cw_len / 3) / 4; }
			if (cw_dot < 2) cw_dot = 2;
			if (cw_dot > 30) cw_dot = 30;
			an_heard.cw_wpm = (uint16_t)(120 / cw_dot);	// 1.2 s / dot (ms) -> WPM, dot in 10 ms units
		}
		cw_on = 0; cw_len = 0;
		if (++cw_off == 3 * cw_dot + 1) cw_letter();
		if (cw_off == 7 * cw_dot + 1) cw_space();
	}
}

// ---- the 1050 Hz weather alert tone (1.1): how long it has been there without a break (ms) ----
static gz_t wa_g; static int wa_n; static int64_t wa_e; volatile uint32_t an_1050_ms;
static void wa_block(void)
{
	int64_t p = gz_pow(&wa_g);
	if (wa_e > 160LL * 200 * 200 && p * 4 > wa_e * 160) an_1050_ms += 20; else an_1050_ms = 0;	// a strong tone, mostly 1050 Hz
	wa_e = 0;
}
void an_samples(const int16_t *x, int n)
{
	if (!dt_ready) {
		for (int i = 0; i < 8; i++) dt[i].c = coef(dt_f[i]);
		static const uint16_t cf[6] = { 500, 600, 700, 800, 900, 1020 };
		for (int i = 0; i < 6; i++) cw_g[i].c = coef(cf[i]);
		wa_g.c = coef(1050);
		dt_ready = 1;
	}
	for (int i = 0; i < n; i++) {
		int32_t v = x[i] >> 2;
		for (int k = 0; k < 8; k++) gz_step(&dt[k], v);
		dt_e += (int64_t)v * v;
		if (++dt_n == 205) { dtmf_block(); dt_n = 0; dt_e = 0; }
		mdc_sample(v);
		for (int k = 0; k < 6; k++) gz_step(&cw_g[k], v);
		if (++cw_n == 80) { cw_block(); cw_n = 0; }
		gz_step(&wa_g, v); wa_e += (int64_t)v * v;
		if (++wa_n == 160) { wa_block(); wa_n = 0; }
	}
}

// ---- VOX ----
// 1.5: the microphone's level from channel 1 of the SoC's ADC, as the factory program's VOX
// reads it (board.c adc_poll; radio.c reads it every 10 ms while VOX is on). Until 1.4.1 VOX listened for the mic's
// PCM from the HR_C7000's codec, which on a test radio never keyed: in FM that PCM doesn't carry the mic
static volatile int vox_mic = -1;		// the last reading (0..1023), -1 none yet
static volatile uint32_t vox_reads;
void vox_level_in(int v) { vox_mic = v; vox_reads++; }
// the meter under Settings > FM > VOX: the last reading, or -1 when none came for 300 ms (VOX is off)
int vox_meter(void)
{
	static uint32_t seen, at;
	uint32_t now = board_ticks();
	if (vox_reads != seen) { seen = vox_reads; at = now; return vox_mic; }
	return now - at < 300u * TICK_MS ? vox_mic : -1;
}
// a level's threshold: the factory's for its levels 1, 2, 3, 5 and 8 (114, 134, 152, 159, 162, 165, 168, 171, 174)
int vox_thr(int level) { static const int16_t t[6] = { 0, 114, 134, 152, 162, 171 }; return t[level < 0 || level > 5 ? 0 : level]; }
// 1 while speech is on, with a hang time: keyed after 20 ms over the level's threshold (the factory: two readings in
// a row), let go after 1.2 s under it; while VOX transmits the threshold is 6 lower, so a voice that drops a little
// doesn't end the transmission. A reading older than 100 ms counts as quiet
int vox_keyed(int level, uint32_t ms, int tx)
{
	static int keyed; static uint32_t over_ms, under_ms, seen, stale_ms;
	if (!level) { keyed = 0; over_ms = under_ms = 0; return 0; }
	if (vox_reads != seen) { seen = vox_reads; stale_ms = 0; } else stale_ms += ms;
	int loud = stale_ms < 100 && vox_mic > vox_thr(level) - (tx ? 6 : 0);
	if (loud) { over_ms += ms; under_ms = 0; } else { under_ms += ms; over_ms = 0; }
	if (!keyed && over_ms >= 20) keyed = 1;
	if (keyed && under_ms >= 1200) keyed = 0;			// the hang time
	return keyed;
}

// Sweep item 10: a clear drops the decoders' state too, so a partial MDC frame or a candidate DTMF
// digit cannot complete or append after it.
void an_clear(void)
{
	// A clear and a new burst can both happen between two screen refreshes.
	uint32_t next = an_heard.seq + 1;
	memset(&an_heard, 0, sizeof an_heard);
	an_heard.seq = next;
	for (int i = 0; i < 8; i++) dt[i].s1 = dt[i].s2 = 0;
	dt_n = dt_ready = 0; dt_e = 0; dt_last = 0; dt_cand = 0; dt_gap = 0;
	smi = smq = ssi = ssq = 0; m_k = m_ph = 0; m_clock = m_prev_d = m_acc = 0;
	m_last = 1; m_shift = 0; m_collect = m_inv = 0; m_nb = 0;
	for (int i = 0; i < 6; i++) cw_g[i].s1 = cw_g[i].s2 = 0;
	cw_n = cw_on = cw_len = cw_off = 0; cw_dot = 6; cw_floor = 1; cw_peak = 1; cw_ns = 0;
	wa_g.s1 = wa_g.s2 = 0; wa_n = 0; wa_e = 0;
}
