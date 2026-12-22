// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32 APRS: IL2P (Improved Layer 2 Protocol, Nino Carrillo KK4HEJ): AX.25 with a compact header, a scrambler and
// Reed-Solomon parity, plus the trailing CRC of IL2P+CRC (a Hamming-coded copy of the AX.25 FCS, as Dire Wolf 1.8 and
// the NinoTNC send it and Dire Wolf requires by default). C port of the APRS LoRa+ tracker's il2p.cpp with the CRC
// added. UI frames only (what APRS uses): a type 1 header for frames without digipeaters, type 0 otherwise.
// On 1200 baud AFSK IL2P uses neither NRZI nor the G3RUH scrambler: the bits go out as they are, MSB first.
#pragma once
#include <stdint.h>

#define IL2P_SYNC	0xF15E48u	// after the preamble (0x55 bytes), MSB first
#define IL2P_HDR	13
#define IL2P_HDR_PAR	2
#define IL2P_HDR_ALL	(IL2P_HDR + IL2P_HDR_PAR)
#define IL2P_CRC	4
#define IL2P_RX_PAYLOAD	300		// the largest payload the receiver takes (an APRS frame is at most 330 bytes with
#define IL2P_RX_ENC	320		// its addresses; IL2P sends them apart in a type 1 header); its encoded size fits here

// AX.25 UI frame (no FCS) -> header + parity + encoded payload + CRC (no preamble or sync word); bytes, 0 if it can't
int il2p_encode(const uint8_t *frame, int len, uint8_t *out, int max);
// received header (IL2P_HDR_ALL bytes after the sync word) -> clean header; corrected symbols, or -1
int il2p_header(const uint8_t *rx, uint8_t hdr[IL2P_HDR]);
// the payload's size on the air after this header (0: none), or -1 if the header isn't valid
int il2p_payload_size(const uint8_t hdr[IL2P_HDR]);
// header + encoded payload + the 4 CRC bytes -> AX.25 frame (no FCS); its length, 0 if not recovered.
// *fixed: in, the header's corrected symbols; out, those plus the payload's. The CRC must match, or the frame have come through untouched
// (a sender without the CRC)
int il2p_decode(const uint8_t hdr[IL2P_HDR], uint8_t *enc, const uint8_t crc[IL2P_CRC], uint8_t *frame, int max, int *fixed);	// (corrects enc in place)
void il2p_scramble(const uint8_t *in, uint8_t *out, int len);	// (exposed for the tests)
void il2p_descramble(const uint8_t *in, uint8_t *out, int len);
