// SPDX-License-Identifier: GPL-3.0-or-later
// 1.7 receive gate, YSF: the guard sits before both voice paths (DN on aq, VW on iq), so a
// channel that keeps a call from the speaker plays nothing on either. This includes ysf.c
// and injects one frame into each queue, so both paths run without a transmitter.
// Built twice: weak (no gate: both play) and -DGATE_DROP (a strong gate that blocks: neither plays).
#include <stdio.h>
#include <string.h>
#include "../src/ysf.c"

int (*voice_gate)(void);		// null: a decoder on its own plays everything
static int gate_block(void) { return 0; }
int voice_room(void) { return 1; }
static int outs;
void voice_out(const int16_t *p) { (void)p; outs++; }
void voice_idle_check(void) {}
#ifdef VOICE_AMBE	// (without: the stand-ins of digivoice.h, as the radio has them)
void codec_decode(const uint8_t *bits, int16_t *pcm) { (void)bits; memset(pcm, 0, 320); }
int codec_ready(void) { return 1; }
#endif
void imbe_init(void) {}
void imbe_decode(int16_t *v, int16_t *pcm) { (void)v; memset(pcm, 0, 320); }
void fsk4_start(const fsk4_cfg_t *c) { (void)c; }
void fsk4_samples(const int16_t *x, int n) { (void)x; (void)n; }
int fsk4_locked(void) { return 1; }
int p25_codeword_vector(const uint8_t *cw, int16_t *v, int *e0) { (void)cw; memset(v, 0, 16); *e0 = 0; return 0; }
int p25_codeword_vector_soft(const uint8_t *cw, const uint8_t *r, int16_t *v, int *e0) { (void)r; return p25_codeword_vector(cw, v, e0); }
const uint8_t *fsk4_rel_of(const int8_t *s) { (void)s; return 0; }

int main(void)
{
#ifdef GATE_DROP
	voice_gate = gate_block;
#endif
	ysf_start(); aq[0][0] = 1; aq_h = 1; aq_t = 0; outs = 0;
	for (int k = 0; k < 5; k++) ysf_poll();
	int dn = outs;
	ysf_start(); iq[0][0] = 1; iq_e0[0] = 0; iq_et[0] = 0; iq_h = 1; iq_t = 0; outs = 0;
	for (int k = 0; k < 5; k++) ysf_poll();
	int vw = outs;
	printf("dn=%d vw=%d\n", dn, vw);
#ifdef GATE_DROP
	return !(dn == 0 && vw == 0);
#else
	return !(dn > 0 && vw > 0);
#endif
}
