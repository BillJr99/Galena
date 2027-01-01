// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: DMR Tier II voice (dmr.c)
#pragma once
#include <stdint.h>
typedef struct { uint32_t src, dst; uint8_t group, active, ts, cc, emergency; uint32_t seq; char alias[32]; uint8_t filtered; } dmr_call_t;	// filtered (1.1.3): a group not in the channel's receive list: not played
typedef struct { uint32_t bursts, lost, bad_frames, lcs, terms, restarts, tx_bursts, bad_data, unusable; } dmr_stats_t;
extern dmr_call_t dmr_call;		// the call heard now (or last)
extern dmr_stats_t dmr_stats;
extern uint32_t dmr_rftx_n;
// 1.3 test5: what the modem did since power-on, for Tools > DMR check (a photo of it tells what a radio saw and sent)
typedef struct {
	uint32_t sys_ints, ticks, tx_ticks;	// system interrupts taken; slot ticks; slot ticks while sending
	uint32_t deframes, usable;		// slots the chip reported; bursts it could use (voice, or data with its sync)
	uint32_t stuck, stalls, stale;		// lost requests dropped; key-ups restarted for want of slot ticks; stale timings dropped
	uint32_t info, err, phase;		// at the last usable burst: RX_TYPE_INFO, RECV_INFO_COUNT, PHASE_OUT
	uint32_t info_bad, phase_bad;		// at the last slot it could not use
	uint8_t any;				// every color code is received (1) or only the channel's (0)
	uint8_t bset;				// 1.3 test6: the newer RF section's receive set-up in use (1..4; 0: the classic section)
	int16_t lvl;				// the signal level at the last look (dBm)
	uint32_t nosync, moves;			// times a strong signal gave nothing for 0.8 s; set-ups changed for it
} dmr_diag_t;
extern dmr_diag_t dmr_diag;
extern uint8_t dmr_cc_mode;		// 0: by the RF section (the newer one: the channel's code only), 1: the channel's code, 2: every code
extern uint8_t dmr_bset;		// 1.3 test6: the newer RF section's receive set-up: 0 finds one itself, 1..4 that one (dmr.c, at b_apply)
void dmr_bset_set(int s);		// 0..4: sets it and, on DMR, applies it at once
uint32_t dmr_phase_now(void);		// PHASE_OUT as it reads now: the AF phase's largest (b29:16) and smallest (b13:0)
extern int dmr_emergency;		// send emergency calls
void dmr_start(uint32_t rx_hz, int cc, int ts);
void dmr_rx_groups(const uint32_t *tg, int n);	// 1.1.3: only these talk groups play (n 0: every group)	// DMR receive on rx_hz; ts 1/2 (0 = either)
void dmr_stop(void);			// back to FM (the caller retunes)
int dmr_active(void);
int dmr_rx_encrypted(void);		// the call heard is encrypted (Galena has no keys: it is muted)
int dmr_tx(int on, uint32_t tx_hz, int power, uint32_t dst, int group, uint32_t src);	// PTT; 0 = refused / ended
int dmr_transmitting(void);
void dmr_poll(void);			// main loop: codec work, receiver upkeep
void dmr_set_repeater(int on);		// a repeater channel: aligned transmit, wake-up when not heard
int dmr_tx_failed(void);			// 1 the repeater didn't answer the wake-up, 2 it was lost during the over
int dmr_tx_woke_take(void);		// 1: the repeater answered a wake-up (once)
void dmr_tx_cleanup(void);
// 1.6 (GitHub #75): the last data packet and the last control messages (CSBKs, preambles left out) as they came, for
// Tools > DMR check's second page (0): a photo of it shows how another make sends its texts, checks and alerts
typedef struct {
	uint8_t hdr[10];			// the last data header
	uint8_t pkt[48];			// its packet's first octets (CRC-32 included)
	uint16_t n;				// the packet's length (0: no blocks taken)
	uint8_t shown, crc_bad;			// read as a text (or a WaveX signal); its CRC-32 failed
	uint8_t csbk[3][10];			// the last three CSBKs, newest first
	uint8_t ncsbk;
	uint32_t seq;				// counts what was taken
} dmr_cap_t;
extern dmr_cap_t dmr_cap;
#define DMR_NMSG 32
// unread: a text heard, not yet seen in Chats; st (yours): 1 going out, 2 sent, 3 not sent; at: the radio's clock then
typedef struct { uint32_t src, dst; uint8_t group, mine, unread, st; uint16_t at; char text[64]; } dmr_msg_t;
enum { DMR_ST_SENDING = 1, DMR_ST_SENT, DMR_ST_FAILED };
extern dmr_msg_t dmr_msgs[DMR_NMSG];	// the last texts heard (and sent), oldest first
extern uint16_t dmr_clock_min;		// the radio's clock, minutes of the day (set by ui.c): the time on each text
extern int dmr_nmsg;
extern uint32_t dmr_msg_seq;
typedef struct { uint32_t src, dst, seq; char kind; } dmr_sig_t;
extern dmr_sig_t dmr_sig;
extern char dmr_offer[64]; extern uint32_t dmr_offer_from, dmr_offer_seq;	// a channel shared to us ("#WXH ...")		// the last call signal heard (seq counts them)
int dmr_send_sig(uint32_t tx_hz, int power, uint32_t dst, uint32_t src, char kind);	// the Call app: R ring, A answer, D decline, E end
// Positions heard (GPS Info in the embedded LC, or an LRRP location report on UDP 4001), the last few by ID
#define DMR_NPOS 8
typedef struct { uint32_t id; int32_t lat_e5, lon_e5; } dmr_pos_t;
extern dmr_pos_t dmr_pos[DMR_NPOS];
extern uint32_t dmr_pos_seq;
const dmr_pos_t *dmr_pos_of(uint32_t id);	// 0 if none heard
int dmr_send_text(uint32_t tx_hz, int power, uint32_t dst, int group, uint32_t src, const char *text);	// ETSI IP text
// 1.5 (GitHub #75): with Baofeng's own firmware and the other makes: answers owed to private call requests, radio
// checks, call alerts and confirmed texts (sent by dmr_reply_poll when allowed), what the screen says about them
typedef struct { char kind; uint32_t from, seq; } dmr_ev_t;	// C private call request, L call alert, K our alert
extern dmr_ev_t dmr_ev;						// acknowledged, P a radio check, Q our check answered
extern uint32_t dmr_my_id;
void dmr_set_my_id(uint32_t id);
int dmr_reply_poll(uint32_t tx_hz, int power, int allowed);	// 1 if a reply went out now
int dmr_send_check(uint32_t tx_hz, int power, uint32_t dst, int alert);	// a standard radio check (0) or call alert (1)
void dmr_text_format(int f);			// texts sent as 0 Standard (UDP 5016, UTF-16LE), 1 ETSI (UTF-16BE), 2 Motorola TMS (UDP 4007)
int dmr_send_position(uint32_t tx_hz, int power, uint32_t gateway, uint32_t src, int32_t lat_e5, int32_t lon_e5);	// APRS over DMR (LRRP)
// the hotspot: every burst heard (kind: data type, or 0x100 | voice burst 1-6 = A-F, d its 12 / 27 bytes), and raw
// bursts to send in direct-mode timing (type: data type with its 10 / 12 / 18 / 24 bytes, or 0x80 | voice index 0-5)
extern void (*dmr_raw_rx)(int kind, const volatile uint8_t *d, int crc_ok, int slot);
int dmr_raw_space(void);
int dmr_raw_push(int type, const uint8_t *d, int len);
int dmr_raw_begin(uint32_t tx_hz, int power);
void dmr_raw_end(int now);
void dmr_set_alias(const char *t);		// talker alias to send (1.1): "" none
