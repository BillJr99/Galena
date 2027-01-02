// SPDX-License-Identifier: GPL-3.0-or-later
// APRS changes: Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: APRS on 1200 baud AFSK (Bell 202). Receive: the demodulator (afsk.h) with AX.25, FX.25 and IL2P+CRC
// (ax25.h), every APRS format (aprs_fmt.h), the stations heard, messages to you (acknowledged), queries answered, a
// fill-in WIDE1-1 digipeater. Transmit: position beacons (plain, compressed or Mic-E, with course, speed, altitude and
// DAO), SmartBeaconing profiles, status beacons and messages with acks and retries, each frame as AX.25, FX.25 or IL2P.
#pragma once
#include <stdint.h>
#include "ax25.h"
#include "aprs_fmt.h"

#define APRS_TOCALL "APZWVX"	// the experimental APZ block (no registration); aprs-deviceid lists the registered ones

// ---- the stations heard ----
#define NSTATIONS 16
enum { ST_MSG = 1, ST_OBJ = 2, ST_EMERG = 4, ST_WX = 8, ST_KILLED = 16, ST_DIGI = 32 };
typedef struct {
	char call[10];		// the call, or an object's or item's name
	char via[10];		// the digipeater it came through ("" heard direct)
	char text[28];		// the comment or status
	const char *dev;	// the sender's device, when known (0 not)
	int32_t lat_e5, lon_e5;	// 0x7FFFFFFF = no position
	int16_t alt;		// metres, -32768 none
	int16_t course, speed;	// degrees, km/h; -1 none
	int16_t wx_temp;	// 0.1 C, APRS_NOTEMP none
	int8_t wx_hum;		// %, -1 none
	int16_t wx_dir;		// wind: degrees, -1 none
	uint8_t wx_wind;	// km/h, 255 none
	uint8_t wx_gust;	// km/h, 255 none
	uint8_t wx_rain;	// 0.1 mm last hour, 255 none
	int16_t wx_press;	// 0.1 hPa, 0 none (the Weather app)
	uint8_t phg_km;		// the range its PHG gives, km (0 none)
	uint8_t tl_n, tl_bits;	// telemetry: analog channels (0 none; +8 when the digital ones came too), digital channels
	uint16_t tl[5];
	char sym_t, sym_c;
	uint8_t hour, minute;	// local time heard (hour 255: the clock wasn't known then)
	uint16_t up_min;	// 1.5: minutes since power-on when heard (its age when the clock wasn't known)
	uint16_t count;
	uint8_t kind;		// RXK_*: AX.25, FX.25 or IL2P
	uint8_t flags;		// ST_*
} station_t;
#define APRS_TEAM 5
extern station_t stations[NSTATIONS];
extern int nstations;
void aprs_station_del(int i);
extern uint32_t aprs_frames, aprs_bad;	// frames decoded; (kept for Radio check)
int aprs_new(void);			// stations changed since the last call

// ---- messages ----
#define NMSGS 10
enum { MS_GOT, MS_SENDING, MS_ACKED, MS_FAILED, MS_REJECTED, MS_BULLETIN, MS_GROUP };	// MS_GROUP: yours to a group, sent once, no ack
typedef struct {
	char call[10];		// from (MS_GOT, MS_BULLETIN) or to (ours)
	char text[68];
	char id[6];
	uint8_t state, tries, hour, minute;
	uint32_t next_ms;	// ours: the next try
} aprs_msg_t;
// the messages and their flash record in one block (RAM is short): saved a while after they change (flash.h FLASH_APMSG)
typedef struct { uint32_t magic, seq; uint8_t n, msg_seq, spare[2]; aprs_msg_t m[NMSGS]; uint32_t check; } aprs_store_t;
extern aprs_store_t aprs_store;
#define aprs_msgs (aprs_store.m)	// oldest first
#define aprs_nmsgs (aprs_store.n)
int aprs_msg_send(const char *to, const char *text);	// queued (sent, then again until acknowledged); 0 if it can't
int aprs_msg_new(void);			// messages to you since the last call
int aprs_emerg_new(char call[10]);	// an emergency just heard (Mic-E Emergency, or EMERGENCY in the text): 1 and who
extern char aprs_digi_by[10];		// APRS+: the last digipeater heard repeating your beacon
extern uint8_t aprs_digi_h, aprs_digi_m;
extern uint16_t aprs_digi_min;		// 1.5: minutes since power-on then
void aprs_heard_c4fm(const char *call, int32_t lat_e5, int32_t lon_e5, const char *radio);	// EA7JRS: a Yaesu radio's GPS in C4FM (radio: its model, 0 not known)
void aprs_heard_m17(const char *call, int32_t lat_e5, int32_t lon_e5, int type, int course, int speed_kmh, int alt_m, const char *text);	// EA7JRS: M17's GNSS META
const char *aprs_kind_name(int kind);			// the station screen's "Heard" line (AX.25, FX.25, IL2P, C4FM, M17)
uint16_t aprs_now_min(void);		// 1.5: minutes since power-on

// ---- settings (their own flash record, flash.h FLASH_APRS) ----
typedef struct {
	uint32_t magic;
	uint8_t fec;		// FEC_*: AX.25, FX.25 16 / 32 / 64, IL2P+CRC
	uint8_t fmt;		// FMT_*: plain, compressed, Mic-E
	uint8_t sym;		// 0 by SSID, else 1 + an index into aprs_syms
	uint8_t sb;		// SmartBeaconing profile
	uint8_t alt, dao;	// altitude in the beacon, DAO precision (plain format)
	uint8_t mice;		// Mic-E status (MICE_M0..M6)
	uint8_t digi;		// 0 off, 1 fill-in WIDE1-1 (and your own call)
	uint8_t status_n;	// index into aprs_status_every
	uint8_t queries;	// answer ?APRS? queries
	uint8_t alert;		// a chime for messages
	uint8_t txd;		// TX delay index (aprs_txd_ms)
	// the group watch and the emergency (as the APRS LoRa+ tracker's group watch, GM page and EAI; 1.4's spare bytes,
	// zero there: everything starts off)
	uint8_t team_out;	// index into aprs_team_out_min: OUT after so long unheard
	uint8_t team_km;	// index into aprs_team_km: also OUT beyond this (0: any distance)
	uint8_t team_poll;	// index into aprs_team_poll_min: a "ping" to whoever has been silent this long (0: none)
	uint8_t spare1;		// (1.5: the tracker's "EAI <code>" by message is left out: no other station starts this radio transmitting)
	uint8_t eai_min;	// index into aprs_eai_min: how long a man-down emergency lasts
	uint8_t eai_local;	// the signal on the channel while your emergency is on: 0 none, 1 beeps, 2 open microphone
	uint8_t mandown;	// index into aprs_mandown_min: no key for this long starts the emergency (0: off)
	uint8_t quiet;		// 1.5 (Discord: "is there no APRS mute?"): 1 = packets kept off the speaker (Setup: Packet
				// sound Off); 0, as before (and a 1.4 record's spare byte), they are heard
	char comment[44];
	char status[44];
	char team[APRS_TEAM][10];	// 1.5: the group: callsigns ("EA7ABC-9"; with no SSID, any SSID); "" free. After 1.4's
					// layout: a 1.4 record (without it) is taken over as it is (aprs.c cfg_read)
	uint32_t seq, check;
} aprs_cfg_t;
extern aprs_cfg_t aprs_cfg;
#define NSYMS 14
extern const char aprs_syms[NSYMS][3];	// "/>" ...
extern const char *const aprs_sb_names[];
extern const uint8_t aprs_status_every[];
extern const uint16_t aprs_txd_ms[];
#define N_SB 5
#define N_STATUS_EVERY 4
#define N_TXD 4
void aprs_cfg_dirty(void);		// saved a moment later

// ---- the radio's side ----
void aprs_init(void);
void aprs_samples(const int16_t *s, int n);	// 8 kHz receive audio
void aprs_inject(const char *tnc2, int kind);	// the simulators: a frame in TNC2 text as if heard (kind: RXK_*)
void aprs_tick(uint32_t ms);		// from radio_tick: beacons, messages, acks, the digipeater, saving the settings
int aprs_beacon_frame(uint8_t *out, int max);	// the position frame as it would go out now (no FCS); 0 none
int aprs_beacon_now(void);		// the position frame out (the transmitter is already keyed on the APRS frequency)
const char *aprs_beacon_hold(uint32_t *next_s);	// 1.5: what holds the timed beacons (0 nothing) and the seconds to the next (0xFFFFFFFF none)
int aprs_send_raw(const uint8_t *frame, int len);	// a frame (no FCS) as tones, in the FEC set (its C bits set
							// in place, the AX.25 2.0 way); the caller keys
uint32_t aprs_tx_bits_sent(void);	// tests: the bits the last aprs_send_raw put out
void aprs_set_path(int sel);		// 1.2: 0 WIDE1-1,WIDE2-1  1 WIDE2-1  2 WIDE2-2  3 WIDE1-1  4 none
void aprs_my_call(char *out);		// "EA7JRS-9" (from Settings)
const char *aprs_fec_name(int fec);
// ---- the group (ARTS-like watch by APRS, as the tracker's) and the emergency by message (EAI) ----
enum { TEAM_UNKNOWN, TEAM_IN, TEAM_OUT };
typedef struct { uint32_t heard_s; uint8_t state, ever; } aprs_team_t;	// heard_s: seconds since it was last heard
extern aprs_team_t aprs_team[APRS_TEAM];
extern const uint8_t aprs_team_out_min[], aprs_team_km[], aprs_team_poll_min[], aprs_eai_min[], aprs_mandown_min[];
#define N_TEAM_OUT 5
#define N_TEAM_KM 6
#define N_TEAM_POLL 4
#define N_EAI_MIN 7
#define N_MANDOWN 5
int aprs_team_slot(const char *call);		// which member a call is (-1 none)
int aprs_team_toggle(const char *call);		// add or remove: the members now, or -1 when full
int aprs_team_event(char call[10]);		// a member just came in range (TEAM_IN) or left (TEAM_OUT); 0 none
int aprs_team_ping(int slot);			// a "ping" to a member (-1: every member); how many sent
int aprs_team_say(const char *text);		// a text to every member in range; how many
void aprs_emergency_for(int minutes, const char *by);	// your emergency for so long (man down); by: who asked ("" you)
uint32_t aprs_emergency_left_s(void);		// 0: not timed
extern char aprs_eai_by[10];			// who started it ("": this radio)
void aprs_emergency(int on);		// your own emergency: Mic-E Emergency beacons every minute until turned off (not kept over power off)
int aprs_emergency_on(void);
