// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: P25 Phase 1 receive (conventional): frames from the 4FSK demodulator, voice through the IMBE vocoder
#pragma once
#include <stdint.h>
typedef struct {
	uint32_t frames, ldus, voice, bad;	// frames seen, voice frames, IMBE code words, code words with Golay errors
	uint32_t lc_ok, lc_bad, es_ok, nid_fixed;		// link-control blocks decoded / failed, encryption-sync blocks decoded
	uint16_t nac, tg, key;			// network access code, talkgroup (group calls), key ID
	uint32_t src, dst;			// the caller's ID, the called unit (unit-to-unit calls)
	uint8_t active, duid, group, alg;	// in a call, the last frame type, a group call, algorithm (0x80 clear)
	uint8_t prot;			// 1.7 (GitHub #178): the call's link control says "protected" (encrypted)
	char name[9];			// the caller's name from the low speed data ("" none)
	uint8_t lsd_n;			// the name collector: octets of the message in hand
	uint8_t lsd_b[10];			// ... its eight characters and two check octets
	uint8_t lsd_duid;			// the LDU kind its last octets came in (a gap when it repeats)
	uint8_t known, unk;		// 1.8: this call said whether it is encrypted; frames heard before it did
} p25_state_t;
extern p25_state_t p25;
void p25_trunked(int on);		// on a trunked system: no voice until the call has said whether it is encrypted
int p25_unsure(void);			// a trunked call that has not said yet (held)
int p25_encrypted(void);		// 1.7 (GitHub #178): this call is encrypted, by its link control or its encryption sync
void p25_start(void);
void p25_samples(const int16_t *x, int n);
void p25_poll(void);
void p25_rx_reset(void);
extern uint32_t p25_t_dem, p25_t_fec, p25_t_voc;	// EA7JRS: ticks in the demodulator, the codes, the vocoder
extern uint8_t p25_load[3];		// the same as % of the last second (radio.c), for Radio check			// after a retune: hunt afresh, drop queued voice

// Trunking (receive): what the control channel says. Grants whose channel is known wait in a small queue
typedef struct {
	uint32_t base[16], spacing[16];		// channel identifiers: base and spacing in Hz
	uint16_t idens, tdma;			// identifiers known; the Phase 2 (TDMA) ones (bit per id)
	uint32_t phase2; uint16_t phase2_tg;	// grants on Phase 2 channels (not followed), the last one's talk group
	uint32_t wacn; uint16_t sysid; uint8_t rfss, site, seen;
	uint32_t tsbks, bad, grants;
	uint32_t enc, oob, oob_hz;		// grants skipped: encrypted, on a band the radio can't receive (and the last such)
	uint32_t alt[2];			// secondary control channels the site announced (Hz)
	struct { uint32_t hz, src; uint16_t tg; } g[8];
	uint32_t g_head, g_tail;
	uint16_t want_tg;			// a patch member must be this talk group to be followed
	struct { uint16_t sg, mbr; } patch[4];	// patches (supergroups) announced, and the member each is followed for
} p25_trunk_t;
extern p25_trunk_t p25t;
uint32_t p25t_hz(uint32_t ch);
uint16_t p25t_patch_member(uint16_t sg);	// the member a supergroup patch is followed for (0: not a patch of ours)
