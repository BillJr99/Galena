// SPDX-License-Identifier: GPL-3.0-or-later
// Offload probe only: the network stack is left out of the firmware. Same signatures as
// src/net.h; net_out stays in port.c. Never merge this file.
#include <stdint.h>
#include "net.h"
void net_byte(int c) { (void)c; }
void net_poll(uint32_t ms) { (void)ms; }
void net_reset(void) { }
int net_up(void) { return 0; }
uint32_t net_hits(void) { return 0; }
void net_sstv_row(const uint16_t *px, int y0, int y1) { (void)px; (void)y0; (void)y1; }
int net_audio_on(void) { return 0; }
void net_audio(const int16_t *s, int n) { (void)s; (void)n; }
