// SPDX-License-Identifier: GPL-3.0-or-later
// APRS changes: Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: APRS (see aprs.h). The demodulator moved to afsk.c, the frames to ax25.c, the formats to aprs_fmt.c;
// here: what the radio does with them. Defaults and limits follow the APRS LoRa+ tracker where they apply on 2 m FM.
#include "aprs.h"
// EA7JRS: the MESSAGES inbox (inbox.c), weak: host tests link without it
#include "inbox.h"
extern void inbox_add(int type, const char *from, const char *text) __attribute__((weak));
#include "afsk.h"
#include "port.h"
#include "c7000.h"
#include "board.h"
#include "ui.h"
#include "radio.h"
#include "rf.h"
#include "gps.h"
#include "geo.h"
#include "settings.h"
#include "flash.h"
#include "mini.h"

station_t stations[NSTATIONS];
int nstations;
uint32_t aprs_frames, aprs_bad;
aprs_store_t aprs_store;
char aprs_digi_by[10];
uint8_t aprs_digi_h, aprs_digi_m;
uint16_t aprs_digi_min;
aprs_cfg_t aprs_cfg;
static int changed, msg_new;
static void team_heard(const char *call); static void team_message(const char *from, const char *text);	// (the group watch, below)
int aprs_new(void) { int c = changed; changed = 0; return c; }
int aprs_msg_new(void) { int c = msg_new; msg_new = 0; return c; }
static char emerg_call[10];
int aprs_emerg_new(char call[10]) { if (!emerg_call[0]) return 0; strcpy(call, emerg_call); emerg_call[0] = 0; return 1; }

const char aprs_syms[NSYMS][3] = { "/[", "/>", "/-", "/s", "/Y", "/b", "/<", "/j", "/k", "/R", "/;", "/'", "/O", "/$" };
const char *const aprs_sb_names[N_SB] = { "Standard", "Walking", "Cycling", "Driving", "Sailing" };
const uint8_t aprs_status_every[N_STATUS_EVERY] = { 0, 1, 3, 6 };
const uint16_t aprs_txd_ms[N_TXD] = { 150, 250, 350, 500 };
const char *aprs_fec_name(int f) { static const char *const n[FEC_N] = { "AX.25", "FX.25 16", "FX.25 32", "FX.25 64", "IL2P+CRC" }; return f >= 0 && f < FEC_N ? n[f] : "AX.25"; }

// SmartBeaconing (HamHUD's): below slow km/h every slow_s, above fast km/h every fast_s, in between fast_s x fast / speed;
// on a turn of turn_min + slope / mph degrees, at most every min_s. Standard: the usual APRS values (the APRS LoRa+
// tracker's "APRS estandar"); the others a little quicker or slower for each way of moving, kept kind to a shared 2 m
// channel
static const struct { uint16_t slow_s; uint8_t slow; uint16_t fast_s; uint8_t fast, min_s, turn_min; uint16_t slope; } sbp[N_SB] = {
	{ 1800, 5, 90, 100, 15, 30, 240 },	// Standard
	{ 1800, 2, 180, 10, 30, 30, 60 },	// Walking
	{ 1800, 4, 120, 30, 20, 25, 100 },	// Cycling
	{ 1800, 10, 90, 100, 15, 25, 240 },	// Driving
	{ 1800, 2, 300, 25, 30, 20, 60 },	// Sailing
};

// ---- settings: two 4 KB sectors used in turn, as settings.c does ----
#define CFG_MAGIC 0x41505231u	// "APR1"
static uint32_t cfg_sum(const aprs_cfg_t *c)
{
	const uint8_t *p = (const uint8_t *)c; uint32_t h = 2166136261u;
	for (uint32_t i = 0; i < sizeof *c - 4; i++) h = (h ^ p[i]) * 16777619u;
	return h;
}
static int cfg_dirty; static uint32_t cfg_wait;
static void cfg_defaults(void)
{
	memset(&aprs_cfg, 0, sizeof aprs_cfg);
	aprs_cfg.magic = CFG_MAGIC;
	aprs_cfg.fec = FEC_AX25;		// as the tracker: plain AX.25 unless chosen (FX.25 and IL2P take longer on the air)
	aprs_cfg.fmt = FMT_PLAIN;
	aprs_cfg.alt = 1; aprs_cfg.dao = 1;
	aprs_cfg.mice = MICE_M1;		// En route
	aprs_cfg.queries = 0; aprs_cfg.alert = 1;	// (1.3: queries off until chosen in Setup: nobody else makes this radio transmit)
	aprs_cfg.txd = 1;
	strcpy(aprs_cfg.comment, "WaveX DM-32");
}
// 1.5: the record grew by the group list (aprs.h, at its end): one written by 1.4 (the same up to the status text, then
// seq and check) is taken over as it is, with no group yet; it is written in the new layout at the next change
_Static_assert(__builtin_offsetof(aprs_cfg_t, team) == 112, "1.4's record: 112 bytes, then seq and check");
static int cfg_read(uint32_t addr, aprs_cfg_t *c)
{
	if (flash_read(addr, c, sizeof *c) && c->magic == CFG_MAGIC && c->check == cfg_sum(c)) return 1;
	struct { uint8_t head[__builtin_offsetof(aprs_cfg_t, team)]; uint32_t seq, check; } o;
	if (!flash_read(addr, &o, sizeof o)) return 0;
	uint32_t h = 2166136261u, m;
	for (uint32_t i = 0; i < sizeof o - 4; i++) h = (h ^ ((const uint8_t *)&o)[i]) * 16777619u;
	memcpy(&m, o.head, 4);
	if (m != CFG_MAGIC || o.check != h) return 0;
	memset(c, 0, sizeof *c); memcpy(c, o.head, sizeof o.head); c->seq = o.seq;
	return 1;
}
static void cfg_load(void)
{
	aprs_cfg_t a, b;				// (on the stack: once, at power on)
	int ga = cfg_read(FLASH_APRS, &a), gb = cfg_read(FLASH_APRS2, &b);
	if (ga && (!gb || a.seq >= b.seq)) aprs_cfg = a;
	else if (gb) aprs_cfg = b;
	else cfg_defaults();
	aprs_cfg.comment[sizeof aprs_cfg.comment - 1] = 0; aprs_cfg.status[sizeof aprs_cfg.status - 1] = 0;
	for (int i = 0; i < APRS_TEAM; i++) aprs_cfg.team[i][9] = 0;
	if (aprs_cfg.fec >= FEC_N) aprs_cfg.fec = 0;
	if (aprs_cfg.fmt >= FMT_N) aprs_cfg.fmt = 0;
	if (aprs_cfg.sb >= N_SB) aprs_cfg.sb = 0;
	if (aprs_cfg.sym > NSYMS) aprs_cfg.sym = 0;
	if (aprs_cfg.mice > MICE_M6) aprs_cfg.mice = MICE_M1;
	if (aprs_cfg.status_n >= N_STATUS_EVERY) aprs_cfg.status_n = 0;
	if (aprs_cfg.txd >= N_TXD) aprs_cfg.txd = 1;
}
static void cfg_save(void)
{
	aprs_cfg.seq++;
	aprs_cfg.check = cfg_sum(&aprs_cfg);
	flash_save(aprs_cfg.seq & 1 ? FLASH_APRS : FLASH_APRS2, &aprs_cfg, sizeof aprs_cfg);
}
void aprs_cfg_dirty(void) { cfg_dirty = 1; cfg_wait = 0; }

// the messages: kept over power off (the same two-sector scheme)
#define MSG_MAGIC 0x41504D31u	// "APM1"
static int msgs_dirty; static uint32_t msgs_wait;
static uint32_t store_sum(void)
{
	const uint8_t *p = (const uint8_t *)&aprs_store; uint32_t h = 2166136261u;
	for (uint32_t i = 0; i < sizeof aprs_store - 4; i++) h = (h ^ p[i]) * 16777619u;
	return h;
}
static int store_ok(uint32_t addr)
{
	return flash_read(addr, &aprs_store, sizeof aprs_store) && aprs_store.magic == MSG_MAGIC && aprs_store.check == store_sum() && aprs_store.n <= NMSGS;
}
static void msgs_load(void)
{
	uint32_t h[2], sa = 0, sb = 0;		// the newer good copy; read whole into its place (no second buffer)
	if (flash_read(FLASH_APMSG, h, sizeof h) && h[0] == MSG_MAGIC) sa = h[1];
	if (flash_read(FLASH_APMSG2, h, sizeof h) && h[0] == MSG_MAGIC) sb = h[1];
	uint32_t first = sa >= sb ? FLASH_APMSG : FLASH_APMSG2, second = sa >= sb ? FLASH_APMSG2 : FLASH_APMSG;
	if (!store_ok(first) && !store_ok(second)) { memset(&aprs_store, 0, sizeof aprs_store); aprs_store.magic = MSG_MAGIC; }
	for (int i = 0; i < aprs_store.n; i++) {
		aprs_msg_t *m = &aprs_store.m[i];
		m->call[9] = 0; m->text[sizeof m->text - 1] = 0; m->id[5] = 0;
		if (m->state == MS_SENDING) m->state = MS_FAILED;	// it was still waiting for its ack: not delivered
	}
}
static void msgs_save(void)
{
	aprs_store.seq++;
	aprs_store.check = store_sum();
	flash_save(aprs_store.seq & 1 ? FLASH_APMSG : FLASH_APMSG2, &aprs_store, sizeof aprs_store);
}
static void msgs_changed(void) { msgs_dirty = 1; msgs_wait = 0; }

// ---- small things ----
static uint32_t now_ms, rnd_s = 0x2545F491u;
static uint32_t rnd(uint32_t n) { rnd_s ^= rnd_s << 13; rnd_s ^= rnd_s >> 17; rnd_s ^= rnd_s << 5; return n ? rnd_s % n : 0; }
void aprs_my_call(char *out)
{
	char *p = out;
	for (int i = 0; i < 6 && saved.call[i]; i++) *p++ = saved.call[i];
	if (saved.ssid) { *p++ = '-'; if (saved.ssid >= 10) *p++ = '1'; *p++ = (char)('0' + saved.ssid % 10); }
	*p = 0;
}
static int is_me(const char *call) { char m[10]; aprs_my_call(m); return m[0] && !strcmp(call, m); }
static uint16_t hash(const uint8_t *f, int len)	// a frame's source, destination and text (not the path)
{
	int a = ax25_addr_end(f, len);
	uint8_t t[14];
	for (int i = 0; i < 14; i++) t[i] = f[i] & (i == 6 || i == 13 ? 0x1E : 0xFE);
	uint16_t h = ax25_fcs(t, 14);
	return (uint16_t)(h ^ ax25_fcs(f + a, len - a) * 31u);
}

// ---- the frame: destination, you, the path from Settings ----
static int path_sel;
void aprs_set_path(int sel) { path_sel = sel >= 0 && sel <= 4 ? sel : 0; }
static int frame(uint8_t *f, int max, const char *dest, const char *info, int il, int with_path)
{
	if (!saved.call[0] || il + 7 * 4 + 2 > max) return 0;
	int n = 0;
	ax25_put_addr(f + n, dest, 0, 0, 0); n += 7;
	int last = !with_path || (path_sel == 4 && radio_aprs_hz() != 145825000u);
	ax25_put_addr(f + n, saved.call, saved.ssid, last, 0); n += 7;
	if (!last) {
		// 1.2: the path from Settings > Zones & region > APRS path (GitHub #15)
		// On the satellite frequency (145.825 MHz: the ISS and the other APRS digipeaters in orbit) the path is
		// ARISS,WIDE2-1
		if (radio_aprs_hz() == 145825000u) { ax25_put_addr(f + n, "ARISS", 0, 0, 0); n += 7; ax25_put_addr(f + n, "WIDE2", 1, 1, 0); n += 7; }
		else if (path_sel == 0) { ax25_put_addr(f + n, "WIDE1", 1, 0, 0); n += 7; ax25_put_addr(f + n, "WIDE2", 1, 1, 0); n += 7; }
		else if (path_sel == 1) { ax25_put_addr(f + n, "WIDE2", 1, 1, 0); n += 7; }
		else if (path_sel == 2) { ax25_put_addr(f + n, "WIDE2", 2, 1, 0); n += 7; }
		else { ax25_put_addr(f + n, "WIDE1", 1, 1, 0); n += 7; }
	}
	f[n++] = 0x03; f[n++] = 0xF0;
	memcpy(f + n, info, (size_t)il);
	n += il;
	ax25_normalize(f, n);
	return n;
}

// ---- transmit: tone bits from the HR_C7000's tone sender, 1200 a second ----
static uint32_t t_next; static int tone_now, bits_out;
static void tone_bit(int tone, void *ctx)
{
	(void)ctx;
	if (tone != tone_now) { tone_now = tone; c7_tone_freq(tone ? 1200 : 2200); }
	t_next += 70000;		// 84 MHz / 1200 baud
	uint32_t spin = 0, t0 = board_ticks();
	while ((int32_t)(board_ticks() - t_next) < 0)
		if (++spin > 1000 && board_ticks() == t0) break;	// (the simulator's clock stands still)
	if (!(++bits_out & 63)) wd_feed();	// FX.25 / IL2P frames can take a few seconds
}
uint32_t aprs_tx_bits_sent(void)	// tests: the bits the last aprs_send_raw put out
{
	return (uint32_t)bits_out;
}
int aprs_send_raw(const uint8_t *f, int len)
{
	if (len < 16 || len > AX25_MAX) return 0;
	uint8_t *c = (uint8_t *)f;		// (the frames are ours, or KISS's buffer)
	ax25_normalize(c, len);			// the C bits the way IL2P rebuilds them, so its CRC matches
	int lead = aprs_txd_ms[aprs_cfg.txd < N_TXD ? aprs_cfg.txd : 1] * 3 / 20;	// flags (or 0x55 bytes): 8 bits at 1200 baud
	tone_now = 1; bits_out = 0;
	c7_tone(1200);
	t_next = board_ticks();
	ax25_tx_stream(c, len, aprs_cfg.fec, lead, tone_bit, 0);
	c7_tone(0);
	return 1;
}

// ---- your own emergency ----
static int emerg_on;
int aprs_emergency_on(void) { return emerg_on; }

// ---- the position beacon ----
static int beacons_sent, status_due, beacon_due;
static uint32_t beacon_wait_start;	// review item 2: a busy query answers within 60 s
static uint8_t txf[160];		// the frame being sent (beacons, status, messages, acks: one at a time)
static uint32_t since_beacon = 0xFFFFFFF;	// the SmartBeaconing clock: any beacon restarts it (P2 too)
static uint16_t last_course;
static int pos_frame(uint8_t *f, int max)
{
	char info[120], dest[8];
	aprs_pos_t q;
	memset(&q, 0, sizeof q);
	q.lat = gps.lat_e5; q.lon = gps.lon_e5;
	gps_best(&q.lat, &q.lon);		// (EA7JRS: standing still, the averaged position)
	int kmh = gps.speed_kmh10 / 10;
	q.speed = kmh >= 3 ? kmh : -1;		// standing still: no course or speed (GPS wander)
	q.course = kmh >= 3 && gps.hdg_conf ? (gps.hdg10 + 5) / 10 % 360 : -1;	// (EA7JRS: the filtered heading)
	q.alt = aprs_cfg.alt && gps.fix && gps.alt_ok ? gps.alt_dm / 10 : APRS_NOALT;	// (only from a 3D fix)
	if (aprs_cfg.sym && aprs_cfg.sym <= NSYMS) { q.sym_t = aprs_syms[aprs_cfg.sym - 1][0]; q.sym_c = aprs_syms[aprs_cfg.sym - 1][1]; }
	else aprs_sym_for_ssid(saved.ssid, &q.sym_t, &q.sym_c);
	q.msg_cap = 1; q.dao = aprs_cfg.dao; q.mice = aprs_cfg.mice;
	q.comment = aprs_cfg.comment;
	int fmt = aprs_cfg.fmt < FMT_N ? aprs_cfg.fmt : 0;
	if (emerg_on) { fmt = FMT_MICE; q.mice = MICE_EMERG; q.comment = "EMERGENCY"; }	// Mic-E Emergency, and the word for those who read the text
	int il = aprs_info_pos(&q, fmt, info, sizeof info, dest);
	return frame(f, max, fmt == FMT_MICE ? dest : APRS_TOCALL, info, il, 1);
}
int aprs_beacon_frame(uint8_t *out, int max) { return pos_frame(out, max); }	// (the tests look at it)
int aprs_beacon_now(void)
{
	int n = pos_frame(txf, sizeof txf);
	if (!n) return 0;
	aprs_send_raw(txf, n);
	beacons_sent++;
	since_beacon = 0; last_course = gps.course10;
	int every = aprs_status_every[aprs_cfg.status_n < N_STATUS_EVERY ? aprs_cfg.status_n : 0];
	if (every && beacons_sent % every == 0) status_due = 1;
	return 1;
}

// ---- the stations heard ----
// 1.5 (GitHub #75: APRS times far from the real time): the local time, or hour 255 while the radio has no time yet (no
// GPS time, not set by hand: the clock then runs from 12:00 at power-on); the app then shows how long ago
static void hhmm(uint8_t *h, uint8_t *m) { *h = gps.tod_ok ? rv.hour : 255; *m = rv.minute; }
uint16_t aprs_now_min(void) { return (uint16_t)(now_ms / 60000); }
static station_t *st_get(const char *key)
{
	for (int i = 0; i < nstations; i++) if (!strcmp(stations[i].call, key)) return &stations[i];
	memmove(&stations[1], &stations[0], sizeof stations[0] * (NSTATIONS - 1));	// new: at the top, the oldest falls off
	station_t *s = &stations[0];
	memset(s, 0, sizeof *s);
	strcpy(s->call, key);
	s->lat_e5 = s->lon_e5 = 0x7FFFFFFF; s->alt = -32768; s->course = s->speed = -1; s->wx_temp = APRS_NOTEMP; s->wx_hum = -1; s->wx_dir = -1; s->wx_wind = s->wx_gust = s->wx_rain = 255; s->wx_press = 0;
	if (nstations < NSTATIONS) nstations++;
	return s;
}
// drop a station from the heard list (its card, key 9)
void aprs_station_del(int i)
{
	if (i < 0 || i >= nstations) return;
	memmove(&stations[i], &stations[i + 1], sizeof stations[0] * (size_t)(nstations - 1 - i));
	nstations--;
	changed = 1;
}
static void st_update(const aprs_pkt_t *p, int kind)
{
	int obj = p->type == AP_OBJECT || p->type == AP_ITEM;	// (a message only notes its sender as heard)
	station_t *s = st_get(obj ? p->name : p->src);
	s->count++; hhmm(&s->hour, &s->minute); s->up_min = aprs_now_min(); s->kind = (uint8_t)kind;
	strcpy(s->via, p->via);
	if (p->via[0]) s->flags |= ST_DIGI; else s->flags &= (uint8_t)~ST_DIGI;
	if (p->msg_cap) s->flags |= ST_MSG;
	{ size_t l = strlen(s->call); if (l > 3 && !strcmp(s->call + l - 3, "-12")) s->flags &= (uint8_t)~ST_MSG; }	// -12: a one-way tracker, no messages to it
	if (obj) { s->flags |= ST_OBJ; if (p->killed) s->flags |= ST_KILLED; else s->flags &= (uint8_t)~ST_KILLED; }
	if (p->emergency) { if (!(s->flags & ST_EMERG)) strcpy(emerg_call, s->call); s->flags |= ST_EMERG; }	// (a new one: the alert)
	else if (p->lat != APRS_NOPOS || p->type == AP_STATUS) s->flags &= (uint8_t)~ST_EMERG;			// its next report without it: over
	if (p->telem) { s->tl_n = (uint8_t)(p->telem | (p->tl_hasbits ? 8 : 0)); s->tl_bits = p->tl_bits; for (int i = 0; i < 5; i++) s->tl[i] = i < p->telem ? p->tl_a[i] : 0; }
	if (p->phg_km) s->phg_km = (uint8_t)(p->phg_km > 255 ? 255 : p->phg_km);
	if (p->dev) s->dev = p->dev;
	if (p->lat != APRS_NOPOS) {
		s->lat_e5 = p->lat; s->lon_e5 = p->lon; s->sym_t = p->sym_t; s->sym_c = p->sym_c;
		s->course = p->course; s->speed = p->speed;
		s->alt = p->alt != APRS_NOALT && p->alt > -32768 && p->alt < 32767 ? (int16_t)p->alt : -32768;
	}
	if (p->type == AP_WX) { s->flags |= ST_WX; s->wx_temp = p->wx_temp; s->wx_hum = (int8_t)p->wx_hum; s->wx_dir = p->wx_dir; s->wx_wind = (uint8_t)(p->wx_wind < 0 ? 255 : p->wx_wind > 254 ? 254 : p->wx_wind); s->wx_press = p->wx_press > 0 ? p->wx_press : s->wx_press; s->wx_gust = (uint8_t)(p->wx_gust < 0 ? 255 : p->wx_gust > 254 ? 254 : p->wx_gust); s->wx_rain = (uint8_t)(p->wx_rain < 0 ? 255 : p->wx_rain > 254 ? 254 : p->wx_rain); }
	const char *t = p->type == AP_MICE && !p->text[0] ? aprs_mice_names[p->mice < 9 ? p->mice : 0] : p->text;
	if (p->type == AP_MICE && p->mice == MICE_EMERG) t = "EMERGENCY";
	if (t[0] && p->type != AP_MSG && p->type != AP_ACK && p->type != AP_REJ && p->type != AP_QUERY && p->type != AP_TELEM && p->type != AP_BULLETIN) {
		strncpy(s->text, t, sizeof s->text - 1); s->text[sizeof s->text - 1] = 0;
	}
	changed = 1;
}

// ---- messages ----
#define msg_seq (aprs_store.msg_seq)
static aprs_msg_t *msg_add(void)
{
	if (aprs_nmsgs >= NMSGS) {			// full: the oldest that isn't still being sent goes
		int k = 0; while (k < NMSGS - 1 && aprs_msgs[k].state == MS_SENDING) k++;
		memmove(&aprs_msgs[k], &aprs_msgs[k + 1], sizeof aprs_msgs[0] * (size_t)(NMSGS - 1 - k));
		aprs_nmsgs = NMSGS - 1;
	}
	aprs_msg_t *m = &aprs_msgs[aprs_nmsgs++];
	memset(m, 0, sizeof *m);
	hhmm(&m->hour, &m->minute);
	return m;
}
int aprs_msg_send(const char *to, const char *text)
{
	char call[8]; int ssid;
	if (!saved.call[0] || !text[0] || !ax25_parse_call(to, (int)strlen(to), call, &ssid)) return 0;
	aprs_msg_t *m = msg_add();
	strncpy(m->call, to, 9);
	for (int i = 0; m->call[i]; i++) if (m->call[i] >= 'a' && m->call[i] <= 'z') m->call[i] = (char)(m->call[i] - 32);
	strncpy(m->text, text, sizeof m->text - 1);
	if (!aprs_group_addr(m->call)) {			// to a group: no number, no ack asked
		msg_seq = (uint8_t)(msg_seq % 99 + 1);			// 01..99
		m->id[0] = (char)('0' + msg_seq / 10); m->id[1] = (char)('0' + msg_seq % 10); m->id[2] = 0;
	}
	m->state = MS_SENDING; m->tries = 0; m->next_ms = now_ms;
	changed = 1; msgs_changed();
	return 1;
}
static struct { char to[10]; char id[6]; } acks[4];	// acks to send
static int nacks;
static void ack_queue(const char *to, const char *id)
{
	for (int i = 0; i < nacks; i++) if (!strcmp(acks[i].to, to) && !strcmp(acks[i].id, id)) return;
	if (nacks == 4) { memmove(&acks[0], &acks[1], sizeof acks[0] * 3); nacks = 3; }
	strcpy(acks[nacks].to, to); strcpy(acks[nacks].id, id); nacks++;
}
static char reply_to[10], reply_text[68];		// the answer to a directed query (no ack wanted)
static void got_ack(const char *from, const char *id, int rej)
{
	for (int i = 0; i < aprs_nmsgs; i++) {
		aprs_msg_t *m = &aprs_msgs[i];
		if (m->state == MS_SENDING && !strcmp(m->call, from) && !strcmp(m->id, id)) { m->state = rej ? MS_REJECTED : MS_ACKED; changed = 1; msgs_changed(); }
	}
}
static void query(const aprs_pkt_t *p, const char *path)	// ?APRSP ?APRSS ?APRSD ?APRST ?PING? and the general ?APRS?
{
	if (!aprs_cfg.queries || !saved.call[0]) return;
	const char *q = p->text;
	if (!p->to[0]) {					// general: everyone answers, at a random time within a minute
		if (!strcmp(q, "?APRS?") || !memcmp(q, "?APRS? ", 7)) beacon_due = (int)(5000 + rnd(55000)) + 1;
		return;
	}
	if (!strcmp(q, "?APRSP") || !strcmp(q, "?APRS?")) beacon_due = (int)(2000 + rnd(8000)) + 1;
	else if (!strcmp(q, "?APRSS")) status_due = 1;
	else if (!strcmp(q, "?APRSD")) {			// the stations heard direct
		char *o = reply_text, *e = reply_text + sizeof reply_text - 1;
		const char *h = "Directs="; while (*h) *o++ = *h++;
		for (int i = 0; i < nstations && o < e - 10; i++)
			if (!stations[i].via[0] && !(stations[i].flags & ST_OBJ)) { *o++ = ' '; for (const char *c = stations[i].call; *c && o < e; c++) *o++ = *c; }
		*o = 0;
		strcpy(reply_to, p->src);
	} else if (!strcmp(q, "?APRST") || !strcmp(q, "?PING?")) {	// the path the query came by
		char *o = reply_text, *e = reply_text + sizeof reply_text - 1;
		for (const char *c = path; *c && o < e; c++) *o++ = *c;
		*o = 0;
		strcpy(reply_to, p->src);
	}
}
static void got_message(const aprs_pkt_t *p, const char *path)
{
	if (p->type == AP_BULLETIN) {
		for (int i = 0; i < aprs_nmsgs; i++)
			if (aprs_msgs[i].state == MS_BULLETIN && !strcmp(aprs_msgs[i].call, p->src) && !strcmp(aprs_msgs[i].text, p->text)) return;
		aprs_msg_t *m = msg_add();
		strcpy(m->call, p->src); memcpy(m->id, p->to, 5); m->id[5] = 0; strcpy(m->text, p->text); m->state = MS_BULLETIN;
		changed = 1; msgs_changed();
		if (inbox_add) inbox_add(IN_APRS, p->src, p->text);	// (EA7JRS)
		return;
	}
	if (!is_me(p->to)) return;				// ("EA7JRS" when your SSID is 0)
	if (p->type == AP_ACK || p->type == AP_REJ) { got_ack(p->src, p->id, p->type == AP_REJ); return; }
	if (p->id[0]) ack_queue(p->src, p->id);			// every copy is acknowledged (the first ack may be lost)
	if (p->ackid[0]) got_ack(p->src, p->ackid, 0);		// APRS 1.1 reply-ack
	if (p->type == AP_QUERY) { query(p, path); return; }
	for (int i = 0; i < aprs_nmsgs; i++) {			// already have it
		aprs_msg_t *m = &aprs_msgs[i];
		if (m->state == MS_GOT && !strcmp(m->call, p->src) && (p->id[0] ? !strcmp(m->id, p->id) : !strcmp(m->text, p->text))) return;
	}
	aprs_msg_t *m = msg_add();
	strcpy(m->call, p->src); strcpy(m->id, p->id); strcpy(m->text, p->text); m->state = MS_GOT;
	msg_new++; changed = 1; msgs_changed();
	if (inbox_add) inbox_add(IN_APRS, p->src, p->text);	// (EA7JRS)
	team_message(p->src, p->text);			// "ping" (answered with Answer queries on)
}

// ---- the digipeater: fill-in WIDE1-1 (the New-N paradigm) and your own call, traced, each frame once in 30 s ----
static struct { uint16_t h; uint32_t at; } dupes[12];
static int dupe(uint16_t h)
{
	for (int i = 0; i < 12; i++) if (dupes[i].h == h && dupes[i].at && now_ms - dupes[i].at < 30000) return 1;
	memmove(&dupes[1], &dupes[0], sizeof dupes[0] * 11);
	dupes[0].h = h; dupes[0].at = now_ms ? now_ms : 1;
	return 0;
}
static uint8_t digi_f[AX25_MAX]; static int digi_len; static uint32_t digi_at;
static void digipeat(const uint8_t *f, int len)
{
	int a = ax25_addr_end(f, len), nd = (a - 14) / 7;
	char c[10];
	int i = 0;
	while (i < nd && (f[14 + 7 * i + 6] & 0x80)) i++;	// the first digipeater not yet used
	if (i >= nd) return;
	const uint8_t *d = f + 14 + 7 * i;
	ax25_get_addr(d, c);
	int mine = is_me(c), wide11 = !strcmp(c, "WIDE1-1");
	if (!mine && !wide11) return;
	if (len + 7 > AX25_MAX) return;
	uint8_t *o = digi_f; int n;
	if (mine || nd >= 8) {					// your call: used; WIDE1-1 with no room left: your call in its place
		memcpy(o, f, (size_t)len); n = len;
		ax25_put_addr(o + 14 + 7 * i, saved.call, saved.ssid, i == nd - 1, 1);
	} else {						// WIDE1-1 -> YOURCALL*,WIDE1* (traced)
		memcpy(o, f, (size_t)(14 + 7 * i)); n = 14 + 7 * i;
		ax25_put_addr(o + n, saved.call, saved.ssid, 0, 1); n += 7;
		ax25_put_addr(o + n, "WIDE1", 0, i == nd - 1, 1); n += 7;
		memcpy(o + n, f + 14 + 7 * (i + 1), (size_t)(len - 14 - 7 * (i + 1))); n += len - 14 - 7 * (i + 1);
	}
	digi_len = n; digi_at = now_ms;
}

// ---- a frame heard ----
static void on_frame(const uint8_t *f, int len, int kind, int fixed)
{
	(void)fixed;
	aprs_frames++;
	port_kiss_ax25(f, len);					// KISS mode: to the PC
	static aprs_pkt_t p;
	if (!aprs_parse(f, len, &p)) return;
	uint16_t h = hash(f, len);
	int seen = dupe(h);
	if (!p.third) team_heard(p.src);			// the group watch: heard just now
	char me[10]; aprs_my_call(me);
	if (me[0] && !strcmp(p.src, me) && !p.third) {		// your own packet, repeated: who by
		if (p.via[0]) { strcpy(aprs_digi_by, p.via); hhmm(&aprs_digi_h, &aprs_digi_m); aprs_digi_min = aprs_now_min(); changed = 1; }
		return;
	}
	if (aprs_cfg.digi && !seen && rf.hz == radio_aprs_hz() && saved.call[0] && !p.third) digipeat(f, len);
	st_update(&p, kind);
	if (p.type == AP_MSG || p.type == AP_ACK || p.type == AP_REJ || p.type == AP_BULLETIN || p.type == AP_QUERY) {
		char path[60];				// the path it came by: "SRC>DST,DIGI*,..." (for ?APRST)
		int a = ax25_addr_end(f, len), k = 0;
		k += ax25_get_addr(f + 7, path + k); path[k++] = '>';
		k += ax25_get_addr(f, path + k);
		for (int i = 14; i < a && k < (int)sizeof path - 12; i += 7) { path[k++] = ','; k += ax25_get_addr(f + i, path + k); if (f[i + 6] & 0x80) path[k++] = '*'; }
		path[k] = 0;
		got_message(&p, path);
	}
}

// EA7JRS (Copyright (C) 2026 Manuel - EA7JRS): a Yaesu radio's position heard in C4FM (its GPS inside the voice): on
// the list as a station, and for the group watch, as an APRS beacon would be. Its symbol by the model: a car for the
// mobiles, a house for the FT-991A, a repeater for the DR-1X / DR-2X, a person for the handhelds
void aprs_heard_c4fm(const char *call, int32_t lat_e5, int32_t lon_e5, const char *radio)
{
	char k[10]; int n = 0;
	while (n < 9 && call[n] && call[n] != ' ') { k[n] = call[n]; n++; }
	k[n] = 0;
	if (!n) return;
	station_t *s = st_get(k);
	s->count++; hhmm(&s->hour, &s->minute); s->up_min = aprs_now_min(); s->kind = RXK_C4FM;
	s->via[0] = 0; s->flags &= (uint8_t)~(ST_DIGI | ST_EMERG);
	s->lat_e5 = lat_e5; s->lon_e5 = lon_e5; s->course = s->speed = -1; s->alt = -32768;
	s->sym_t = '/';
	s->sym_c = !radio ? '[' : radio[1] == 'T' && radio[2] == 'M' ? '>' : radio[0] == 'D' ? 'r' : !strcmp(radio, "FT-991A") ? '-' : '[';
	char t[sizeof s->text]; char *p = t; const char *w = "C4FM ";
	while (*w) *p++ = *w++;
	for (w = radio ? radio : "Yaesu"; *w && p < t + sizeof t - 1; ) *p++ = *w++;
	*p = 0; strcpy(s->text, t);
	changed = 1;
	team_heard(k);
}
// EA7JRS (Copyright (C) 2026 Manuel - EA7JRS): an M17 radio's position (its LSF's GNSS META): on the list as a station
// heard by M17, and for the group watch, as an APRS beacon would be. The symbol by its station type (a house fixed, a
// car mobile, a person handheld), its course, speed and altitude when it sent them, its META text as the comment
void aprs_heard_m17(const char *call, int32_t lat_e5, int32_t lon_e5, int type, int course, int speed_kmh, int alt_m, const char *text)
{
	char k[10]; int n = 0;
	while (n < 9 && call[n] && call[n] != ' ') { k[n] = call[n]; n++; }
	k[n] = 0;
	if (!n) return;
	station_t *s = st_get(k);
	s->count++; hhmm(&s->hour, &s->minute); s->up_min = aprs_now_min(); s->kind = RXK_M17;
	s->via[0] = 0; s->flags &= (uint8_t)~(ST_EMERG | ST_DIGI);
	s->lat_e5 = lat_e5; s->lon_e5 = lon_e5; s->course = (int16_t)course; s->speed = (int16_t)speed_kmh; s->alt = (int16_t)alt_m;
	s->sym_t = '/'; s->sym_c = type == 0 ? '-' : type == 1 ? '>' : '[';
	const char *w = text && text[0] ? text : type == 1 ? "M17 mobile" : type == 0 ? "M17 fixed" : "M17 GNSS";
	strncpy(s->text, w, sizeof s->text - 1); s->text[sizeof s->text - 1] = 0;
	changed = 1;
	team_heard(k);
}
const char *aprs_kind_name(int kind)			// the station screen's "Heard" line
{
	return kind == RXK_FX25 ? "FX.25" : kind == RXK_IL2P ? "IL2P" : kind == RXK_C4FM ? "C4FM" : kind == RXK_M17 ? "M17" : "AX.25";
}
#ifdef GALENA_SIM
#include <stdio.h>
void ui_aprs_list(void)			// tests: the stations heard (call, kind, lat, lon, text)
{
	printf("%d|", nstations);
	for (int i = 0; i < nstations; i++) printf("%s:%s:%ld:%ld:%s|", stations[i].call, aprs_kind_name(stations[i].kind), (long)stations[i].lat_e5, (long)stations[i].lon_e5, stations[i].text);
}
#endif
void aprs_init(void)
{
	cfg_load();
	msgs_load();
	afsk_init(on_frame);
	rnd_s ^= board_ticks();
}
static uint32_t emerg_left_ms;		// a timed emergency (EAI by message, man down): what is left
char aprs_eai_by[10];
void aprs_emergency(int on) { emerg_on = on; emerg_left_ms = 0; aprs_eai_by[0] = 0; if (on) since_beacon = 0xFFFFFFF; }	// (on: the first one at once)
void aprs_emergency_for(int minutes, const char *by)
{
	if (!emerg_on) since_beacon = 0xFFFFFFF;
	emerg_on = 1; emerg_left_ms = (uint32_t)minutes * 60000u;
	strncpy(aprs_eai_by, by, 9); aprs_eai_by[9] = 0;
}
uint32_t aprs_emergency_left_s(void) { return emerg_on ? (emerg_left_ms + 999) / 1000 : 0; }

// ---- the group watch (as the APRS LoRa+ tracker's, after Yaesu's ARTS and GM) and EAI by message ----
// Up to five callsigns. A member is IN while it has been heard within "OUT after" (and, if set, is within "Max
// distance"), OUT otherwise; the change is an event for the screen. Nobody is given for lost before that time has
// gone by since power on. With "Poll", whoever has been silent that long gets a "ping" message: this firmware and the
// tracker answer "pong, 73!". "EAI <code>" from a member starts your emergency for the time set, "EAI STOP <code>"
// ends it; the answer is "EAI ON nmin" / "EAI OFF". A wrong code or sender gets no answer.
aprs_team_t aprs_team[APRS_TEAM];
const uint8_t aprs_team_out_min[N_TEAM_OUT] = { 10, 5, 15, 30, 60 };
const uint8_t aprs_team_km[N_TEAM_KM] = { 0, 5, 10, 25, 50, 100 };
const uint8_t aprs_team_poll_min[N_TEAM_POLL] = { 0, 2, 5, 10 };
const uint8_t aprs_eai_min[N_EAI_MIN] = { 10, 1, 3, 5, 20, 30, 50 };
const uint8_t aprs_mandown_min[N_MANDOWN] = { 0, 5, 10, 20, 30 };
static uint32_t team_ms, team_up_s, team_poll_s[APRS_TEAM];
static uint8_t team_ev[APRS_TEAM];		// a change not yet told
int aprs_team_slot(const char *call)
{
	for (int i = 0; i < APRS_TEAM; i++) {
		const char *m = aprs_cfg.team[i];
		if (!m[0]) continue;
		int n = 0, dash = 0;
		while (m[n] && m[n] == call[n]) { if (m[n] == '-') dash = 1; n++; }
		if (!m[n] && (!call[n] || (call[n] == '-' && !dash))) return i;	// the same, or a member written with no SSID
	}
	return -1;
}
int aprs_team_toggle(const char *call)
{
	int k = -1, n = 0;
	for (int i = 0; i < APRS_TEAM; i++) if (!strcmp(aprs_cfg.team[i], call)) k = i;
	if (k >= 0) aprs_cfg.team[k][0] = 0;
	else {
		for (int i = 0; i < APRS_TEAM && k < 0; i++) if (!aprs_cfg.team[i][0]) k = i;
		if (k < 0) return -1;
		strncpy(aprs_cfg.team[k], call, 9); aprs_cfg.team[k][9] = 0;
		aprs_team[k].state = TEAM_UNKNOWN; aprs_team[k].ever = 0; aprs_team[k].heard_s = 0; team_ev[k] = 0;
		for (int i = 0; i < nstations; i++) if (!strcmp(stations[i].call, call)) { aprs_team[k].ever = 1; aprs_team[k].state = TEAM_IN; }	// on the list: heard, in range (no alert for this)
	}
	for (int i = 0; i < APRS_TEAM; i++) if (aprs_cfg.team[i][0]) n++;
	aprs_cfg_dirty();
	return n;
}
int aprs_team_event(char call[10])
{
	for (int i = 0; i < APRS_TEAM; i++) if (team_ev[i]) { int e = team_ev[i]; team_ev[i] = 0; strcpy(call, aprs_cfg.team[i]); return e; }
	return 0;
}
static const char *team_addr(int i, char *t)	// where to write to a member: its call as last heard, or as written
{
	for (int k = 0; k < nstations; k++) if (aprs_team_slot(stations[k].call) == i) return stations[k].call;
	strcpy(t, aprs_cfg.team[i]); return t;
}
int aprs_team_ping(int slot)
{
	int n = 0; char t[10];
	for (int i = 0; i < APRS_TEAM; i++) if (aprs_cfg.team[i][0] && (slot < 0 || slot == i) && aprs_msg_send(team_addr(i, t), "ping")) { n++; team_poll_s[i] = 0; }
	return n;
}
int aprs_team_say(const char *text)
{
	int n = 0; char t[10];
	for (int i = 0; i < APRS_TEAM; i++) if (aprs_cfg.team[i][0] && aprs_team[i].state == TEAM_IN && aprs_msg_send(team_addr(i, t), text)) n++;
	return n;
}
static void team_heard(const char *call)
{
	int i = aprs_team_slot(call);
	if (i >= 0) { aprs_team[i].heard_s = 0; aprs_team[i].ever = 1; team_poll_s[i] = 0; }
}
static void team_second(void)
{
	uint32_t out_s = (uint32_t)aprs_team_out_min[aprs_cfg.team_out < N_TEAM_OUT ? aprs_cfg.team_out : 0] * 60u;
	uint32_t km = aprs_team_km[aprs_cfg.team_km < N_TEAM_KM ? aprs_cfg.team_km : 0];
	uint32_t poll_s = (uint32_t)aprs_team_poll_min[aprs_cfg.team_poll < N_TEAM_POLL ? aprs_cfg.team_poll : 0] * 60u;
	if (team_up_s < 0xFFFFFF) team_up_s++;
	for (int i = 0; i < APRS_TEAM; i++) {
		aprs_team_t *m = &aprs_team[i];
		if (!aprs_cfg.team[i][0]) { m->state = TEAM_UNKNOWN; continue; }
		if (m->heard_s < 0xFFFFFF) m->heard_s++;
		int in = m->ever && m->heard_s < out_s;
		if (in && km && gps.fix)		// and near enough, when its position is known
			for (int k = 0; k < nstations; k++)
				if (aprs_team_slot(stations[k].call) == i && stations[k].lat_e5 != 0x7FFFFFFF && geo_metres_e5(gps.lat_e5, gps.lon_e5, stations[k].lat_e5, stations[k].lon_e5) > km * 1000u) in = 0;
		if (in && m->state != TEAM_IN) { m->state = TEAM_IN; team_ev[i] = TEAM_IN; changed = 1; }
		else if (!in && (m->state == TEAM_IN || (m->state == TEAM_UNKNOWN && team_up_s >= out_s))) {
			if (m->state == TEAM_IN) team_ev[i] = TEAM_OUT;
			m->state = TEAM_OUT; changed = 1;
		}
		if (poll_s && saved.call[0] && ++team_poll_s[i] >= poll_s && m->heard_s >= poll_s) aprs_team_ping(i);
	}
}
// "ping" to you: "pong, 73!", only with Setup > Answer queries on (as ?APRS?: off until chosen, so nobody else makes the
// radio transmit). 1.5: the tracker's "EAI <code>" (another station starting your emergency) is left out for the same reason
static void team_message(const char *from, const char *text)
{
	char u[5]; int n = 0;
	for (; n < 4 && text[n]; n++) u[n] = text[n] >= 'a' && text[n] <= 'z' ? (char)(text[n] - 32) : text[n];
	u[n] = 0;
	if (!strcmp(u, "PING") && !text[4] && aprs_cfg.queries) aprs_msg_send(from, "pong, 73!");
}
void aprs_samples(const int16_t *x, int n) { afsk_samples(x, n); }
void aprs_inject(const char *tnc2, int kind)	// the simulators and the web emulator: a frame as if heard
{
	static uint8_t f[AX25_MAX];
	int n = ax25_from_tnc2(tnc2, f, sizeof f);
	if (n) on_frame(f, n, kind, 0);
}

// ---- the timers: beacons, the queue, saving ----
static uint32_t clear_ms, gap_ms = 0xFFFF, slot_ms = 200;
static int first_fix_done;
static int send(const uint8_t *f, int n)		// on the APRS frequency; 0 if it couldn't go now
{
	if (!radio_aprs_raw(f, n)) return 0;
	gap_ms = 0; slot_ms = 100 + rnd(400);
	return 1;
}
static uint32_t beacon_every(int mode)	// the time between beacons now, ms (mode: saved.beacon, 6 an emergency; not 0 or 4)
{
	uint32_t due;
	if (mode > 13) return 0;			// an unknown stored index is Off, never a wild table read
	if (mode == 6) due = 60000;				// your emergency: every minute
	else if (mode <= 3 || mode >= 7) { static const uint16_t fixed_s[] = { 0, 300, 600, 1800, 0, 0, 0, 120, 120, 120, 180, 900, 1200, 3600 }; due = fixed_s[mode] * 1000u; }
	else {
		const int p = aprs_cfg.sb < N_SB ? aprs_cfg.sb : 0;
		int v = gps.speed_kmh10 / 10;
		uint32_t rate = v <= sbp[p].slow ? sbp[p].slow_s : v >= sbp[p].fast ? sbp[p].fast_s : (uint32_t)sbp[p].fast_s * sbp[p].fast / (uint32_t)v;
		if (rate > sbp[p].slow_s) rate = sbp[p].slow_s;
		due = rate * 1000u;
		if (v > sbp[p].slow && since_beacon >= sbp[p].min_s * 1000u) {	// corner pegging
			int turn = (int)gps.course10 - (int)last_course; if (turn < 0) turn = -turn; if (turn > 1800) turn = 3600 - turn;
			int mph = v * 621 / 1000; if (mph < 1) mph = 1;
			if (turn >= (sbp[p].turn_min + sbp[p].slope / mph) * 10) due = 0;
		}
	}
	return due;
}
#ifdef APRS_TEST_DUE
uint32_t aprs_test_beacon_every(int mode) { return beacon_every(mode); }	// tests: the interval table, 7..13 and unknown
#endif
// 1.5 (GitHub #75): for the APRS app's My beacon page. What holds the timed beacons now (0: nothing), and the seconds
// until the next one (0xFFFFFFFF: none timed)
const char *aprs_beacon_hold(uint32_t *next_s)
{
	int mode = emerg_on ? 6 : (saved.beacon <= 13 ? saved.beacon : 0);
	*next_s = 0xFFFFFFFFu;
	if (!mode) return "Off: # turns it on";
	if (!saved.call[0]) return "no callsign: * sets it";
	if (mode == 4) return "after you transmit";
	if (!gps.fix) return "Waiting for a GPS fix";
	if (!gps_good() && mode != 6) return "Poor fix (HDOP over 5)";
	uint32_t due = beacon_every(mode);
	*next_s = !first_fix_done || since_beacon >= due ? 0 : (due - since_beacon + 999) / 1000;
	return 0;
}
static void beacon_timers(uint32_t ms)
{
	if (since_beacon < 0xFFFFFFF) since_beacon += ms;
	int mode = emerg_on ? 6 : (saved.beacon <= 13 ? saved.beacon : 0);
	if (!mode || mode == 4 || !gps.fix || !saved.call[0]) return;	// (After TX: radio.c)
	if (!gps_good() && mode != 6) return;			// a poor fix (HDOP over 5): wait for a better one; an emergency goes anyway
	uint32_t due = beacon_every(mode);
	if (radio_digital() && due < 60000) due = 60000;		// over DMR a minute apart at least
	if (!first_fix_done) { first_fix_done = 1; due = 0; }	// the first fix after power on: a beacon at once
	if (since_beacon >= due) {
		const char *w = radio_beacon();
		if (radio_rx_busy() || !strcmp(w, "Channel busy") || !strcmp(w, "Transmitting")) since_beacon = due > 5000 ? due - 5000 : 0;	// again in 5 s
		else since_beacon = 0;
	}
}
void aprs_tick(uint32_t ms)
{
	now_ms += ms;
	if ((team_ms += ms) >= 1000) { team_ms -= 1000; team_second(); }
	if (emerg_on && emerg_left_ms) { if (emerg_left_ms > ms) emerg_left_ms -= ms; else { aprs_emergency(0); changed = 1; } }	// a timed emergency ends	// (a time heard long ago no longer counts)
	if (cfg_dirty && (cfg_wait += ms) > 3000) { cfg_dirty = 0; cfg_save(); }
	if (msgs_dirty && !rv.tx && (msgs_wait += ms) > 15000) { msgs_dirty = 0; msgs_save(); }	// (15 s: several changes, one write)
	if (gap_ms < 0xFFFF) gap_ms += ms;
	int here = rf.hz == radio_aprs_hz();
	if (here && (rf.open || radio_aprs_rx_busy())) clear_ms = 0; else if (clear_ms < 0xFFFFFF) clear_ms += ms;	// (1.5: a packet, heard or not)
	if (beacon_due && (beacon_due -= (int)ms) <= 0) beacon_due = -1;	// a query's answer: due now
	if (rv.tx) return;
	beacon_timers(ms);
	if (digi_len && now_ms - digi_at > 5000) digi_len = 0;	// too late to be useful
	if (gap_ms < 1500 || clear_ms < slot_ms) return;		// a gap after each of ours, the channel clear a moment
	uint8_t *f = txf;
	const int fmax = sizeof txf;
	char info[100];
	int n;
	if (digi_len && here) { if (radio_aprs_raw(digi_f, digi_len)) { digi_len = 0; gap_ms = 0; slot_ms = 100 + rnd(400); } return; }
	if (nacks && here) {
		n = aprs_info_ack(acks[0].to, acks[0].id, 0, info, sizeof info);
		n = frame(f, fmax, APRS_TOCALL, info, n, 1);
		if (n && send(f, n)) { memmove(&acks[0], &acks[1], sizeof acks[0] * 3); nacks--; }
		return;
	}
	if (reply_to[0] && here) {
		n = aprs_info_msg(reply_to, reply_text, "", info, sizeof info);
		n = frame(f, fmax, APRS_TOCALL, info, n, 1);
		if (n && send(f, n)) reply_to[0] = 0;
		return;
	}
	if (beacon_due < 0) {
		if (!gps.fix) { beacon_due = 0; beacon_wait_start = 0; return; }	// review M1: a new query starts its own 60 s
		const char *w = radio_beacon();
		if (!strcmp(w, "Channel busy") || !strcmp(w, "Transmitting")) {
			if (!beacon_wait_start) beacon_wait_start = now_ms;
			if (now_ms - beacon_wait_start >= 60000) { beacon_due = 0; beacon_wait_start = 0; return; }	// review item 2: 60 s
			beacon_due = 5000;	// the answer again in 5 s
		}
		else { beacon_due = 0; beacon_wait_start = 0; }	// review M1: the answer went out, so the next busy one gets its own 60 s
		return;
	}
	if (status_due) {
		n = aprs_info_status(aprs_cfg.status[0] ? aprs_cfg.status : "WaveX DM-32 APRS", info, sizeof info);
		n = frame(f, fmax, APRS_TOCALL, info, n, 1);
		if (!n || send(f, n)) status_due = 0;
		return;
	}
	for (int i = 0; i < aprs_nmsgs; i++) {			// your messages: again after 30, 60, 120, 240 s until acknowledged
		aprs_msg_t *m = &aprs_msgs[i];
		if (m->state != MS_SENDING || (int32_t)(now_ms - m->next_ms) < 0) continue;
		if (m->tries >= 5) { m->state = MS_FAILED; changed = 1; msgs_changed(); continue; }
		n = aprs_info_msg(m->call, m->text, m->id, info, sizeof info);
		n = frame(f, fmax, APRS_TOCALL, info, n, 1);
		if (n && send(f, n)) {
			if (!m->id[0]) { m->state = MS_GROUP; msgs_changed(); }	// to a group: once
			else { m->tries++; m->next_ms = now_ms + (30000u << (m->tries - 1)); }
			changed = 1;
		}
		return;
	}
}
