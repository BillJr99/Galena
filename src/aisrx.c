// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32, Tools > Ships AIS (aisrx.h). The 9600 bit/s receiver (fsk9600.c) on the wide discriminator tap
// (src/widetap.c), the messages joined per MMSI (ais.c), and the two marine channels in turn. Receive only.
// The receiver's state is the shared dvmem (dvmem.h), plus the sort's own copy: no other static RAM.
#include "aisrx.h"
#include "radio.h"			// the dwell retunes the receiver (radio_vfo); radio.c includes this header back
#include "fsk9600.h"
#include "ais.h"
#include "dvmem.h"
#include "c7000.h"
#include "widetap.h"
#include "board.h"
#include "mini.h"
#include <string.h>

_Static_assert(sizeof(ais_rx_t) + sizeof(fsk9600_t) <= DVMEM_N, "AIS exceeds the shared receiver RAM");

#define rxstate (*(ais_rx_t *)(void *)dvmem)
#define rxmodem (*(fsk9600_t *)(void *)(dvmem + sizeof(ais_rx_t)))
static void on_frame(const uint8_t *f, size_t n, void *ctx)
{
	uint32_t now = board_ticks();
	unsigned i, old = 0;
	ais_msg_t m;

	(void)ctx;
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
	rxstate.ms = now;		// ais_ship re-orders when this moves
}

int ais_open(int listen)
{
	if (!listen) {
		c7_wide_close();
		rxstate.running = 0;
		rxstate.refused = 0;
		if (dvmem_owner == DV_AIS) dvmem_owner = DV_NONE;
		return 0;
	}
	if (rxstate.running)
		return 1;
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
	dvmem_owner = DV_AIS;
	rxstate.running = 1;
	rxstate.refused = 0;
	return 1;
}

void ais_samples(const int16_t *s, int n)
{
	fsk9600_rx(&rxmodem, s, (size_t)n);
}

int ais_refuse(void) { return rxstate.refused; }
int ais_running(void) { return rxstate.running; }

const ais_ship_t *ais_ship(int i)
{
	static ais_ship_t list[AIS_SHIPS];
	static uint32_t until;

	if (i < 0)
		return NULL;
	if (i == 0 || until != rxstate.ms) {	// re-order only when a frame arrived
		until = rxstate.ms;
		memcpy(list, rxstate.ship, sizeof list);
		// insertion sort, last heard first: AIS_SHIPS is small and this runs only when a frame arrived
		for (unsigned k = 1; k < rxstate.nship; k++) {
			ais_ship_t v = list[k];
			unsigned j = k;
			while (j > 0 && (list[j - 1].heard < v.heard || (list[j - 1].heard == v.heard && list[j - 1].ms < v.ms))) {
				list[j] = list[j - 1];
				j--;
			}
			list[j] = v;
		}
	}
	return i < (int)rxstate.nship ? &list[i] : NULL;
}

void ais_tick(uint32_t ms)
{
	static uint32_t acc;
	if (!rxstate.running)
		return;
	acc += ms;			// the caller's clock, not board_ticks: that is an 84 MHz count
	if (acc < AIS_DWELL_MS)
		return;
	acc -= AIS_DWELL_MS;
	rxstate.chan ^= 1u;
	radio_vfo(rxstate.chan ? AIS_CH_B_HZ : AIS_CH_A_HZ);
}
