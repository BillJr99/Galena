// Host test (WaveX 1.7, PR65 wired): the per-channel transmit fields reach the encoder and are decoded by
// our own receivers. Three cases per mode: the channel's TX field set, the TX field "Same" so the channel's
// receive value goes out, and the VFO (no channel) so the radio setting goes out. The wildcard receive
// values (P25 NAC F7E, NXDN RAN 0) with TX "Same" fall back to the setting and never go on the air; an
// explicit TX field of the same value does. Limits NAC 0x000 / 0xFFF and RAN 0 / 63. Both NXDN rates.
// No radio, no flash, nothing keys a transmitter.
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "chmode.h"
#include "p25tx.h"
#include "p25fec.h"
#include "p25.h"
#include "nxdntx.h"
#include "nxdnfec.h"
#include "nxdn.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static uint32_t tk;
uint32_t board_ticks(void) { return tk; }

// what the decoders need around them
int (*voice_gate)(void);
static int vout;
void voice_out(const int16_t *p) { (void)p; vout++; }
int voice_room(void) { return 1; }
void voice_idle_check(void) {}
void imbe_decode(const int16_t *f, int16_t *p) { (void)f; (void)p; }
void imbe_init(void) {}
uint32_t rf_rx_max(void) { return 0xFFFFFFFFu; }

static chan_t mk(int mode)
{
	chan_t c; memset(&c, 0, sizeof c);
	c.digital = (uint8_t)mode;
	c.rx = c.tx = 441000000;
	c.cc = 1; c.ts = 1; c.group = 1;
	return c;
}

static void unpack(uint8_t *sym, int *ns, int cap, const uint8_t chunk[36])
{
	for (int i = 0; i < 36; i++) for (int j = 0; j < 4; j++)
		if (*ns < cap) sym[(*ns)++] = (uint8_t)((chunk[i] >> (6 - 2 * j)) & 3);
}

// Pulls the 396-symbol header out of the P25 transmitter and reads the 64-bit NID field back, the way
// src/p25tx.c put it there (unit_begin's fec_nid at information bits 48..111).
static uint64_t p25_nid_on_air(uint16_t nac)
{
	p25tx_cfg_t c = { nac, 31672, 2321234, 1, 2 };
	p25tx_start(&c);
	uint8_t sym[288]; int ns = 0; uint8_t chunk[36];
	while (ns < 288) { int r = p25tx_chunk(chunk); if (!r) break;	// 1 or 2
		unpack(sym, &ns, 288, chunk); }
	CHECK(ns >= 112, "P25 header symbols collected: %d", ns);
	uint64_t nid = 0;
	for (int i = 0; i < 64; i++) {
		int ii = 48 + i, k = ii >> 1;
		int j = 2 * (k + k / 35) + (ii & 1);		// src/p25tx.c air_bit()
		int bit = (sym[j >> 1] >> (1 - (j & 1))) & 1;
		nid = nid << 1 | (uint64_t)bit;
	}
	return nid;
}

// Pulls the first NXDN frame out of the transmitter (the preamble repeats each symbol at 4800) and reads
// the SACCH's RAN back with the firmware's own decoder. Returns -1 when the CRC does not check.
static int nxdn_ran_on_air(int ran, int rate9600)
{
	nxdntx_cfg_t c = { 4321, 91, 1, (uint8_t)ran, (uint8_t)rate9600 };
	nxdntx_start(&c);
	nxdntx_poll();						// a slow main loop still queues the next frame
	int rep = rate9600 ? 1 : 2, need = 24 * rep + 192 * rep;
	uint8_t q[900]; int ns = 0; uint8_t chunk[36];
	while (ns < need) { int r = nxdntx_chunk(chunk); if (!r) break; unpack(q, &ns, 900, chunk); }
	CHECK(ns >= need, "NXDN%s frame symbols collected: %d of %d", rate9600 ? "96" : "", ns, need);
	uint8_t f[192];
	for (int k = 0; k < 192; k++) f[k] = q[24 * rep + k * rep];
	uint8_t out[4];
	if (nx_sacch_get(f, out)) return -1;
	return out[0] & 0x3F;
}

// ---- the whole transmission through our own receivers ----

static double gauss(void)
{
	static unsigned rnd = 1;
	double s = 0;
	for (int i = 0; i < 12; i++) { rnd = rnd * 1103515245u + 12345u; s += (rnd >> 16) / 65536.0; }
	return s - 6;
}

// NXDN's transmitter shaping (root raised cosine, alpha 0.2) as tests/dig_air_test.c has it, taken as
// the discriminator output the demodulator wants: 4800 symbols/s sampled at 8 kHz, deviation scaled
// per rate. This is the whole 4800 symbol stream, last frame included.
static double rrc_a(double t, double a)
{
	if (fabs(t) < 1e-9) return 1 - a + 4 * a / M_PI;
	if (fabs(fabs(t) - 1 / (4 * a)) < 1e-9)
		return a / sqrt(2) * ((1 + 2 / M_PI) * sin(M_PI / (4 * a)) + (1 - 2 / M_PI) * cos(M_PI / (4 * a)));
	return (sin(M_PI * t * (1 - a)) + 4 * a * t * cos(M_PI * t * (1 + a))) / (M_PI * t * (1 - 16 * a * a * t * t));
}
static int nxdn_audio_from_syms(const uint8_t *sym, int ns, int rate9600, int16_t *au, int cap)
{
	int na = (int)((long)ns * 8000 / 4800);
	if (na > cap) na = cap;
	double dev = rate9600 ? 800.0 : 350.0;
	for (int n = 0; n < na; n++) {
		double t = n * 4800.0 / 8000.0;
		int k0 = (int)t;
		double f = 0;
		for (int k = k0 - 8; k <= k0 + 8; k++) {
			if (k < 0 || k >= ns) continue;
			int d = sym[k];
			double v = d == 1 ? 3 : d == 0 ? 1 : d == 2 ? -1 : -3;
			f += v * rrc_a(t - k, 0.2);
		}
		au[n] = (int16_t)(f * dev * 4 + gauss() * 300);
	}
	return na;
}

// P25's C4FM shaping, as tests/p25_air_test.c has it: the raised cosine (alpha 0.2) times the shaping filter,
// so the receiver's integrate-and-dump over a symbol gives the raised cosine back. The 48 kHz shaped
// deviation is decimated by six to the 8 kHz the demodulator wants.
static double rc(double t)
{
	double a = 0.2; if (fabs(t) < 1e-9) return 1;
	double d = 1 - 4 * a * a * t * t;
	if (fabs(d) < 1e-9) return M_PI / 4 * sin(M_PI * t) / (M_PI * t);
	return sin(M_PI * t) / (M_PI * t) * cos(M_PI * a * t) / d;
}
static double c4fm[81];
static void c4fm_make(void)
{
	for (int k = 0; k <= 80; k++) {
		double t = (k - 40) / 10.0 / 4800.0, h = 0, df = 0.5;
		for (double f = df / 2; f < 2880; f += df) {
			double H = f < 1920 ? 1 : 0.5 * (1 + cos(M_PI * (f - 1920) / 960)), x = M_PI * f / 4800;
			h += H * x / sin(x) * cos(2 * M_PI * f * t) * df;
		}
		c4fm[k] = h;
	}
	double a = 0; for (int k = 35; k <= 45; k++) a += (k == 35 || k == 45 ? 0.5 : 1) * c4fm[k]; a /= 10;
	for (int k = 0; k <= 80; k++) c4fm[k] /= a;
}
static double c4fm_pulse(double t)
{
	double x = t * 10 + 40; int i = (int)floor(x); if (i < 0 || i >= 80) return 0;
	return c4fm[i] + (x - i) * (c4fm[i + 1] - c4fm[i]);
}
static int p25_audio_from_syms(const uint8_t *sym, int ns, int16_t *au, int cap)
{
	c4fm_make();
	static double hist[8]; memset(hist, 0, sizeof hist);
	long m = 0; int na = 0;
	for (int k = 0; k < ns && na < cap; k++) {
		int d = sym[k];
		double lvl = d == 1 ? 3 : d == 0 ? 1 : d == 2 ? -1 : -3;
		for (int j = 0; j < 7; j++) hist[j] = hist[j + 1];
		hist[7] = lvl * 600.0;
		for (int s = 0; s < 10; s++) {
			double f = 0; for (int j = 0; j < 8; j++) f += hist[j] * c4fm_pulse(s / 10.0 + (3.5 - j));
			if (m++ % 6 == 0) au[na++] = (int16_t)(f * 4 + gauss() * 300);
		}
	}
	return na;
}

// One whole P25 call from the encoder, through src/p25.c, terminator included. Returns the received NAC.
static uint16_t p25_nac_through(uint16_t nac)
{
	static int16_t pcm[160]; static uint8_t sym[200000]; static int16_t au[1000000];
	p25_start();
	p25tx_cfg_t c = { nac, 31672, 2321234, 1, 2 };
	p25tx_start(&c);
	int ns = 0; uint8_t chunk[36];
	for (int f = 0; f < 100; f++) {				// 2 s of voice
		p25tx_pcm(pcm, 160); if (f == 99) p25tx_stop();
		for (int k = 0; k < 3; k++) p25tx_poll();
		// p25tx_chunk refills a short queue from the main loop (the 1.4 rescue), so a host drain must
		// take a bounded number of slots rather than loop until the queue is empty.
		int r, nch = 0;
		while (nch++ < 12 && (r = p25tx_chunk(chunk))) { unpack(sym, &ns, 200000, chunk); if (r == 2) break; }
	}
	for (int k = 0; k < 40; k++) { p25tx_poll(); int r; while ((r = p25tx_chunk(chunk))) { unpack(sym, &ns, 200000, chunk); if (r == 2) break; } }
	int na = p25_audio_from_syms(sym, ns, au, 1000000);
	for (int n = 0; n < na; n += 80) { p25_samples(au + n, na - n < 80 ? na - n : 80); tk += 840000; p25_poll(); }
	CHECK(p25.frames > 0, "P25 NAC %03X: frames decoded", nac);
	return p25.nac;
}

// One whole NXDN call, through src/nxdn.c, last frame (TX_REL) included. Returns the received RAN.
static int nxdn_ran_through(int ran, int rate9600)
{
	static int16_t pcm[160]; static uint8_t sym[200000]; static int16_t au[1000000];
	nxdn_start_rate(rate9600);
	nxdntx_cfg_t c = { 1234, 31672, 1, (uint8_t)ran, (uint8_t)rate9600 };
	nxdntx_start(&c);
	int ns = 0; uint8_t chunk[36];
	for (int f = 0; f < 100; f++) {
		nxdntx_pcm(pcm, 160); if (f == 99) nxdntx_stop();
		for (int k = 0; k < 3; k++) nxdntx_poll();
		int r; while ((r = nxdntx_chunk(chunk))) { unpack(sym, &ns, 200000, chunk); if (r == 2) break; }
	}
	for (int k = 0; k < 40; k++) { nxdntx_poll(); int r; while ((r = nxdntx_chunk(chunk))) { unpack(sym, &ns, 200000, chunk); if (r == 2) break; } }
	int na = nxdn_audio_from_syms(sym, ns, rate9600, au, 1000000);
	for (int n = 0; n < na; n += 80) { nxdn_samples(au + n, na - n < 80 ? na - n : 80); tk += 840000; nxdn_poll(); }
	CHECK(nxdn.frames > 0, "NXDN%s RAN %d: frames decoded", rate9600 ? "96" : "", ran);
	return nxdn.ran;
}

int main(void)
{
	const int SET = 0x293;		// the radio setting, as saved.v[] holds it

	// ---- P25 selection: what chm_nac_send picks ----
	chan_t p = mk(CHM_P25);
	chm_set_nac_rx(&p, SET); chm_set_nac_tx(&p, 0x321);
	CHECK(chm_nac_send(&p, SET) == 0x321, "P25: a set TX NAC is sent");
	chm_set_nac_tx(&p, -1);		// "Same": the channel's own receive NAC
	CHECK(chm_nac_send(&p, 0x111) == SET, "P25: Same sends the channel RX NAC");
	chm_set_nac_rx(&p, 0xF7E);	// receive Any with Same: never the wildcard, the setting
	CHECK(chm_nac_send(&p, SET) == SET, "P25: Same on a receive Any sends the setting");
	chm_set_nac_tx(&p, 0xF7E);	// an explicit TX NAC of its own, even the wildcard, is sent
	CHECK(chm_nac_send(&p, SET) == 0xF7E, "P25: an explicit TX NAC is sent");
	chan_t old = mk(CHM_P25);	// an unmarked record: neither field, the setting
	CHECK(chm_nac_send(&old, SET) == SET, "P25: an old channel sends the setting");
	CHECK(chm_nac_send(0, SET) == SET, "P25: the VFO sends the setting");

	// ---- NXDN selection: what chm_ran_send picks (real RAN 0..63, no +1) ----
	for (int rate = 0; rate <= 1; rate++) {
		const char *nm = rate ? "NXDN96" : "NXDN";
		chan_t n = mk(rate ? CHM_NXDN96 : CHM_NXDN);
		chm_set_ran_rx(&n, 5); chm_set_ran_tx(&n, 9);
		CHECK(chm_ran_send(&n, 1) == 9, "%s: a set TX RAN is sent", nm);
		chm_set_ran_tx(&n, -1);
		CHECK(chm_ran_send(&n, 40) == 5, "%s: Same sends the channel RX RAN", nm);
		chm_set_ran_rx(&n, 0);	// receive Any with Same: never the wildcard, the setting
		CHECK(chm_ran_send(&n, 40) == 40, "%s: Same on a receive Any sends the setting", nm);
		chm_set_ran_tx(&n, 0);	// an explicit TX RAN 0 is sent
		CHECK(chm_ran_send(&n, 40) == 0, "%s: an explicit TX RAN 0 is sent", nm);
		chm_set_ran_tx(&n, 63);
		CHECK(chm_ran_send(&n, 1) == 63, "%s: TX RAN 63 is sent as 63, not wrapped", nm);
		chan_t oldn = mk(rate ? CHM_NXDN96 : CHM_NXDN);
		CHECK(chm_ran_send(&oldn, 40) == 40, "%s: an old channel sends the setting", nm);
		CHECK(chm_ran_send(0, 40) == 40, "%s: the VFO sends the setting", nm);
	}

	// ---- the encoded frame carries the selected value ----
	chan_t p2 = mk(CHM_P25); chm_set_nac_rx(&p2, SET); chm_set_nac_tx(&p2, 0x321);
	CHECK(p25_nid_on_air(chm_nac_send(&p2, SET)) == fec_nid(0x321, 0), "P25 frame: TX NAC");
	for (int i = 0; i < 2; i++) {
		int ran = i ? 63 : 0;
		CHECK(nxdn_ran_on_air(chm_ran_send(0, ran), i) == ran, "NXDN%s frame: RAN %d", i ? "96" : "", ran);
	}

	// ---- the whole transmission, last frame included, through our receivers ----
	CHECK(p25_nac_through(0x000) == 0x000, "P25 air: NAC 0 comes back");
	CHECK(p25_nac_through(0xFFF) == 0xFFF, "P25 air: NAC FFF comes back");
	CHECK(p25_nac_through(SET) == SET, "P25 air: NAC 293 comes back");
	for (int rate = 0; rate <= 1; rate++) {
		CHECK(nxdn_ran_through(0, rate) == 0, "NXDN%s air: RAN 0 comes back", rate ? "96" : "");
		CHECK(nxdn_ran_through(63, rate) == 63, "NXDN%s air: RAN 63 comes back", rate ? "96" : "");
		CHECK(nxdn_ran_through(9, rate) == 9, "NXDN%s air: RAN 9 comes back", rate ? "96" : "");
	}

	printf("chtx_test: %s\n", fails ? "FAILED" : "all checks passed");
	return fails != 0;
}
