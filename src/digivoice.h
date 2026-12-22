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
#define VOICE_BUILT	1
#define NO_VOICE	"No voice codec installed"	// PTT refused
#define NO_VOICE_CARD	NO_VOICE			// the home screen's call card
#define NO_VOICE_DN	"DN needs the voice codec"
#define NO_VOICE_MARK	""
#else
#include "conceal.h"
#include "mini.h"
#define VOICE_BUILT	0
#define NO_VOICE	"No AMBE voice in this build"
#define NO_VOICE_CARD	"Silent: no AMBE voice"
#define NO_VOICE_DN	"DN is silent, VW plays"
#define NO_VOICE_MARK	"  (silent)"
#define CODEC_FRAME	160	// samples per 20 ms frame, 8 kHz
static inline int codec_start(void) { return 0; }
static inline int codec_ready(void) { return 0; }
static inline int codec_selftest(void) { return 0; }
static inline const char *codec_status(void) { return "no AMBE in this build"; }
static inline void codec_decode(const uint8_t bits[49], int16_t pcm[CODEC_FRAME]) { (void)bits; memset(pcm, 0, CODEC_FRAME * sizeof *pcm); }
static inline void codec_encode(const int16_t pcm[CODEC_FRAME], uint8_t bits[49]) { (void)pcm; memset(bits, 0, 49); }
static inline int ambe_decode(const uint8_t frame[9], uint8_t bits[49]) { (void)frame; memset(bits, 0, 49); return 0; }
static inline int ambe_decode_e0(const uint8_t frame[9], uint8_t bits[49], int *e0) { *e0 = 0; return ambe_decode(frame, bits); }
static inline void ambe_encode(const uint8_t bits[49], uint8_t frame[9]) { (void)bits; memset(frame, 0, 9); }
static inline int conceal_ambe(conceal_t *c, uint8_t bits[49], int r, int e0) { (void)c; (void)bits; (void)r; (void)e0; return CONCEAL_MUTE; }
#endif
