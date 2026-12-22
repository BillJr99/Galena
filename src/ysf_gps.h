// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: the GPS position a Yaesu C4FM radio (FT-2D, FT-3D, FT5D, FTM-400, FTM-300...) sends inside a voice
// transmission, as its group monitor (GM) and YSFGateway read it
#pragma once
#include <stdint.h>
// b: the data bytes of the superframe (V/D mode 2: frames 6 and 7, 10 bytes each; V/D mode 1: frames 3 up to FT,
// 20 bytes each), n of them. 1 and the position (1e-5 degrees) and the radio (its name, or 0 when not known)
// when it is a GPS block with a right checksum and a sensible position; 0 if not
int ysf_gps_decode(const uint8_t *b, int n, int32_t *lat_e5, int32_t *lon_e5, const char **radio);
// The block for a position as a Yaesu radio sends it (the short form, 20 bytes: what V/D mode 2's frames 6 and 7
// carry); radio: Yaesu's code for the model (0x28 FT-2D...). For the tests, and for sending ours (ysftx.c, Settings > Share GPS)
void ysf_gps_encode(int32_t lat_e5, int32_t lon_e5, uint8_t radio, uint8_t out[20]);
