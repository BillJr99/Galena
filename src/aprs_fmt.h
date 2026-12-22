// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32 APRS: reading and writing APRS packets (APRS 1.0.1 and the APRS 1.1 / 1.2 additions), pure C so the
// tests run it on the PC. Read: positions plain, compressed (with course and speed or altitude), with time stamps and
// ambiguity, Mic-E (status, speed, course, altitude, device suffix), raw GPS ($GPRMC / $GPGGA); the /A= altitude and the
// DAO extra precision, PHG range and base-91 telemetry in comments; objects and items (live or killed); status; messages, acks, rejects, reply-acks,
// bulletins and announcements; weather; telemetry; queries; third-party packets ('}'). Write: positions plain (with
// CSE/SPD, /A= and DAO), compressed or Mic-E; status; messages, acks and rejects.
#pragma once
#include <stdint.h>

#define APRS_NOPOS	0x7FFFFFFF
#define APRS_NOALT	(-0x7FFFFFFF)
#define APRS_NOTEMP	(-32768)
enum { AP_NONE, AP_POS, AP_MICE, AP_OBJECT, AP_ITEM, AP_STATUS, AP_MSG, AP_ACK, AP_REJ, AP_BULLETIN, AP_WX, AP_TELEM,
       AP_QUERY, AP_OTHER };
enum { MICE_M0, MICE_M1, MICE_M2, MICE_M3, MICE_M4, MICE_M5, MICE_M6, MICE_EMERG, MICE_CUSTOM };	// Off duty .. Priority
extern const char *const aprs_mice_names[9];

typedef struct {
	char src[10];		// who sent it (a third-party packet: the original sender)
	char dst[10];		// the destination (tocall)
	char via[10];		// the last digipeater that repeated it; "" heard direct
	uint8_t type;		// AP_*
	uint8_t third;		// came inside a third-party packet
	char sym_t, sym_c;	// symbol table ('/', '\\' or an overlay) and code
	uint8_t msg_cap;	// the sender takes messages ('=', '@', Mic-E)
	uint8_t ts;		// had a time stamp
	uint8_t ts_h, ts_m, ts_s;	// its UTC time when it says one (DDHHMMz: no seconds, ts_s 0xFF; HHMMSSh); ts_h 0xFF: none or local time
	uint8_t amb;		// position ambiguity (digits blanked)
	uint8_t mice;		// MICE_* (Mic-E only)
	uint8_t killed;		// an object or item taken off
	uint8_t emergency;	// Mic-E Emergency, or "EMERGENCY" in the comment
	int32_t lat, lon;	// 1e-5 degrees, APRS_NOPOS none
	int16_t course;		// degrees 1..360, -1 unknown
	int16_t speed;		// km/h, -1 unknown
	int32_t alt;		// metres, APRS_NOALT none
	int16_t phg_km;		// PHG: the range it works out to, km (0 none)
	uint8_t telem;		// telemetry: analog channels read (0 none), from a T# report or the |ss1122| base-91 of a comment
	uint8_t tl_bits, tl_hasbits;	// its digital channels (B1 the top bit)
	uint16_t tl_seq, tl_a[5];	// sequence number, analog values
	char name[10];		// object or item name
	char to[10];		// message, ack, reject or bulletin: the addressee
	char id[6];		// the message number
	char ackid[6];		// reply-ack: the message of ours this one acknowledges
	char text[68];		// comment, status, message text or query
	const char *dev;	// the sender's device, when the tocall or Mic-E suffix says (0 not known)
	// weather (APRS_NOTEMP / -1 when not sent)
	int16_t wx_temp;	// 0.1 C
	int16_t wx_dir, wx_wind, wx_gust;	// degrees, km/h
	int16_t wx_hum;		// %
	int16_t wx_press;	// 0.1 hPa
	int16_t wx_rain;	// last hour, 0.1 mm
} aprs_pkt_t;

// an AX.25 UI frame (no FCS) -> the packet; 0 if it isn't APRS
int aprs_parse(const uint8_t *frame, int len, aprs_pkt_t *p);
// the information field alone (src, dst already in p)
void aprs_parse_info(const char *info, int il, aprs_pkt_t *p);

typedef struct {
	int32_t lat, lon;	// 1e-5 degrees
	int course, speed;	// degrees, km/h; speed < 0 or course < 0: not moving / unknown
	int32_t alt;		// metres, APRS_NOALT none
	char sym_t, sym_c;
	uint8_t msg_cap, dao, mice;	// '=' instead of '!', DAO precision, Mic-E status (MICE_*)
	const char *comment;
} aprs_pos_t;
enum { FMT_PLAIN, FMT_COMPRESSED, FMT_MICE, FMT_N };
// a position report's information field; Mic-E also writes its destination address (dest, 7 bytes)
int aprs_info_pos(const aprs_pos_t *p, int fmt, char *info, int max, char *dest);
int aprs_info_status(const char *text, char *info, int max);
int aprs_info_msg(const char *to, const char *text, const char *id, char *info, int max);	// id "" or 0: no ack wanted
int aprs_info_ack(const char *to, const char *id, int reject, char *info, int max);

// a device from its tocall or Mic-E suffix (a short list of common ones; aprs-deviceid by OH7LZB has them all)
const char *aprs_device(const char *tocall);
// the symbol's name for the screen ("Car", "House"...)
int aprs_group_addr(const char *to);	// BLN, NWS, SKY, CWA, ALL, QST, CQ: a group, never acknowledged
const char *aprs_sym_name(char t, char c);
// a symbol for an SSID, as aprs.org/aprs11/SSIDs.txt suggests (-9 a car, -7 a handheld, -8 a boat, ...)
void aprs_sym_for_ssid(int ssid, char *t, char *c);

// APRS QSY (EA7JRS, as the APRS LoRa+ tracker): the voice frequency a station or object announces (APRS 1.2 FREQSPEC):
// "146.940MHz T100 -060 R25k" at the start of the comment, or an object named "146.94-R". Tone: Tnnn to send, Cnnn
// both ways, Dnnn a DCS code (lower case: narrow), Toff none and simplex; offset +nnn / -nnn in 10 kHz (-000 simplex),
// with none given the usual one for the band; Rnnk / Rnnm the range.
typedef struct {
	uint32_t hz;		// 0: none
	int32_t offset;		// transmit = hz + offset
	uint8_t said_offset;	// the beacon says it (else the band's usual one)
	uint16_t tone;		// to send: CTCSS 0.1 Hz, DCS 0x8000 | code; 0 none
	uint16_t rtone;		// to listen for (Cnnn, or DCS): as tone
	uint8_t narrow, burst;	// narrow FM; 1750 Hz tone burst
	uint16_t range_km;	// 0: not said
} aprs_qsy_t;
int aprs_qsy(const char *name, const char *comment, aprs_qsy_t *q);	// 1 if there is one
