// SPDX-License-Identifier: GPL-3.0-or-later
// Galena DM-32: the published build's codec door. With no module loaded every function does what it always did;
// with a module in the slot each call goes to the module's own entry in the RAM window (docs/CODEC-MODULE.md).
#ifndef VOICE_AMBE
#include "digivoice.h"
#include "codec_module.h"
#include "conceal.h"
#include "mini.h"

static void *mod(int i) { return codec_module_entry(i); }

int codec_start(void) { int (*fn)(void) = (int (*)(void))mod(CODEC_E_START); return fn ? fn() : 0; }
int codec_ready(void) { int (*fn)(void) = (int (*)(void))mod(CODEC_E_READY); return fn ? fn() : 0; }
int codec_selftest(void) { int (*fn)(void) = (int (*)(void))mod(CODEC_E_SELFTEST); return fn ? fn() : 0; }
const char *codec_status(void) { const char *(*fn)(void) = (const char *(*)(void))mod(CODEC_E_STATUS); return fn ? fn() : "no AMBE in this build"; }
void codec_decode(const uint8_t bits[49], int16_t pcm[CODEC_FRAME])
{
	void (*fn)(const uint8_t *, int16_t *) = (void (*)(const uint8_t *, int16_t *))mod(CODEC_E_DECODE);
	if (fn) fn(bits, pcm); else { (void)bits; memset(pcm, 0, CODEC_FRAME * sizeof *pcm); }
}
void codec_encode(const int16_t pcm[CODEC_FRAME], uint8_t bits[49])
{
	void (*fn)(const int16_t *, uint8_t *) = (void (*)(const int16_t *, uint8_t *))mod(CODEC_E_ENCODE);
	if (fn) fn(pcm, bits); else { (void)pcm; memset(bits, 0, 49); }
}
int ambe_decode(const uint8_t frame[9], uint8_t bits[49])
{
	int (*fn)(const uint8_t *, uint8_t *) = (int (*)(const uint8_t *, uint8_t *))mod(CODEC_E_AMBE_DEC);
	if (fn) return fn(frame, bits);
	(void)frame; memset(bits, 0, 49); return 0;
}
int ambe_decode_e0(const uint8_t frame[9], uint8_t bits[49], int *e0)
{
	int (*fn)(const uint8_t *, uint8_t *, int *) = (int (*)(const uint8_t *, uint8_t *, int *))mod(CODEC_E_AMBE_DEC_E0);
	if (fn) return fn(frame, bits, e0);
	*e0 = 0; return ambe_decode(frame, bits);
}
void ambe_encode(const uint8_t bits[49], uint8_t frame[9])
{
	void (*fn)(const uint8_t *, uint8_t *) = (void (*)(const uint8_t *, uint8_t *))mod(CODEC_E_AMBE_ENC);
	if (fn) fn(bits, frame); else { (void)bits; memset(frame, 0, 9); }
}
int conceal_ambe(conceal_t *c, uint8_t bits[49], int r, int e0)
{
	int (*fn)(conceal_t *, uint8_t *, int, int) = (int (*)(conceal_t *, uint8_t *, int, int))mod(CODEC_E_CONCEAL);
	if (fn) return fn(c, bits, r, e0);
	(void)c; (void)bits; (void)r; (void)e0; return CONCEAL_MUTE;
}
#endif
