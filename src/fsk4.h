// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: a 4-level FSK demodulator for the receive audio tap (8 kHz): NXDN (2400 symbols/s) and P25 (4800)
#pragma once
#include <stdint.h>
typedef void (*fsk4_frame_fn)(const int8_t *sym, int n);	// symbols -3, -1, +1, +3, the sync first
typedef struct {
	int sps;			// upsampled (24 kHz) samples per symbol: 10 for 2400, 5 for 4800
	const int8_t *sync; int nsync;	// the frame sync's symbols
	int frame_syms;			// symbols per frame, the sync included
	fsk4_frame_fn frame;
	// Optional, for modes whose frames differ in length (P25): once head_syms symbols of a frame are in, head()
	// says how long the frame is (symbols), or 0 to hunt for the next sync from here (it has used the frame).
	// 1.7 (dPMR): -1, it was no sync: the hunt goes over again from a symbol after it, the samples since included
	int (*head)(const int8_t *sym, int n);
	int head_syms;
	int rrc5;			// the RRC matched filter at 5 samples a symbol: 1 M17's (0.5), 2 NXDN 9600's (0.2)
	int idump;			// EA7JRS: P25 (C4FM): integrate and dump over each symbol, clicks clipped
	// EA7JRS: D-STAR: a real sync only every this many frames (its data sync starts every third 672-symbol chunk). The
	// frames between are taken where they fall, with no sync looked for; only a missing real sync counts as a miss, and
	// there, where it must be, a weaker match is enough (0 or 1: a sync every frame, as before)
	int sync_every;
} fsk4_cfg_t;
void fsk4_start(const fsk4_cfg_t *cfg);
void fsk4_samples(const int16_t *x, int n);
int fsk4_locked(void);
void fsk4_idle(int on);		// 1.8 (#213): 1 = the channel is empty, don't hunt for a sync (the caller decides by the signal)
void fsk4_resync(void);
extern uint32_t fsk4_syncs, fsk4_lost;
extern int fsk4_next_ok;
extern int fsk4_pol;
// EA7JRS: what came before the first sync of a lock: fsk4_pre_syms symbols, sliced back from it at its level and
// timing, handed to fsk4_pre (D-STAR: its radio header and the first voice frame; M17: its LSF frame). Set after
// fsk4_start (which clears it). It returns 1 when this was no sync after all (M17: its LSF sync, the stream's upside
// down, right after the preamble): the hunt goes on
extern int (*fsk4_pre)(const int8_t *sym, int n);
extern int fsk4_pre_syms;
const uint8_t *fsk4_rel_of(const int8_t *s);	// EA7JRS: each symbol's sureness (sign bit high nibble, size bit low)
int fsk4_span(int8_t *out, int from, int n, const int8_t *sync, int ns);	// 1.7 (dPMR): from the frame or head callback, n symbols
				// from `from` (negative: before the frame), timed and levelled on a sync of the caller's there
