// SPDX-License-Identifier: GPL-3.0-or-later
#include "monitor.h"
#include "tetra_dmo.h"
#ifndef TETRA_NO_VOICE
#include "speech/speech.h"
#include "speech/tetra_air.h"
#include "speech/gtv1.h"
#include "../codec_module.h"
#include "../voice.h"
#endif
#include "../board.h"
#include "../dvmem.h"
#include "../mini.h"

typedef struct {
	tetra_view_t view;
	uint32_t decoder_rate;
	int16_t samples[256];
#ifndef TETRA_NO_VOICE
	// Optional voice tables (container at CODEC_SLOT_LIMIT): decoded after the receive callback.
	const tetra_tables *tables;
	tetra_speech speech;
	tetra_air_work air;
	int16_t pend[160];
	uint16_t pend_n;
	uint8_t slot_bits[54];
	uint8_t voice_ok, speaking, slot_pending, slot_stolen;
	uint8_t slot_um, follow_um;           // 0xFF: no trunked call followed yet
	uint8_t um_clear[64];                 // usage marker -> confirmed clear by a resource
	uint8_t um_slot[64];                  // a slot has refreshed this marker since its grant
	uint32_t um_tick[64];                 // last clear grant or last slot, per marker
	uint16_t um_call[64];		      // the call the grant belonged to
	uint32_t um_ssi[64];		      // its 24-bit SSI
	uint16_t overruns, dropped;
	uint8_t consec;
#endif
	union {
		struct { tetra_fm_t fm; tetra_dl_t dl; uint8_t dibits[256]; } trunk;
		struct { tetra_burst_rx_t rx; tetra_dmo_t call; uint32_t last; } direct;
	};
} receiver_t;
_Static_assert(sizeof(receiver_t) <= DVMEM_N, "TETRA exceeds shared receiver RAM");
#define rxstate (*(receiver_t *)(void *)dvmem)
#ifndef TETRA_NO_VOICE
static void voice_flush(receiver_t *s);
static void clear_marks(receiver_t *s);
static void expire_marks(receiver_t *s);
#endif

tetra_view_t *tetra_view(void) { return dvmem_owner == DV_TETRA ? &rxstate.view : NULL; }
int16_t *tetra_buffer(void) { return tetra_view() ? rxstate.samples : NULL; }

void tetra_begin(int direct, int sign, uint16_t gain)
{
	memset(dvmem, 0, sizeof(receiver_t));
	dvmem_owner = DV_TETRA;
	rxstate.view.direct = direct;
	rxstate.view.polarity = sign;
	rxstate.view.gain = gain;
#ifndef TETRA_NO_VOICE
	// The optional container is validated once at power-on (codec_module_load); its payload is
	// read in place and nothing is decoded or played without it.
	rxstate.voice_ok = !strcmp(codec_voice_status(), "present");
	rxstate.tables = rxstate.voice_ok ? (const tetra_tables *)(uintptr_t)(CODEC_SLOT_LIMIT + GTV1_HEADER) : 0;
	rxstate.follow_um = 0xFF;
#endif
}

void tetra_end(void)
{
	if (dvmem_owner != DV_TETRA) return;    // shared RAM: never touch another receiver's bytes
#ifndef TETRA_NO_VOICE
	voice_flush(&rxstate);
#endif
	dvmem_owner = DV_NONE;
}

static void burst(void *ctx, const tetra_burst_t *b)
{
	receiver_t *s = ctx;
	int32_t slots = s->direct.rx.bursts > 1 ? tetra_burst_slots(&s->direct.rx, s->direct.last, b->at) : 0;
	s->direct.last = b->at;
	tetra_dmo_rx(&s->direct.call, b, slots);
}

static void resource(void *ctx, const tetra_res_t *r)
{
	receiver_t *s = ctx;
	tetra_view_t *v = &s->view;

	v->encrypted = r->enc || (r->service & 16);
	v->source = r->party;
	v->destination = r->ssi;
#ifndef TETRA_NO_VOICE
	if (r->pdu == TETRA_D_RELEASE) {
		if (r->call_id || r->ssi) {
			for (unsigned um = 0; um < sizeof s->um_clear; um++)
				if (s->um_clear[um] && ((r->call_id && s->um_call[um] == r->call_id) ||
						    (r->ssi && s->um_ssi[um] == r->ssi))) {
					s->um_clear[um] = 0;
					s->um_slot[um] = 0;
				}
			if (s->follow_um != 0xFF && !s->um_clear[s->follow_um]) {
				s->follow_um = 0xFF;
				voice_flush(s);
			}
		} else {            // no usable identity: the silent side clears everything
			clear_marks(s);
			s->follow_um = 0xFF;
			voice_flush(s);
		}
		return;
	}
	// Only a resource that names its usage marker confirms speech on that timeslot. The mark carries
	// the call identity and its own expiry: 1 s after a grant with no slot, then 200 ms per slot.
	if (r->alloc && r->addr_type == 6 && r->usage_marker < sizeof s->um_clear) {
		s->um_call[r->usage_marker] = r->call_id;
		s->um_ssi[r->usage_marker] = r->ssi;
		s->um_tick[r->usage_marker] = board_ticks();
		s->um_slot[r->usage_marker] = 0;
		s->um_clear[r->usage_marker] = (r->enc || (r->service & 16)) ? 0 : 1;
	}
#endif
}

#ifndef TETRA_NO_VOICE
// A traffic timeslot: keep it for the decode after this callback returns. Trunked plays only a
// usage marker a resource called clear, follows one call at a time, and never keeps a mark older
// than its evidence (1 s after the grant, 200 ms after the last slot).
static void slot(void *ctx, uint8_t um, const uint8_t bits[54], bool stolen)
{
	receiver_t *s = ctx;

	if (!s->voice_ok || s->slot_pending) return;
	if (!s->view.direct) {
		if (um >= sizeof s->um_clear) return;
		expire_marks(s);
		if (!s->um_clear[um]) return;
		if (s->follow_um == 0xFF) s->follow_um = um;
		if (um != s->follow_um) return;
		s->um_tick[um] = board_ticks();
		s->um_slot[um] = 1;
	}
	memcpy(s->slot_bits, bits, sizeof s->slot_bits);
	s->slot_um = um;
	s->slot_stolen = (uint8_t)stolen;
	s->slot_pending = 1;
}

static void push(receiver_t *s, const int16_t *pcm)
{
	for (int i = 0; i < TETRA_FRAME; i++) {
		s->pend[s->pend_n++] = pcm[i];
		while (s->pend_n >= 160) {
			voice_out(s->pend);
			memmove(s->pend, s->pend + 160, (size_t)(s->pend_n - 160) * sizeof s->pend[0]);
			s->pend_n -= 160;
		}
	}
}

static void decode_slot(receiver_t *s)
{
	uint8_t out[274], bfi[2];
	s->speaking = 1;
	tetra_air_slot(s->slot_bits, s->slot_stolen, out, bfi, &s->air);
	for (int f = 0; f < 2; f++) {
		if (bfi[f]) tetra_speech_frame(&s->speech, SPEECH_BAD, s->tables, NULL);
		else tetra_speech_frame(&s->speech, SPEECH_CLEAR, s->tables, out + f * 137);
		push(s, s->speech.pcm);
	}
}

static void voice_flush(receiver_t *s)
{
	if (s->speaking) {
		voice_stop();
		if (s->voice_ok && s->tables)
			tetra_speech_frame(&s->speech, SPEECH_UNKNOWN, s->tables, NULL);
	}
	s->speaking = 0;
	s->pend_n = 0;
	s->slot_pending = 0;
}

#define TETRA_DECODE_LIMIT 1512000u	// CK803S cycles per slot at 84 MHz (galena-tetra-voice-plan.md)
#define TETRA_GRANT_TIMEOUT (1000u * TICK_MS)	// a clear grant no slot has used for 1 s
#define TETRA_SLOT_TIMEOUT (200u * TICK_MS)	// a trunked call with no slot for 200 ms is over

static void clear_marks(receiver_t *s)
{
	memset(s->um_clear, 0, sizeof s->um_clear);
	memset(s->um_slot, 0, sizeof s->um_slot);
}

static void expire_marks(receiver_t *s)
{
	uint32_t now = board_ticks();

	for (unsigned um = 0; um < sizeof s->um_clear; um++)
		if (s->um_clear[um]) {
			uint32_t limit = s->um_slot[um] ? TETRA_SLOT_TIMEOUT : TETRA_GRANT_TIMEOUT;

			// Unsigned subtraction keeps the age right across a board_ticks() wrap.
			if (now - s->um_tick[um] > limit) {
				s->um_clear[um] = 0;
				s->um_slot[um] = 0;
			}
		}
}

static void decode_frame(receiver_t *s)
{
	uint32_t t0 = board_ticks();
	decode_slot(s);
	uint32_t dt = board_ticks() - t0;

	if (dt > TETRA_DECODE_LIMIT) {
		s->overruns++;
		s->consec = (uint8_t)(s->consec + 1);
	} else {
		s->consec = 0;
	}
	s->view.overruns = s->overruns;
}

static void voice_step(receiver_t *s)
{
	tetra_view_t *v = &s->view;

	if (!v->locked) {
		clear_marks(s);
		s->follow_um = 0xFF;
		voice_flush(s);
		return;
	}
	if (v->direct) {
		if (v->encrypted || !s->direct.call.in_call) {
			voice_flush(s);
			return;
		}
	} else {
		// Trunked: only the followed marker's own evidence matters; another call's encrypted grant
		// must not cut a clear call.
		expire_marks(s);
		if (s->follow_um != 0xFF && !s->um_clear[s->follow_um]) {
			s->follow_um = 0xFF;
			voice_flush(s);
		}
	}
	if (!s->slot_pending) return;
	s->slot_pending = 0;
	if (!v->direct && s->slot_um != s->follow_um) return;   // one decoder, one call
		// The container can be removed or replaced while a call runs: re-read it every frame.
	if (!s->voice_ok || strcmp(codec_voice_status(), "present")) {
		s->voice_ok = 0;
		s->tables = 0;
		voice_flush(s);
	} else if (s->consec >= 2) {
		// Two late decodes in a row: drop this frame's voice to catch up, never the receiver.
		s->consec = 0;
		s->dropped++;
		v->dropped = s->dropped;
	} else {
		decode_frame(s);
	}
}
#endif

void tetra_samples(int16_t *samples, unsigned n, uint32_t rate, uint32_t drops)
{
	tetra_view_t *v = tetra_view();
	if (!v || !n || n > 256) return;
	v->rate = rate;
	// One 2 ms pump tick either side of a one-second measurement is about 64 Hz.
	if (rate >= 31935 && rate <= 32065) rate = 32000;
	if (drops != v->drops || rate != rxstate.decoder_rate) {
#ifndef TETRA_NO_VOICE
		voice_flush(&rxstate);
		clear_marks(&rxstate);
#endif
		rxstate.decoder_rate = rate;
		v->drops = drops;
		v->locked = v->encrypted = 0;
		v->good = v->bad = v->source = v->destination = v->mcc = v->mnc = 0;
		if (rate < 24000 || rate > 36000) return;
		if (v->direct) {
			tetra_dmo_init(&rxstate.direct.call, NULL, NULL);
#ifndef TETRA_NO_VOICE
			rxstate.direct.call.on_slot = slot;
			rxstate.direct.call.ctx = &rxstate;
#endif
			tetra_burst_open(&rxstate.direct.rx, rate, v->gain, NULL, 0, burst, &rxstate);
		} else {
			tetra_dl_init(&rxstate.trunk.dl, resource, &rxstate);
#ifndef TETRA_NO_VOICE
			rxstate.trunk.dl.on_slot = slot;
			rxstate.trunk.dl.res_ctx = &rxstate;
#endif
			tetra_fm_open(&rxstate.trunk.fm, rate, v->gain, NULL, 0);
		}
	}
	if (rate < 24000 || rate > 36000 || !v->gain) return;
	if (v->polarity < 0)
		for (unsigned i = 0; i < n; i++) samples[i] = samples[i] == INT16_MIN ? INT16_MAX : -samples[i];
	if (v->direct) {
		tetra_dmo_t *m = &rxstate.direct.call;
		tetra_burst_rx(&rxstate.direct.rx, samples, n);
		v->locked = rxstate.direct.rx.locked;
		if (!v->locked && m->in_call) tetra_dmo_quiet(m);
		v->encrypted = m->enc;
		v->source = m->talker; v->destination = m->dst;
		v->mcc = m->mcc; v->mnc = m->mnc;
		v->good = m->crc_good; v->bad = m->crc_bad;
	} else {
		tetra_dl_t *m = &rxstate.trunk.dl;
		unsigned k = tetra_fm_rx(&rxstate.trunk.fm, samples, n, rxstate.trunk.dibits);
		for (unsigned i = 0; i < k; i++) tetra_dl_rx(m, rxstate.trunk.dibits[i]);
		v->locked = m->synced;
		v->mcc = m->mcc; v->mnc = m->mnc;
		v->good = m->crc_good; v->bad = m->crc_bad;
	}
#ifndef TETRA_NO_VOICE
	// Encrypted or lost sync: flush queued audio and leave the decoder silent.
	voice_step(&rxstate);
#endif
}
