// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: Network on the cable (Settings > Cable: Network). The radio is a tiny IP host over PPP at 115200:
// the computer runs pppd (or a dial-up connection) to the cable's serial port and gets 10.73.0.2, the radio is
// 10.73.0.1. Then:
//   http://10.73.0.1/           a phone-style status page (frequency, mode, signal, caller, battery, GPS), keys, tune
//   http://10.73.0.1/status.json  the same for programs
//   TCP 4532                    rigctld (hamlib's network rig): gpredict, WSJT-X, CQRLOG and friends as "NET rigctl"
//   ping 10.73.0.1              ICMP echo
// No routing and no internet through it: the radio answers for itself only.
#pragma once
#include <stdint.h>
void net_byte(int c);			// a byte from the cable (Network mode)
void net_poll(uint32_t ms);		// timers (retransmits, LCP)
void net_reset(void);			// the link down (mode change)
int net_up(void);			// IPCP open: the computer has an address
uint32_t net_hits(void);		// requests served (the Network page shows it)
void net_sstv_row(const uint16_t *px, int y0, int y1);	// an SSTV row to the computer (UDP 8074)
int net_audio_on(void);			// the computer listens (/audio?on=1, asked again within 45 s)
void net_audio(const int16_t *s, int n);	// a half of FM receive audio to it (IMA ADPCM, UDP 8074)
// for the host test: where the frames go (the firmware sends them on the cable)
void net_out(const uint8_t *p, int n);
