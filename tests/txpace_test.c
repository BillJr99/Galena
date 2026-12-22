// 1.4: the P25 transmitter keeps up with the voice when the main loop is slow (one pass every 30 ms, as while the
// screen redraws): until 1.3.1 it encoded one 20 ms frame a pass, fell behind for good, and a third of the voice went
// out as silence frames (choppy audio)
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include "p25tx.h"
uint32_t board_ticks(void) { static uint32_t t; return t += 84; }
int main(void)
{
	p25tx_cfg_t c = { 0x293, 31672, 2321234, 1, 2 };
	p25tx_start(&c);
	uint8_t ch[36]; int16_t pcm[80]; double ph = 0; int ms = 0, r = 0;
	while (r != 2 && ms < 12000) {
		for (int b = 0; b < 3; b++) { for (int i = 0; i < 80; i++) { pcm[i] = (int16_t)(6000 * sin(ph)); ph += 2 * M_PI * 440 / 8000; } p25tx_pcm(pcm, 80); }
		p25tx_poll();				// one pass of the main loop per 30 ms slot
		ms += 30; if (ms >= 5000) p25tx_stop();
		r = p25tx_chunk(ch);
	}
	int ok = r == 2 && p25tx_stats.frames >= 240 && p25tx_stats.silence <= 12;
	printf("%s P25 with a slow main loop: %u voice frames, %u silence frames (the lead-in only), the over ended\n",
	       ok ? "ok  " : "FAIL", p25tx_stats.frames, p25tx_stats.silence);
	// the main loop held up 180 ms once a second (a long screen redraw): no idle slots inside the voice (until 1.3.1
	// the physical layer sent idle symbols there and the receiver lost whole LDUs: P25 cut-outs)
	p25tx_start(&c); ms = 0; r = 0; int held = 0, started = 0, idle_in_voice = 0;
	while (r != 2 && ms < 12000) {
		for (int b = 0; b < 3; b++) { for (int i = 0; i < 80; i++) { pcm[i] = (int16_t)(6000 * sin(ph)); ph += 2 * M_PI * 440 / 8000; } p25tx_pcm(pcm, 80); }
		if (held > 0) held -= 30; else { p25tx_poll(); p25tx_poll(); if (ms % 1000 < 30 && ms > 0) held = 180; }
		ms += 30; if (ms >= 6000) p25tx_stop();
		r = p25tx_chunk(ch);
		if (r) started = 1; else if (started && ms < 6000) idle_in_voice++;
	}
	int ok2 = r == 2 && idle_in_voice == 0;
	printf("%s P25 with the main loop held 180 ms once a second: %d idle slots inside the voice, %u LDUs built by the interrupt\n",
	       ok2 ? "ok  " : "FAIL", idle_in_voice, p25tx_stats.rescued);
	return !(ok && ok2);
}
