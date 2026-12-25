// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: TEXT with WaveX UV-32 / AR-5RM radios. Their format (wavex-uv32 main.c, the BK4819's data modem):
// 450 bit/s two-level FSK, preamble, the 4-byte sync 30 72 57 6C, a 32-byte packet: B5, sender, message number,
// part << 4 | parts (0 = a reply), 25 characters, a checksum (0x5A plus bytes 0-28), 55 55; all 32 bytes XORed with
// a sequence from 0xA5 (shift left, 0x1D on carry). A message (up to 50 characters, two parts) is repeated until the
// other radio replies (p[3] 0, p[4] = the sender, p[5] = the message number), up to eight tries.
// Receive here: the flat discriminator audio (the tap), sliced at 450 bit/s, sync searched both polarities.
// Transmit here: the physical layer's two outer levels at 4800 symbols/s, 10 2/3 symbols a bit.
// The BK4819 moves its FIFO as 16-bit words, high byte first: the UV-32 writes word = p[i+1] << 8 | p[i], so on the
// air the bytes go p[1] p[0] p[3] p[2] ... It also sends 2 bytes after the 32 (its receiver waits for 34).
// Receiving, both byte orders and both polarities are tried; the first good packet sets the order and polarity
// we send with (until then: the BK4819 order, normal polarity).
#include "wxtext.h"
// EA7JRS: the MESSAGES inbox (inbox.c), weak: host tests link without it
#include "inbox.h"
extern void inbox_add(int type, const char *from, const char *text) __attribute__((weak));
#include "mini.h"

wxtext_t wxt;
static uint8_t me;
static uint8_t sid;			// our message numbers
static int inv_tx, swap_tx = 1, learned;
// What we hear tells us their byte order for sure, but not which way to swing our own deviation: the receive tap can be
// inverted against the air (the FD6818 of section A is, the FD6818B isn't). So the transmit polarity is a best guess
// that changes with every try (messages) and every reply until one of our messages is confirmed: then it is kept.
static int rx_flip = 1, tx_locked, tx_try, base_swap = 1, base_inv;
// The deviation the UV-32's chip wants isn't known either: the tries step through three as well. Once anything was
// heard the byte order is theirs (the chip uses one FIFO both ways): polarity x deviation, 6 tries; before that the
// byte order changes too
static const uint16_t devs[3] = { 2500, 1500, 3500 };
static uint16_t dev_tx = 2500;
static void tx_pick(void)			// the order / polarity / deviation for this transmission
{
	if (tx_locked) return;
	inv_tx = base_inv ^ (tx_try & 1);
	if (learned) { swap_tx = base_swap; dev_tx = devs[(tx_try >> 1) % 3]; }
	else { swap_tx = base_swap ^ ((tx_try >> 1) & 1); dev_tx = devs[(tx_try >> 2) % 3]; }
	tx_try++;
}
uint16_t wxtext_dev(void) { return dev_tx; }
void wxtext_rx_inverted(int inv) { rx_flip = inv; }
void wxtext_refused(void) { if (wxt.sending) { wxt.sending = 0; wxt.log[wxt.out_slot].st = WX_FAIL; wxt.seq++; } }	// this frequency can't be sent on

static void scramble(uint8_t *p) { uint32_t l = 0xA5; for (int i = 0; i < 32; i++) { p[i] ^= (uint8_t)l; l = ((l << 1) ^ ((l & 0x80u) ? 0x1Du : 0u)) & 0xFFu; } }
static uint8_t sum(const uint8_t *p) { uint32_t a = 0x5A; for (int i = 0; i < 29; i++) a += p[i]; return (uint8_t)a; }

static void log_add(const char *t, int n, uint8_t st, uint8_t from)
{
	if (wxt.n == WXT_LOG) {
		memmove(&wxt.log[0], &wxt.log[1], sizeof wxt.log[0] * (WXT_LOG - 1));
		wxt.n--;
		if (wxt.out_slot > 0) wxt.out_slot--;		// the outgoing entry moves down with the rest
		else if (wxt.sending) { wxt.sending = 0; wxt.seq++; }	// it fell out: nothing left to confirm
	}
	wx_msg_t *m = &wxt.log[wxt.n++];
	int k = n > 50 ? 50 : n;
	memcpy(m->t, t, (size_t)k); m->t[k] = 0; m->st = st; m->from = from;
	wxt.seq++;
}

// ---- receive ----
static int32_t dc, lp[4]; static int lpi;
static uint32_t ph, sh;			// bit clock (2^16 a bit), the shift register
static int32_t acc; static int last_s;
static int collect, nbits, inv_rx;
static uint8_t rx[32];
static uint8_t join[50], join_have, join_from, join_id, join_total;
static int reply_due; static uint8_t reply_to, reply_id; static uint32_t reply_at;
static uint32_t now_ms;

static int check(uint8_t *p, const uint8_t *raw, int swap)
{
	for (int i = 0; i < 32; i++) p[i] = raw[swap ? i ^ 1 : i];
	scramble(p);
	return p[0] == 0xB5 && p[29] == sum(p);
}
static void take(void)
{
	uint8_t raw[32]; memcpy(raw, rx, 32);
	int sw = 1;
	if (!check(rx, raw, 1)) { if (!check(rx, raw, 0)) { wxt.bad++; return; } sw = 0; }
	wxt.good++;
	if (!learned) { learned = 1; base_swap = sw; base_inv = inv_rx ^ rx_flip; tx_try = 0; }	// answer the way they talk
	wxt.swap = (uint8_t)sw; wxt.inv = (uint8_t)inv_rx;
	if (rx[3] == 0) {				// a reply: does it confirm ours?
		if (wxt.sending && rx[4] == me && rx[5] == wxt.out_id) { wxt.sending = 0; wxt.log[wxt.out_slot].st = WX_OK; wxt.seq++; tx_locked = 1; }	// they read us: keep this way
		return;
	}
	int total = rx[3] & 15, part = rx[3] >> 4;
	if (total > 2 || part >= total) return;
	uint8_t from = rx[1], id = rx[2];
	if (wxt.has_last && wxt.last_from == from && wxt.last_id == id) {	// a repeat: our reply was missed
		if (part + 1 == total) { reply_due = 1; reply_to = from; reply_id = id; reply_at = now_ms + 250; }
		return;
	}
	if (join_from != from || join_id != id || !join_have) { join_from = from; join_id = id; join_total = (uint8_t)total; join_have = 0; memset(join, 0, sizeof join); }
	for (int i = 0; i < 25; i++) { uint8_t c = rx[4 + i]; join[part * 25 + i] = (uint8_t)(c == 0 || (c >= 0x20 && c < 0x7F) ? c : '?'); }
	join_have |= (uint8_t)(1 << part);
	if (join_have == (1 << join_total) - 1) {
		int n = 0; while (n < 50 && join[n]) n++;
		log_add((const char *)join, n, WX_GOT, from);
		if (inbox_add) { char c[6] = { 'R', 'a', 'd', 'i', 'o', 0 }; char t[52]; memcpy(t, join, (size_t)n); t[n] = 0; inbox_add(IN_WAVEX, c, t); }	// (EA7JRS)
		wxt.has_last = 1; wxt.last_from = from; wxt.last_id = id;
		join_have = 0;
		reply_due = 1; reply_to = from; reply_id = id; reply_at = now_ms + 250 + (uint32_t)(total - 1 - part) * 1000;
	}
}
// The warble is not for the ears (as on the UV-32): a packet coming in mutes the speaker until shortly after it
static uint32_t hush_until;	// (muted from the sync: voice could look like a preamble)
int wxtext_hush(void) { return collect || (int32_t)(hush_until - now_ms) > 0; }
static void bit_in(int b)
{
	if (collect) hush_until = now_ms + 600;
	if (collect) {
		int v = b ^ inv_rx;
		rx[nbits >> 3] = (uint8_t)((rx[nbits >> 3] << 1) | v);
		if (++nbits == 256) { collect = 0; take(); }
		return;
	}
	sh = sh << 1 | (uint32_t)b;
	int e0 = 0, e1 = 0;
	for (uint32_t x = sh ^ 0x3072576Cu; x; x &= x - 1) e0++;
	for (uint32_t x = sh ^ ~0x3072576Cu; x; x &= x - 1) e1++;
	if (e0 <= 2 || e1 <= 2) { collect = 1; nbits = 0; inv_rx = e1 <= 2; memset(rx, 0, sizeof rx); wxt.syncs++; }
}
// The normal FM audio (Text alerts: the speaker path, through the decoders' route) has the chip's 300 Hz high pass:
// it is undone here (x + wc * the running sum, the sum leaking slowly so it can't drift) before the usual slicer
void wxtext_samples_hp(const int16_t *x, int n)
{
	static int64_t sum;			// x 2^8
	int16_t y[160];
	while (n > 0) {
		int k = n > 160 ? 160 : n;
		for (int i = 0; i < k; i++) {
			sum += x[i] * 256 - sum / 2048;	// leak: a quarter second (long against a bit, 18 samples)
			int32_t v = x[i] + (int32_t)((sum * 236) >> 16);	// wc / fs = 2 pi 300 / 8000 = 0.236 (sum is x256)
			y[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
		}
		wxtext_samples(y, k);
		x += k; n -= k;
	}
}
void wxtext_samples(const int16_t *x, int n)	// 8 kHz, flat discriminator audio
{
	const uint32_t step = (uint32_t)((450ull << 16) / 8000);
	for (int i = 0; i < n; i++) {
		lp[lpi++ & 3] = x[i];
		int32_t y = (lp[0] + lp[1] + lp[2] + lp[3]) / 4;
		dc += (y - dc) / (collect ? 2048 : 128);	// slow inside a packet: runs of one bit must not drag the level
		int32_t v = y - dc;
		int s = v >= 0;
		acc += v;
		if (s != last_s) {			// an edge: pull the clock toward a bit boundary (0 / 65536)
			int32_t p = (int32_t)ph, e = p < 32768 ? p : p - 65536;
			p -= e / 4;
			if (p < 0) p = 0;
			ph = (uint32_t)p;		// (past 65536: the bit ends just below)
			last_s = s;
		}
		ph += step;
		if (ph >= 65536) { ph -= 65536; if (ph >= 65536) ph = 0; bit_in(acc >= 0); acc = 0; }
	}
}

// ---- transmit: bits -> symbols for the physical layer ----
#define QN 16384			// a two-part message queues 10368 symbols: the ring must hold all of them unread
static uint8_t q[QN];
static volatile uint32_t q_head, q_tail, q_last;
static uint32_t frac;
static void put_bit(int b)			// 4800 / 450 = 10 2/3 symbols a bit
{
	frac += 32;				// 3 bits = 32 symbols
	int n = (int)(frac / 3); frac -= (uint32_t)n * 3;
	uint8_t d = (uint8_t)((b ^ inv_tx) ? 1 : 3);	// +3 / -3
	for (int k = 0; k < n; k++) q[(q_head++) % QN] = d;
}
static void put_byte(uint8_t v) { for (int i = 7; i >= 0; i--) put_bit((v >> i) & 1); }
static void put_bytes(const uint8_t *p, int n)	// in the order a BK4819 sends its FIFO words
{
	for (int i = 0; i < n; i++) put_byte(p[swap_tx ? i ^ 1 : i]);
}
static void packet(uint8_t *p)			// p[1..28] filled; the rest here
{
	p[0] = 0xB5; p[29] = sum(p); p[30] = p[31] = 0x55;
	scramble(p);
	for (int i = 0; i < 16; i++) put_byte(0x55);	// preamble: 0101..., ending in 1 before the sync's first 0 (as the BK4819 sends it)
	put_byte(0x30); put_byte(0x72); put_byte(0x57); put_byte(0x6C);
	put_bytes(p, 32);
	put_byte(0x55); put_byte(0x55);			// the 2 bytes a BK4819 receiver also waits for
	for (int i = 0; i < 6; i++) put_byte(0xAA);	// carrier on a little longer (the UV-32 keeps ~20 ms between packets)
}
static void tx_begin(void) { q_head = q_tail = q_last = 0; frac = 0; }
static void tx_end(void)
{
	while (q_head % 144) { q[q_head % QN] = (uint8_t)((q_head & 2) ? 3 : 1); q_head++; }
	q_last = q_head;
}
int wxtext_chunk(uint8_t out[36])
{
	if (q_head - q_tail < 144) return 0;
	for (int i = 0; i < 36; i++) { uint8_t b = 0; for (int j = 0; j < 4; j++) b = (uint8_t)(b << 2 | q[(q_tail + (uint32_t)(4 * i + j)) % QN]); out[i] = b; }
	q_tail += 144;
	return q_last && q_tail >= q_last ? 2 : 1;
}

static char out_t[50]; static int out_n;
static void build_message(void)
{
	tx_begin();
	int parts = out_n > 25 ? 2 : 1;
	for (int k = 0; k < parts; k++) {
		uint8_t p[32]; memset(p, 0, sizeof p);
		p[1] = me; p[2] = wxt.out_id; p[3] = (uint8_t)(k << 4 | parts);
		for (int i = 0; i < 25 && k * 25 + i < out_n; i++) p[4 + i] = (uint8_t)out_t[k * 25 + i];
		packet(p);
	}
	tx_end();
}
static void build_reply(void)
{
	tx_begin();
	uint8_t p[32]; memset(p, 0, sizeof p);
	p[1] = me; p[4] = reply_to; p[5] = reply_id;
	packet(p);
	tx_end();
}

void wxtext_init(uint8_t my_id) { me = my_id ? my_id : 1; }
void wxtext_polarity(int inv) { inv_tx = inv; tx_locked = 1; }	// set by hand: kept
int wxtext_send(const char *t)
{
	if (wxt.sending) return 0;
	out_n = 0; while (t[out_n] && out_n < 50) { out_t[out_n] = t[out_n]; out_n++; }
	if (!out_n) return 0;
	wxt.out_id = ++sid;
	log_add(out_t, out_n, WX_SENDING, me);
	wxt.out_slot = (uint8_t)(wxt.n - 1);
	wxt.sending = 1; wxt.tries = 0; wxt.retry_at = 0;
	return 1;
}
// Main loop: 1 when a transmission (built in the queue) should go now
int wxtext_poll(uint32_t ms, int channel_busy)
{
	now_ms += ms;
	static uint32_t quiet_since;
	if (channel_busy || collect) quiet_since = now_ms;	// not over a packet coming in
	int quiet = now_ms - quiet_since >= 150;
	if (reply_due && (int32_t)(now_ms - reply_at) >= 0) {
		if (quiet && q_head == q_tail) { reply_due = 0; tx_pick(); build_reply(); return 1; }	// not over a message still queued
		if (now_ms - reply_at > 3000) reply_due = 0;
	}
	if (wxt.sending && quiet && (int32_t)(now_ms - wxt.retry_at) >= 0) {
		if (wxt.tries >= 8) { wxt.sending = 0; wxt.log[wxt.out_slot].st = WX_FAIL; wxt.seq++; return 0; }
		wxt.tries++;
		tx_pick();
		wxt.retry_at = now_ms + 1800 + (uint32_t)((now_ms * 7 + me) % 900);	// the next try if no reply comes
		build_message();
		return 1;
	}
	return 0;
}
