// SPDX-License-Identifier: GPL-3.0-or-later
// Galena DM-32: the one door to the AMBE voice code, which this repository does not contain.
// AMBE is the voice coding of DMR, NXDN, YSF (DN), dPMR and D-STAR. As published, every function below does nothing:
// a received call shows its IDs, text and data and plays silence, and radio_ptt refuses to transmit digital voice in
// those modes (NO_VOICE). P25 and YSF VW (IMBE), M17 (Codec 2), FM and data are not affected.
// "make VOICE_DIR=folder" defines VOICE_AMBE and takes the real functions from the folder (DEVELOPING.md).
#pragma once
#include <stdint.h>
#ifdef VOICE_AMBE
#include "codec.h"
#include "ambe.h"
extern int voice_ready;					// the codec is built in (codec_module.c)
#define NO_VOICE	"No voice codec installed"	// PTT refused
#define NO_VOICE_CARD	NO_VOICE			// the home screen's call card
#define NO_VOICE_DN	"DN needs the voice codec"
#define NO_VOICE_MARK	""
#else
#include "conceal.h"
#include "mini.h"
extern int voice_ready;					// the firmware's run-time flag (codec_module.c)
#define NO_VOICE	"No AMBE voice in this build"
#define NO_VOICE_CARD	"Silent: no AMBE voice"
#define NO_VOICE_DN	"DN is silent, VW plays"
#define NO_VOICE_MARK	"  (silent)"
#define CODEC_FRAME	160	// samples per 20 ms frame, 8 kHz
int codec_start(void);					// the module's entries, or today's stubs (digivoice.c)
int codec_ready(void);
int codec_selftest(void);
const char *codec_status(void);
void codec_decode(const uint8_t bits[49], int16_t pcm[CODEC_FRAME]);
void codec_encode(const int16_t pcm[CODEC_FRAME], uint8_t bits[49]);
int ambe_decode(const uint8_t frame[9], uint8_t bits[49]);
int ambe_decode_e0(const uint8_t frame[9], uint8_t bits[49], int *e0);
void ambe_encode(const uint8_t bits[49], uint8_t frame[9]);
int conceal_ambe(conceal_t *c, uint8_t bits[49], int r, int e0);
#endif
