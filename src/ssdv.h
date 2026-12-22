// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// SSDV (Slow Scan Digital Video, the UKHAS 256-byte packets) received in FSK and shown on the screen.
// On the air as the APRS LoRa+ tracker sends it with RadioLib's SSDVClient in FSK: preamble, sync word 2D D4, then
// the packet without its first byte (0x55), 255 bytes, MSB first, NRZ. The common profile of the tracker, the app and
// this radio: 4800 Bd, +/-1.2 kHz (D-STAR's GMSK; 2400 Bd also), packets with Reed-Solomon (0x66).
#pragma once
#include <stdint.h>
#include "gfx.h"

#define SSDV_PKT 256
#define SSDV_PAYLOAD 205		// in a packet with Reed-Solomon (type 0x66)

typedef struct {
	char call[7];			// the sender's callsign (base 40, up to 6)
	uint8_t image_id, quality, mode, eoi, type;	// quality 0-7 (the header holds it XOR 4), MCU mode 0 2x2, 1 1x2, 2 2x1, 3 1x1
	uint16_t packet_id, width, height, mcu_offset, mcu_id, mcu_count;
} ssdv_info_t;

// Receiving: the flat audio tap (8 kHz) of an FM channel
void ssdvrx_start(int baud);		// 4800 or 2400
void ssdvrx_samples(const int16_t *x, int n);
int ssdvrx_take(uint8_t pkt[SSDV_PKT]);	// 1: a packet came (checked, corrected, 0x55 back in place)
extern uint32_t ssdvrx_frames, ssdvrx_good, ssdvrx_fixed, ssdvrx_bad;

// A packet: Reed-Solomon and CRC-32 (pkt[0] is set to 0x55). -1 bad, else the bytes corrected
int ssdv_check(uint8_t pkt[SSDV_PKT]);
void ssdv_header(const uint8_t *pkt, ssdv_info_t *i);

// Decoding: packets in order (gaps allowed) to pixels, an MCU at a time (x, y, w, h in image pixels, RGB565 rows of w)
typedef void (*ssdv_px_fn)(int x, int y, int w, int h, const color_t *px);
void ssdv_dec_reset(void);
int ssdv_dec_packet(const uint8_t pkt[SSDV_PKT], ssdv_px_fn out);	// MCUs drawn; -1 another image (reset first)
int ssdv_dec_done(void);		// the image's last MCU is in
