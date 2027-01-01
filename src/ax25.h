// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32 APRS: AX.25 UI frames and the 1200 baud bit layer, in C after the APRS LoRa+ tracker's ax25_g3ruh.cpp.
//  - frames: the FCS, addresses, TNC2 text ("SRC>DST,DIGI*:info") both ways, the C bits put the AX.25 2.0 way
//  - transmit: a frame as tone bits (1 = mark, 1200 Hz) as plain AX.25 (HDLC, NRZI), as FX.25 (16, 32 or 64 Reed-Solomon
//    check bytes; receivers without FX.25 still read the AX.25 frame inside) or as IL2P+CRC (no NRZI)
//  - receive: one decoder takes the tone bits and finds all three at once (HDLC, the FX.25 correlation tags, the IL2P
//    sync word in either polarity), each with its own Reed-Solomon correction
// No 9600 baud G3RUH here: the DM-32's HR_C7000 gives the receive audio at 8 kHz, filtered for voice, and sends AFSK
// from its tone generator, so neither way has the 5 kHz of flat baseband 9600 baud needs.
#pragma once
#include <stdint.h>
#include "fx25.h"
#include "il2p.h"

#define AX25_MAX 330			// the largest frame (no FCS) taken
enum { FEC_AX25, FEC_FX25_16, FEC_FX25_32, FEC_FX25_64, FEC_IL2P, FEC_N };
enum { RXK_AX25, RXK_FX25, RXK_IL2P, RXK_C4FM, RXK_M17 };	// how a frame came in (EA7JRS: C4FM, a Yaesu radio's GPS in its voice; M17, a radio's GNSS in its LSF META)

uint16_t ax25_fcs(const uint8_t *p, int n);
int ax25_addr_end(const uint8_t *f, int len);		// bytes of the address field (14..70), 0 if not a frame
int ax25_is_ui(const uint8_t *f, int len);		// a UI frame, PID F0 (APRS)
void ax25_put_addr(uint8_t *a, const char *call, int ssid, int last, int hbit);
int ax25_get_addr(const uint8_t *a, char *out);	// "CALL-SSID", its length
int ax25_parse_call(const char *s, int n, char *call, int *ssid);	// "EA7JRS-9" (n chars) -> call and SSID; 0 if not valid
void ax25_normalize(uint8_t *f, int len);		// C bits as an AX.25 2.0 command: destination 1, source 0
int ax25_from_tnc2(const char *s, uint8_t *out, int max);	// 0 if not valid
int ax25_to_tnc2(const uint8_t *f, int len, char *out, int max);	// 0 if not a UI frame

// the tone bits of a frame (MSB first in out[]); lead: opening flags (AX.25, FX.25) or 0x55 bytes (IL2P), about TX
// delay x 1200 / 8. Returns the bit count; a frame too long for FX.25 or IL2P goes as plain AX.25
int ax25_tx_bits(const uint8_t *frame, int len, int fec, int lead, uint8_t *out, int max);
// the same, each tone bit handed to sink as it is made (the radio keys the tones from there: no buffer)
typedef void (*ax25_sink_fn)(int tone, void *ctx);
int ax25_tx_stream(const uint8_t *frame, int len, int fec, int lead, ax25_sink_fn sink, void *ctx);

typedef void (*ax25_rx_fn)(const uint8_t *frame, int len, int kind, int fixed, void *ctx);	// frame without FCS
typedef struct { uint8_t ones, synced; uint16_t nbits; uint8_t buf[AX25_MAX + 4]; } ax25_hdlc_t;
typedef struct {			// the FX.25 and IL2P receivers (a decoder can do without: plain AX.25 only)
	uint64_t tag;
	uint8_t fx_on, fx_tag, fx_hdlc_seen;
	uint16_t fx_left, fx_pos, last_fcs; int16_t last_len;
	uint8_t fx_buf[FX25_BLOCK];
	uint32_t acc;
	uint8_t il_state, il_inv, il_bc, il_hfix;
	uint16_t il_n, il_need;
	uint8_t il_rhdr[IL2P_HDR_ALL], il_hdr[IL2P_HDR], il_crc[IL2P_CRC], il_pay[IL2P_RX_ENC];
} ax25_fec_t;
typedef struct {
	uint8_t prev;			// NRZI: the last tone
	ax25_hdlc_t h;			// HDLC on the NRZI-decoded bits
	ax25_fec_t *fec;		// 0: AX.25 only
	uint32_t frames[3], fixed;	// frames by kind; frames that needed the Reed-Solomon code
	ax25_rx_fn cb; void *ctx;
} ax25_rx_t;
void ax25_rx_init(ax25_rx_t *r, ax25_fec_t *fec, ax25_rx_fn cb, void *ctx);
void ax25_rx_bit(ax25_rx_t *r, int tone);		// one received tone bit (1 = mark)
