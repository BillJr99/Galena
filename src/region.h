// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: the IARU region of a position and its 2 m / 1.25 m / 70 cm amateur bands, as the APRS LoRa+ tracker
// limits what it sends by itself. For the transmissions nobody keys (the CW beacon, the fox); voice is not touched.
#ifndef REGION_H
#define REGION_H
#include <stdint.h>
// 1: Europe, Africa, the Middle East, the former USSR and Mongolia. 2: the Americas, Greenland, Hawaii.
// 3: the rest of Asia and Oceania. Where the border is not a plain line (central Asia, Iran, the north of China and
// Korea) the answer is 1, the narrower plan: nothing is sent outside a band that is amateur on both sides.
int region_of(int32_t lat_e5, int32_t lon_e5);
// The band plan used for each region (the bands common to it; a country may have less):
// 1: 144-146, 430-440 MHz. 2: 144-148, 222-225, 420-450 MHz. 3: 144-148, 430-440 MHz.
int region_ham(int region, uint32_t hz);
#endif
