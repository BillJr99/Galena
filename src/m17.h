// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: M17 voice (M17 specification, stream mode, Codec 2 3200 bit/s): receive from the 4FSK demodulator,
// transmit on the physical layer at 4800 symbols/s (outer symbols +-2.4 kHz). A frame is 192 symbols: an 8-symbol sync
// (LSF 55F7, stream FF5D, EOT 555D) and 368 bits: the LSF (destination, source, type, meta, CRC; K=5 code, P1), or a
// stream frame (LICH: a sixth of the LSF in four Golay(24,12) words; frame number + 16 bytes of voice, K=5 code, P2),
// interleaved (QPP 45 i + 92 i^2 mod 368) and randomized.
#pragma once
#include <stdint.h>
#include "m17meta.h"
// EA7JRS: gps and gps_seq: the GNSS position in the LSF's META (a new one counts gps_seq up)
typedef struct { uint32_t frames, voice, lsf_ok, lich_ok, bad; uint8_t active, can; char src[10], dst[10]; uint16_t fn;
			 m17_gnss_t gps; uint32_t gps_seq, lsf_frames; } m17_state_t;	// (EA7JRS: lsf_frames: LSF frames read at the start)
const char *m17_meta_text(void);		// EA7JRS: the META text message of the call ("" none yet)
extern m17_state_t m17;
// the codec layer (FEC independent)
int m17_call_encode(const char *call, uint8_t out[6]);	// base-40; "@ALL" or "" = broadcast
void m17_call_decode(const uint8_t in[6], char out[10]);
uint16_t m17_crc(const uint8_t *p, int n);
void m17_lsf(uint8_t lsf[30], const char *src, const char *dst, uint8_t can);	// a voice stream's LSF, CRC set
// frames as dibits (192, sync first): what the transmitter sends, what the receiver decodes (host tests too)
void m17_frame_lsf(uint8_t sym[192], const uint8_t lsf[30]);
void m17_frame_stream(uint8_t sym[192], const uint8_t lsf[30], int lich_cnt, uint16_t fn, const uint8_t data[16]);
int m17_decode_lsf(const int8_t *pld, uint8_t lsf[30]);	// pld: the 184 symbols after the sync; 1 CRC good
int m17_decode_stream(const int8_t *pld, uint8_t lich[6], uint16_t *fn, uint8_t data[16]);	// bit 0: data, bit 1: LICH good
// receive
void m17_start(void);
void m17_samples(const int16_t *x, int n);
void m17_poll(void);
// transmit (radio.c: phy_tx_begin(hz, power, 2400, ..., m17tx_chunk, m17tx_pcm))
void m17tx_start(const char *src, const char *dst, uint8_t can);
void m17tx_pcm(const int16_t *x, int n);
void m17tx_poll(void);
void m17tx_stop(void);
int m17tx_chunk(uint8_t out[36]);
int m17_codec_ms(void);			// the last Codec 2 frame's time (ms x 10), for Radio check
