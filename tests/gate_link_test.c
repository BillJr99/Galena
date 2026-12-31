// host test: the weak voice gate (src/voice.h). Built twice:
//   weak   (default): no definition, so &voice_gate is null and voice_gated() is 0
//   strong (-DGATE_STRONG): a definition is linked, so the pointer is live and the stub's answer is used.
// A decoder built on its own must play everything; the firmware and build/sim link src/radio.c, which defines it.
#include <stdio.h>
#include "../src/voice.h"
#ifdef GATE_STRONG
static int block_call(void) { return 0; }	// the channel keeps this call from the speaker
int (*voice_gate)(void) = block_call;
#endif
int main(void)
{
	int live = (int)(long)&voice_gate, g = voice_gated();
	printf("%d %d\n", live, g);
#ifdef GATE_STRONG
	return !(live && g == 1);	// the strong stub blocks: the pointer is live and voice_gated() is 1
#else
	return !(live == 0 && g == 0);	// no definition: the pointer is null and a decoder alone plays everything
#endif
}
