// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the MMDVM hotspot (hotspot.h). The protocol as MMDVMHost speaks it (RadioFoundry's mmdvm-protocol.md
// and core/hotspot, MIT, were the reference); the bursts are whole 264-bit frames on the host side, so heard bursts
// are rebuilt (sync / EMB with the embedded LC for voice, BPTC and slot type for data: src/rf/) and host bursts are
// taken apart again for the modem chip, which makes its own sync, EMB and FEC.
#include <string.h>
#include "hotspot.h"
#include "rf.h"
#include "port.h"
#include "dmr.h"
#include "radio.h"
#include "board.h"
#include "version.h"
#include "rf/dmrFec.h"
#include "rf/dmr_lc.h"
#include "rf/dmrDataFrame.h"

hotspot_view_t hotspot_view;
static int enabled, running;
static uint8_t modes, state, cc = 1, simplex = 1;
static uint32_t rx_hz, tx_hz;

// ---- heard bursts: queued at interrupt time, framed and sent in the main loop ----
#define HQ 16
static struct { uint16_t kind; uint8_t ok, d[27]; } hq[HQ];
static volatile uint32_t hq_h, hq_t;
static void heard(int kind, const volatile uint8_t *d, int ok, int slot)
{
	(void)slot;
	if (hq_h - hq_t >= HQ) return;
	int i = hq_h % HQ, n = kind >= 0x100 ? 27 : 24;
	hq[i].kind = (uint16_t)kind; hq[i].ok = (uint8_t)ok;
	for (int k = 0; k < n; k++) hq[i].d[k] = d[k];
	hq_h++;
}

static void send(uint8_t cmd, const uint8_t *p, int n)
{
	uint8_t o[64];
	o[0] = 0xE0; o[1] = (uint8_t)(n + 3); o[2] = cmd;
	memcpy(o + 3, p, (size_t)n);
	port_write(o, n + 3);
}
static void ack(uint8_t cmd) { send(0x70, &cmd, 1); }
static void nak(uint8_t cmd, uint8_t why) { uint8_t p[2] = { cmd, why }; send(0x7F, p, 2); hotspot_view.naks++; }

static const uint8_t MS_VOICE_SYNC[6] = { 0x7F, 0x7D, 0x5D, 0xD5, 0x7D, 0xFD };
static uint8_t up_lc[9], frag[4][4]; static int up_call, up_vi;
static uint32_t up_last;
static void up_frame(uint8_t control, const uint8_t *frame)
{
	uint8_t p[34]; p[0] = control; memcpy(p + 1, frame, 33);
	send(0x1A, p, 34);
	hotspot_view.up++;
}
static void up_lcframe(int dt, const uint8_t *lc)
{
	dmrBurst_t b; uint8_t f[33];
	memset(f, 0, sizeof f);
	b.dataType = (uint8_t)dt; b.length = 12; b.flags = 0;
	dmr_lc_encode_full(lc, dt == 1 ? DMR_RS_MASK_VOICE_HEADER : DMR_RS_MASK_TERMINATOR, b.payload);
	dmrDataBurstToFrame(&b, cc, f);
	up_frame((uint8_t)(0x40 | dt), f);
}
static void up_voice(const uint8_t *v, int idx)
{
	uint8_t mid[6] = { 0 }, f[33];
	if (idx == 0) { memcpy(mid, MS_VOICE_SYNC, 6); dmr_emb_lc_encode(up_lc, frag); }
	else {
		uint16_t emb = dmrFecEmbEncode(cc, false, dmr_emb_lcss((uint8_t)idx));
		mid[0] = (uint8_t)(emb >> 8);
		if (idx <= 4) memcpy(mid + 1, frag[idx - 1], 4);
		mid[5] = (uint8_t)emb;
	}
	memcpy(f, v, 13);
	f[13] = (uint8_t)((v[13] & 0xF0) | (mid[0] >> 4));
	for (int k = 0; k < 5; k++) f[14 + k] = (uint8_t)((mid[k] << 4) | (mid[k + 1] >> 4));
	f[19] = (uint8_t)((mid[5] << 4) | (v[13] & 0x0F));
	memcpy(f + 20, v + 14, 13);
	up_frame(idx == 0 ? 0x20 : (uint8_t)idx, f);
}
static void uplink(void)
{
	while (hq_t != hq_h) {
		int i = hq_t % HQ, k = hq[i].kind, ok = hq[i].ok;
		const uint8_t *d = hq[i].d;
		hq_t++;
		if (state != 2 && state != 0) continue;	// up only in DMR (or idle: the host switches to DMR)
		if (k >= 0x100) {			// voice
			if (!up_call) {			// late entry: a header first, from the call heard so far
				memset(up_lc, 0, 9);
				up_lc[0] = dmr_call.group ? 0 : 3;
				up_lc[3] = (uint8_t)(dmr_call.dst >> 16); up_lc[4] = (uint8_t)(dmr_call.dst >> 8); up_lc[5] = (uint8_t)dmr_call.dst;
				up_lc[6] = (uint8_t)(dmr_call.src >> 16); up_lc[7] = (uint8_t)(dmr_call.src >> 8); up_lc[8] = (uint8_t)dmr_call.src;
				if (!dmr_call.src) continue;	// nothing to name the call by yet
				up_lcframe(1, up_lc); up_call = 1;
				dmr_emb_lc_encode(up_lc, frag);
			}
			up_vi = (k & 7) - 1;
			up_voice(d, up_vi);
			up_last = board_ticks();
		} else if (k == 1 && ok) {		// voice LC header
			memcpy(up_lc, d, 9); up_call = 1; up_last = board_ticks();
			dmr_emb_lc_encode(up_lc, frag);
			up_lcframe(1, up_lc);
			hotspot_view.src = (uint32_t)d[6] << 16 | (uint32_t)d[7] << 8 | d[8];
			hotspot_view.dst = (uint32_t)d[3] << 16 | (uint32_t)d[4] << 8 | d[5];
		} else if (k == 2 && ok) {		// terminator
			if (up_call) up_lcframe(2, d[0] || d[3] || d[6] ? d : up_lc);
			up_call = 0;
		} else if ((k == 0 || k == 3 || k == 4 || k == 6) && ok) {	// PI / CSBK / MBC / data header: 10 + CRC
			dmrBurst_t b; uint8_t f[33]; memset(f, 0, sizeof f);
			b.dataType = (uint8_t)k; b.length = 12; b.flags = 0;
			memcpy(b.payload, d, 10);
			dmr_crc16_append(b.payload, k == 0 ? 0x6969 : k == 3 ? 0xA5A5 : k == 4 ? 0xAAAA : 0xCCCC);
			dmrDataBurstToFrame(&b, cc, f);
			up_frame((uint8_t)(0x40 | k), f);
		} else if (k == 5 || k == 7 || k == 8 || k == 10) {	// MBC continuation, data blocks: verbatim
			dmrBurst_t b; uint8_t f[33]; memset(f, 0, sizeof f);
			b.dataType = (uint8_t)k; b.length = k == 8 ? 18 : k == 10 ? 24 : 12; b.flags = 0;
			memcpy(b.payload, d, b.length);
			dmrDataBurstToFrame(&b, cc, f);
			up_frame((uint8_t)(0x40 | k), f);
		}
	}
	if (up_call && board_ticks() - up_last > 400u * TICK_MS) { send(0x1B, 0, 0); up_call = 0; }	// lost
}

// ---- host bursts to the air ----
static int down_call, down_vi; static uint8_t down_lc[9];
static uint32_t down_last;
static int keyed;
static void key_if_ready(int force)
{
	if (keyed) return;
	if (!force && dmr_raw_space() > 32 - 3) return;	// a few bursts buffered first
	if (dmr_raw_begin(tx_hz ? tx_hz : rx_hz, radio_power())) { keyed = 1; hotspot_view.tx = 1; }
}
static void down(uint8_t c, const uint8_t *f)
{
	hotspot_view.down++;
	down_last = board_ticks();
	if (c & 0x40) {
		int dt = c & 0x0F;
		uint8_t info[12];
		switch (dt) {
		case 1:
			dmrFecBptcDecode(f, info);
			if (down_call && memcmp(info, down_lc, 9)) dmr_raw_push(2, down_lc, 9);
			memcpy(down_lc, info, 9); down_call = 1; down_vi = 5;
			dmr_raw_push(1, info, 9);
			hotspot_view.src = (uint32_t)info[6] << 16 | (uint32_t)info[7] << 8 | info[8];
			hotspot_view.dst = (uint32_t)info[3] << 16 | (uint32_t)info[4] << 8 | info[5];
			key_if_ready(0);
			return;
		case 2:
			if (!down_call) return;
			dmr_raw_push(2, down_lc, 9); down_call = 0;
			key_if_ready(1); dmr_raw_end(0);
			return;
		case 0: case 9: return;			// the chip makes its own PI header / idle
		case 8: case 10: {
			dmrBurst_t b; dmrDataFrameToBurst((uint8_t)dt, f, &b);
			dmr_raw_push(dt, b.payload, b.length);
			break;
		}
		default:
			dmrFecBptcDecode(f, info);
			dmr_raw_push(dt, info, dt == 7 || dt == 5 ? 12 : 10);
			break;
		}
		key_if_ready(0);
		if (!down_call) { key_if_ready(1); dmr_raw_end(0); }	// data: ends when its bursts are out
		return;
	}
	if (!down_call) return;				// voice without its header
	int idx = (c & 0x20) ? 0 : ((c & 0x0F) >= 1 && (c & 0x0F) <= 5) ? (c & 0x0F) : (down_vi + 1) % 6;
	uint8_t v[27];
	memcpy(v, f, 13);
	v[13] = (uint8_t)((f[13] & 0xF0) | (f[19] & 0x0F));
	memcpy(v + 14, f + 20, 13);
	dmr_raw_push(0x80 | idx, v, 27);
	down_vi = idx;
	key_if_ready(0);
}

// ---- the MMDVM frames: E0 len cmd payload ----
static uint8_t fr[260]; static int fn;
static void frame(const uint8_t *b, int len)
{
	uint8_t cmd = b[2]; const uint8_t *p = b + 3; int n = len - 3;
	hotspot_view.host = 1;
	switch (cmd) {
	case 0x00: {					// GET_VERSION
		static const char d[] = "MMDVM WaveX DM-32 " WAVEX_VERSION " (DMR simplex, TS2)";
		uint8_t o[60]; o[0] = 1; memcpy(o + 1, d, sizeof d - 1);
		send(0x00, o, (int)sizeof d);
		return;
	}
	case 0x01: {					// GET_STATUS
		uint8_t o[10] = { 0 };
		int sp = dmr_raw_space() - 2; if (sp < 0) sp = 0;
		o[0] = modes; o[1] = state;
		o[2] = (uint8_t)((keyed ? 0x01 : 0) | (up_call ? 0x40 : 0));
		o[5] = running && (modes & 2) ? (uint8_t)sp : 0;
		send(0x01, o, 10);
		return;
	}
	case 0x02:					// SET_CONFIG
		if (n < 7 || p[6] > 15) { nak(cmd, 4); return; }
		simplex = (p[0] & 0x80) != 0; modes = p[1] & 0x02; state = p[3] == 2 ? 2 : 0; cc = p[6];
		hotspot_view.cc = cc;
		if (rx_hz && !radio_hotspot(1, rx_hz, cc)) { nak(cmd, 2); return; }
		if (rx_hz) running = 1;
		ack(cmd);
		return;
	case 0x03:					// SET_MODE
		if (n < 1 || (p[0] != 0 && p[0] != 2 && p[0] != 6)) { nak(cmd, 4); return; }
		if (p[0] == 2 && !(modes & 2)) { nak(cmd, 2); return; }
		state = p[0] == 6 ? 6 : p[0];
		ack(cmd);
		return;
	case 0x04: {					// SET_FREQ: rx, tx (LE), level
		if (n < 9) { nak(cmd, 4); return; }
		uint32_t rx = (uint32_t)p[1] | (uint32_t)p[2] << 8 | (uint32_t)p[3] << 16 | (uint32_t)p[4] << 24;
		uint32_t tx = (uint32_t)p[5] | (uint32_t)p[6] << 8 | (uint32_t)p[7] << 16 | (uint32_t)p[8] << 24;
		if (!((rx >= 136000000u && rx <= 174000000u) || (rx >= 400000000u && rx <= 480000000u))) { nak(cmd, 4); return; }
		if (!tx_policy_ok(tx ? tx : rx, 1)) { nak(cmd, 4); return; }	// the hotspot transmits: same range as the radio
		rx_hz = rx; tx_hz = tx ? tx : rx; hotspot_view.rx_hz = rx;
		if (!radio_hotspot(1, rx_hz, cc)) { nak(cmd, 2); return; }	// a receive-only app owns the receiver
		running = 1;
		ack(cmd);
		return;
	}
	case 0x18: nak(cmd, 2); return;			// DMR_DATA1: simplex is slot 2 only
	case 0x1A:					// DMR_DATA2
		if (n != 34) { nak(cmd, 4); return; }
		if (!running || !(modes & 2)) { nak(cmd, 2); return; }
		if (state == 0) state = 2;
		if (dmr_raw_space() <= 0) { nak(cmd, 5); return; }
		down(p[0], p + 1);
		return;
	case 0x1E: dmr_raw_end(1); down_call = 0; return;	// DMR_ABORT
	case 0x1C: case 0x1D: ack(cmd); return;		// SHORTLC, START: duplex only, harmless
	case 0x0A: ack(cmd); return;			// SEND_CWID: no CW keyer here
	default: nak(cmd, 1); return;
	}
}

void hotspot_enable(int on)
{
	enabled = on;
	dmr_raw_rx = on ? heard : 0;
	if (!on) { if (running) radio_hotspot(0, 0, 0); running = 0; modes = 0; state = 0; hotspot_view.host = 0; }
}
int hotspot_on(void) { return enabled; }

void hotspot_poll(void)
{
	if (!enabled) return;
	for (int c, g = 0; g < 300 && (c = port_getc()) >= 0; g++) {
		if (fn == 0 && c != 0xE0) continue;
		fr[fn++] = (uint8_t)c;
		if (fn >= 2 && (fr[1] < 3 || fr[1] == 0)) { fn = 0; continue; }	// protocol 2 long frames: not taken
		if (fn >= 2 && fn == fr[1]) { frame(fr, fn); fn = 0; }
	}
	uplink();
	if (keyed && !dmr_transmitting()) { dmr_tx_cleanup(); keyed = 0; hotspot_view.tx = 0; }
	if (down_call && board_ticks() - down_last > 500u * TICK_MS) {	// the host went quiet mid-call: end it ourselves
		dmr_raw_push(2, down_lc, 9); down_call = 0; key_if_ready(1); dmr_raw_end(0);
	}
}
