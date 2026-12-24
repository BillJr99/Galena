// SPDX-License-Identifier: GPL-3.0-or-later
// src/ysftx.c:103: the PCM producer moved the consumer's read cursor. ysftx_pcm() wrote p_tail = p_head - 1024 when
// the 1024-sample ring was overfull, and it can run as the audio interrupt while ysftx_poll() copies CODEC_FRAME
// samples starting at p_tail: the rest of the frame came from the new offset, so a garbled voice frame was encoded,
// and the later p_tail += CODEC_FRAME skipped samples. This fills the ring to 900, lets the producer preempt the copy
// at sample 80, and checks every frame still holds the samples from the tail it started at, that p_head stopped at
// the ring boundary, and that p_tail advanced by exactly three frames.
#define YSFTX_TEST 1
#include <stdio.h>
#include <string.h>
#include "../src/ysftx.c"

static int fails, n;
static void ck(const char *what, int ok) { n++; if (!ok) { printf("FAIL %s\n", what); fails++; } }
int main(void)
{
	static int16_t feed[900], pre[1000];
	ysftx_cfg_t cfg; memset(&cfg, 0, sizeof cfg); strcpy(cfg.call, "TEST");
	ysftx_start(&cfg);
	for (int i = 0; i < 900; i++) feed[i] = (int16_t)i;
	for (int i = 0; i < 1000; i++) pre[i] = (int16_t)(5000 + i);
	ysftx_pcm(feed, 900);
	ck("900 samples pending", p_head - p_tail == 900);
	ysftx_test_preempt_at = 80; ysftx_test_preempt_x = pre; ysftx_test_preempt_n = 1000; ysftx_test_nfr = 0;
	ysftx_poll();				// the producer runs as an interrupt would, from the middle of the first copy
	ck("three frames were read", ysftx_test_nfr == 3);
	int badf = -1, badi = -1;
	for (int f = 0; f < 3 && badf < 0; f++) for (int i = 0; i < CODEC_FRAME; i++)
		if (ysftx_test_raw[f][i] != (int16_t)(CODEC_FRAME * f + i)) { badf = f; badi = i; break; }
	if (badf >= 0) printf("FAIL frame %d sample %d: got %d want %d\n", badf, badi, ysftx_test_raw[badf][badi], CODEC_FRAME * badf + badi);
	ck("every frame holds the samples from the tail it started at", badf < 0);
	ck("the producer stopped at the ring boundary", p_head == 1024);
	ck("p_tail advanced by exactly three frames", p_tail == 3 * CODEC_FRAME);
	if (fails) { printf("ysftx_pcm_test: %d of %d failed\n", fails, n); return 1; }
	printf("ysftx_pcm_test: all %d passed\n", n);
	return 0;
}
