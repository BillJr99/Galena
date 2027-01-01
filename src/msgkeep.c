// SPDX-License-Identifier: GPL-3.0-or-later
// Galena, from WaveX DM-32 1.8 (GitHub #191, Discord): the messages received are kept over power-off. The inbox (MESSAGES: APRS,
// pager, DMR, WaveX, D-STAR, M17 texts) in one flash sector, the pager's pages in the next. Each is written when its
// list has changed and stayed so for a minute (a burst of messages makes one write), and at power-off. Read back at
// power-on. 1.8 test6 (the owner: "DMR messages don't get saved"): the DMR texts as Chats shows them, yours and theirs,
// are a list of their own (dmr_msgs) and were not kept: they go in the inbox's sector, after it. A sector whose header or record size doesn't match (another version's layout) is left as empty lists.
#include "msgkeep.h"
#include "flash.h"
#include "inbox.h"
#include "dmr.h"
#include "pocsag.h"
#include <string.h>

#define IB_MAGIC "WXIB"
#define PG_MAGIC "WXPG"
#define DM_MAGIC "WXDM"
#define DM_AT (FLASH_INBOX + 1408u)	// the DMR texts' part of the inbox's sector
_Static_assert(8 + sizeof(inbox_t) * NINBOX <= 1408 && 1408 + 8 + sizeof(dmr_msg_t) * DMR_NMSG <= 4096, "the inbox and the DMR texts share one sector");
static uint8_t hdr[8];			// (the lists go to flash straight from RAM: no copy)
static uint32_t ib_seen, pg_seen, ib_dirty_ms, pg_dirty_ms;
static int ib_dirty, pg_dirty;

static uint32_t dm_sig(void)
{
	uint32_t h = dmr_msg_seq * 2654435761u + (uint32_t)dmr_nmsg;
	for (int i = 0; i < dmr_nmsg; i++) h = h * 5 + dmr_msgs[i].unread + 2u * dmr_msgs[i].st + dmr_msgs[i].src;	// (read, sent, deleted)
	return h;
}
static uint32_t ib_sig(void) { uint32_t h = inbox_seq * 2654435761u; for (int i = 0; i < ninbox; i++) h = h * 3 + inbox[i].unread; return (h ^ (uint32_t)ninbox) * 31 + dm_sig(); }

void msgkeep_load(void)
{
	if (flash_read(FLASH_INBOX, hdr, 8) && !memcmp(hdr, IB_MAGIC, 4) && hdr[4] == sizeof(inbox_t) && hdr[5] <= NINBOX &&
	    flash_read(FLASH_INBOX + 8, inbox, sizeof inbox)) {
		ninbox = hdr[5];
		for (int i = 0; i < ninbox; i++) { inbox[i].at_min = INBOX_PREVIOUS_BOOT; inbox[i].from[sizeof inbox[i].from - 1] = 0; inbox[i].text[sizeof inbox[i].text - 1] = 0; }
	}
	if (flash_read(DM_AT, hdr, 8) && !memcmp(hdr, DM_MAGIC, 4) && hdr[4] == sizeof(dmr_msg_t) && hdr[5] <= DMR_NMSG &&
	    flash_read(DM_AT + 8, dmr_msgs, sizeof dmr_msgs)) {
		dmr_nmsg = hdr[5];
		for (int i = 0; i < dmr_nmsg; i++) {
			dmr_msgs[i].text[sizeof dmr_msgs[i].text - 1] = 0;
			if (dmr_msgs[i].st == DMR_ST_SENDING) dmr_msgs[i].st = DMR_ST_FAILED;	// (switched off while it went out)
		}
	}
	if (flash_read(FLASH_PAGES, hdr, 8) && !memcmp(hdr, PG_MAGIC, 4) && hdr[4] == (uint8_t)sizeof(page_t) && hdr[5] == (uint8_t)(sizeof(page_t) >> 8) && hdr[6] <= NPAGERMSG &&
	    flash_read(FLASH_PAGES + 8, pages, sizeof pages)) {
		npages = hdr[6];
		for (int i = 0; i < npages; i++) pages[i].text[PAGER_TXT - 1] = 0;
	}
	ib_seen = ib_sig(); pg_seen = pager_seq; ib_dirty = pg_dirty = 0;
}
static void save_ib(void)
{
	memcpy(hdr, IB_MAGIC, 4); hdr[4] = sizeof(inbox_t); hdr[5] = (uint8_t)ninbox; hdr[6] = hdr[7] = 0;
	int ok = 0;
	if (flash_erase(FLASH_INBOX)) {
		int ib_ok = flash_program(FLASH_INBOX + 8, inbox, sizeof inbox) && flash_program(FLASH_INBOX, hdr, 8);	// header last
		memcpy(hdr, DM_MAGIC, 4); hdr[4] = sizeof(dmr_msg_t); hdr[5] = (uint8_t)dmr_nmsg;
		int dm_ok = flash_program(DM_AT + 8, dmr_msgs, sizeof dmr_msgs) && flash_program(DM_AT, hdr, 8);
		ok = ib_ok && dm_ok;
	}
	ib_dirty = !ok;
	ib_dirty_ms = 0;	// if the chip failed, retry after a minute (or on shutdown), not every tick
}
static void save_pg(void)
{
	memcpy(hdr, PG_MAGIC, 4); hdr[4] = (uint8_t)sizeof(page_t); hdr[5] = (uint8_t)(sizeof(page_t) >> 8); hdr[6] = (uint8_t)npages; hdr[7] = 0;
	pg_dirty = !(flash_erase(FLASH_PAGES) && flash_program(FLASH_PAGES + 8, pages, sizeof pages) && flash_program(FLASH_PAGES, hdr, 8));
	pg_dirty_ms = 0;
}
void msgkeep_tick(uint32_t ms)
{
	uint32_t s = ib_sig(); if (s != ib_seen) { ib_seen = s; ib_dirty = 1; ib_dirty_ms = 0; }
	s = pager_seq; if (s != pg_seen) { pg_seen = s; pg_dirty = 1; pg_dirty_ms = 0; }
	if (ib_dirty && (ib_dirty_ms += ms) >= 60000) save_ib();
	if (pg_dirty && (pg_dirty_ms += ms) >= 60000) save_pg();
}
void msgkeep_flush(void)
{
	msgkeep_tick(0);
	if (ib_dirty) save_ib();
	if (pg_dirty) save_pg();
}
