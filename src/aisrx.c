// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32, Tools > Ships AIS (aisrx.h). The 9600 bit/s receiver (fsk9600.c) on the wide discriminator tap
// (src/widetap.c), the messages joined per MMSI (ais.c), and the two marine channels in turn. Receive only.
// The receiver's state is the shared dvmem (dvmem.h): only a little stack room is left, so no static buffers.
#include "aisrx.h"
#include "fsk9600.h"
#include "ais.h"
#include "dvmem.h"
#include "c7000.h"
#include "widetap.h"
#include "board.h"
#include "radio.h"
#include "mini.h"
#include <string.h>

_Static_assert(sizeof(ais_rx_t) + sizeof(fsk9600_t) <= DVMEM_N, "AIS exceeds the shared receiver RAM");

#define rxstate (*(ais_rx_t *)(void *)dvmem)
#define rxmodem (*(fsk9600_t *)(void *)(dvmem + sizeof(ais_rx_t)))
static int ours(void) { return dvmem_owner == DV_AIS; }
static uint32_t want_hz;		// the channel the dwell asked for, for radio.c to tune

static void on_frame(const uint8_t *f, size_t n, void *ctx)
{
	uint32_t now;
	unsigned i, old = 0;
	ais_msg_t m;

	(void)ctx;
	if (!ours()) return;
	now = rxstate.now_ms;
	rxstate.frames++;
	if (!ais_parse(f, n, &m)) {
		rxstate.bad++;
		return;
	}
	for (i = 0; i < rxstate.nship && rxstate.ship[i].m.mmsi != m.mmsi; i++)
		if (now - rxstate.ship[i].ms > now - rxstate.ship[old].ms)
			old = i;
	if (i == rxstate.nship) {
		if (rxstate.nship < AIS_SHIPS)
			rxstate.nship++;
		else
			i = old;
		memset(&rxstate.ship[i], 0, sizeof rxstate.ship[i]);
		rxstate.ship[i].m.speed_x10 = AIS_SPEED_NONE;
		rxstate.ship[i].m.course_x10 = AIS_COURSE_NONE;
		rxstate.ship[i].m.heading = AIS_HEADING_NONE;
	}
	ais_msg_t *s = &rxstate.ship[i].m;
	s->mmsi = m.mmsi;
	s->type = m.type;
	s->have |= m.have;
	if (m.have & AIS_HAVE_POS) {
		s->lat_e6 = m.lat_e6;
		s->lon_e6 = m.lon_e6;
	}
	if (m.have & AIS_HAVE_MOTION) {
		s->speed_x10 = m.speed_x10;
		s->course_x10 = m.course_x10;
		s->heading = m.heading;
	}
	if (m.have & AIS_HAVE_NAME)
		memcpy(s->name, m.name, sizeof s->name);
	if (m.have & AIS_HAVE_CALL)
		memcpy(s->call, m.call, sizeof s->call);
	if (m.have & AIS_HAVE_DEST)
		memcpy(s->dest, m.dest, sizeof s->dest);
	if (m.have & AIS_HAVE_TYPE)
		s->ship_type = m.ship_type;
	rxstate.ship[i].ms = now;
	rxstate.ship[i].heard++;
}

void ais_mode(int both) { if (ours()) rxstate.mode = (uint8_t)(both != 0); }
void ais_chan(uint32_t hz) { if (ours()) rxstate.chan = (uint8_t)(hz == AIS_CH_B_HZ); }

int ais_open(int listen)
{
	if (!listen) {
		if (!ours()) return 0;
		c7_wide_close();
		rxstate.running = 0;
		rxstate.refused = 0;
		dvmem_owner = DV_NONE;
		return 0;
	}
	if (ours() && rxstate.running) return 1;
	// another receiver's bytes are still there: start the AIS part clean
	if (!ours()) {
		memset(dvmem, 0, sizeof(ais_rx_t) + sizeof(fsk9600_t));
		dvmem_owner = DV_AIS;
		rxstate.chan = 0;
	}
	// The wide tap is bench-only for now: the caller supplies the measured +1 kHz counts and the polarity, or
	// 0,0 when they are unknown (the app then relies on the receiver's own slicing, either way up)
	if (!c7_wide_open(0, 0)) {
		rxstate.refused = 1;
		return 0;
	}
	if (!fsk9600_init(&rxmodem, 32000u, on_frame, NULL)) {
		c7_wide_close();
		rxstate.refused = 1;
		return 0;
	}
	rxstate.running = 1;
	rxstate.refused = 0;
	rxstate.dwell = 0;
	return 1;
}

void ais_samples(const int16_t *s, int n)
{
	if (ours()) fsk9600_rx(&rxmodem, s, (size_t)n);
}

int16_t *ais_buffer(void) { return ours() ? rxstate.wbuf : NULL; }
uint32_t ais_retune_hz(void) { if (!ours()) return 0; uint32_t h = want_hz; want_hz = 0; return h; }
int ais_restart(void)
{
	if (!ours()) return 0;
	c7_wide_close();
	rxstate.running = 0;
	return ais_open(1);
}

int ais_refuse(void) { return ours() ? (int)rxstate.refused : 0; }
int ais_running(void) { return ours() && rxstate.running; }
unsigned ais_count(void) { return ours() ? rxstate.nship : 0; }

const ais_ship_t *ais_ship(int i)
{
	if (!ours() || i < 0) return NULL;
	// sort once per frame batch, last heard first, in place (no static copy)
	if (rxstate.sorted != rxstate.frames) {
		rxstate.sorted = rxstate.frames;
		for (unsigned k = 1; k < rxstate.nship; k++) {
			ais_ship_t v = rxstate.ship[k];
			unsigned j = k;
			while (j > 0 && (int32_t)(rxstate.ship[j - 1].ms - v.ms) < 0) {
				rxstate.ship[j] = rxstate.ship[j - 1];
				j--;
			}
			rxstate.ship[j] = v;
		}
	}
	return i < (int)rxstate.nship ? &rxstate.ship[i] : NULL;
}

void ais_tick(uint32_t ms)
{
	if (!ours() || !rxstate.running) return;
	rxstate.now_ms += ms;
	rxstate.dwell += ms;
	if (rxstate.dwell >= AIS_DWELL_MS) {
		rxstate.dwell = 0;
		rxstate.chan ^= 1u;
		if (rxstate.mode) want_hz = rxstate.chan ? AIS_CH_B_HZ : AIS_CH_A_HZ;
	}
}
