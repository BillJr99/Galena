// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: TEXT with WaveX UV-32 / AR-5RM radios (450 bit/s FSK packets)
#pragma once
#include <stdint.h>
enum { WX_GOT = 1, WX_SENDING, WX_OK, WX_FAIL };
#define WXT_LOG 32
typedef struct { char t[51]; uint8_t st, from; } wx_msg_t;
typedef struct {
	wx_msg_t log[WXT_LOG]; int n; uint32_t seq;
	uint32_t good, bad, syncs;
	uint8_t swap, inv;		// how the last good packet came (byte order, polarity)
	uint8_t sending, tries, out_id, out_slot, has_last, last_from, last_id;
	uint32_t retry_at;
} wxtext_t;
extern wxtext_t wxt;
void wxtext_init(uint8_t my_id);
void wxtext_polarity(int inverted);
void wxtext_rx_inverted(int inv);
void wxtext_refused(void);
uint16_t wxtext_dev(void);
int wxtext_hush(void);			// 1 while a text packet is on the air: the speaker stays muted		// the deviation for the transmission now queued (Hz)		// the transmitter said no (out of the allowed range)	// the receive tap inverted against the air (FD6818 section A)
void wxtext_samples(const int16_t *x, int n);
void wxtext_samples_hp(const int16_t *x, int n);	// the normal FM audio (300 Hz high pass undone first)
int wxtext_send(const char *t);			// 0 if one is still going
int wxtext_poll(uint32_t ms, int channel_busy);	// 1: send the queued packet now (the physical layer)
int wxtext_chunk(uint8_t out[36]);
