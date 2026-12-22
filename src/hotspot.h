// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: hotspot mode, the MMDVM modem protocol on the cable (port.h) for MMDVMHost, Pi-Star or WPSD: a simplex
// DMR hotspot on timeslot 2 (Duplex=0). Bursts heard go up whole (264 bits, rebuilt from what the modem chip deframed);
// bursts from the host go out through the chip.
#pragma once
#include <stdint.h>
void hotspot_enable(int on);
void hotspot_poll(void);
int hotspot_on(void);
typedef struct { uint32_t rx_hz, up, down, naks; uint8_t cc, host, tx; uint32_t src, dst; } hotspot_view_t;
extern hotspot_view_t hotspot_view;
