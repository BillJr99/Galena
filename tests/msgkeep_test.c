// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 1.8 test6: the texts kept over power-off (msgkeep.c), on a pretend flash: the inbox and the DMR texts of
// Chats come back as they were; one going out at power-off comes back as not sent; a deleted one stays deleted; a
// sector written by 1.8 test1-5 (the inbox alone) still reads; read / sent states are written too.
#include <stdio.h>
#include <string.h>
#include "../src/msgkeep.h"
#include "../src/flash.h"
#include "../src/inbox.h"
#include "../src/dmr.h"
#include "../src/pocsag.h"
static uint8_t mem[0x3000]; static int erases, fails, n, fail_erase, fail_program;
#define A(a) ((a) - FLASH_INBOX)
int flash_read(uint32_t a, void *d, uint32_t l) { memcpy(d, mem + A(a), l); return 1; }
int flash_erase(uint32_t a) { erases++; if (fail_erase) { fail_erase--; return 0; } memset(mem + A(a), 0xFF, 4096); return 1; }
int flash_program(uint32_t a, const void *s, uint32_t l) { if (fail_program) { fail_program--; return 0; } for (uint32_t i = 0; i < l; i++) mem[A(a) + i] &= ((const uint8_t *)s)[i]; return 1; }
dmr_msg_t dmr_msgs[DMR_NMSG]; int dmr_nmsg; uint32_t dmr_msg_seq;
page_t pages[NPAGERMSG]; int npages; uint32_t pager_seq;
static void ck(const char *w, int ok) { n++; if (!ok) { fails++; printf("FAIL %s\n", w); } }
static void add(uint32_t src, uint32_t dst, int mine, int st, const char *t)
{
	dmr_msg_t *m = &dmr_msgs[dmr_nmsg++]; memset(m, 0, sizeof *m);
	m->src = src; m->dst = dst; m->mine = (uint8_t)mine; m->st = (uint8_t)st; m->unread = !mine; strcpy(m->text, t); dmr_msg_seq++;
}
static void restart(void) { memset(inbox, 0, sizeof inbox); ninbox = 0; memset(dmr_msgs, 0, sizeof dmr_msgs); dmr_nmsg = 0; dmr_msg_seq = 0; npages = 0; pager_seq = 0; inbox_clock(0, 0, 0); msgkeep_load(); }
int main(void)
{
	memset(mem, 0xFF, sizeof mem);
	restart(); ck("an empty flash: nothing", !ninbox && !dmr_nmsg);
	add(3187654, 3136001, 0, 0, "hello"); inbox_add(IN_DMR, "3187654", "hello");
	add(3136001, 3187654, 1, DMR_ST_SENT, "hi there"); add(3136001, 3187654, 1, DMR_ST_SENDING, "last one");
	msgkeep_flush(); restart();
	ck("three texts back", dmr_nmsg == 3 && !strcmp(dmr_msgs[0].text, "hello") && dmr_msgs[0].src == 3187654 && dmr_msgs[0].unread);
	ck("yours, sent", dmr_msgs[1].mine && dmr_msgs[1].st == DMR_ST_SENT && dmr_msgs[1].dst == 3187654);
	ck("one going out at power-off: not sent", dmr_msgs[2].st == DMR_ST_FAILED);
	ck("the inbox too", ninbox == 1 && !strcmp(inbox[0].text, "hello"));
	int e = erases; msgkeep_tick(70000); msgkeep_flush(); ck("nothing new: no write", erases == e);
	dmr_msgs[0].unread = 0; msgkeep_tick(10); msgkeep_tick(59000); ck("read: not yet", erases == e); msgkeep_tick(2000); ck("written a minute later", erases == e + 1);
	restart(); ck("read is kept", dmr_nmsg == 3 && !dmr_msgs[0].unread);
	memmove(&dmr_msgs[0], &dmr_msgs[1], 2 * sizeof dmr_msgs[0]); dmr_nmsg = 2; msgkeep_flush(); restart(); ck("deleted stays deleted", dmr_nmsg == 2 && !strcmp(dmr_msgs[0].text, "hi there"));
	dmr_nmsg = 0; for (int i = 0; i < DMR_NMSG; i++) add(i + 1, 9, 0, 0, "0123456789012345678901234567890123456789012345678901234567890"); for (int i = 0; i < 20; i++) { char f[8]; sprintf(f, "%d", i); inbox_add(IN_DMR, f, "x"); }
	msgkeep_flush(); restart(); ck("both lists full", dmr_nmsg == DMR_NMSG && dmr_msgs[31].src == 32 && strlen(dmr_msgs[31].text) == 61 && ninbox == NINBOX && !strcmp(inbox[0].from, "19"));
	memset(mem + 1408, 0xFF, 4096 - 1408); restart(); ck("a sector of test1-5: the inbox reads, no DMR texts", ninbox == NINBOX && !dmr_nmsg);
	// An old persisted message has no valid uptime timestamp after reboot.
	inbox_clock(0, 1, 1); uint32_t seq = inbox_seq;
	inbox_add(IN_DMR, "19", "x"); ck("same text after reboot is received", inbox_seq == seq + 1);
	inbox_add(IN_DMR, "19", "x"); ck("same text again this boot is suppressed", inbox_seq == seq + 1);
	// A flash failure is retried after a minute, not forgotten or retried in a tight loop.
	add(42, 9, 1, DMR_ST_SENT, "retry me"); fail_erase = 1;
	msgkeep_flush(); e = erases; msgkeep_tick(1000); ck("erase failure: retry delayed", erases == e);
	msgkeep_tick(59000); ck("erase failure: retried", erases == e + 1);
	restart(); ck("message survived retry", dmr_nmsg && !strcmp(dmr_msgs[dmr_nmsg - 1].text, "retry me"));
	inbox_add(IN_APRS, "TEST", "program retry"); fail_program = 1; msgkeep_flush();
	e = erases; msgkeep_tick(60000); ck("program failure: retried", erases == e + 1);
	restart(); ck("inbox survived program retry", ninbox && !strcmp(inbox[0].text, "program retry"));
	// At a full pager list, another page can share the capcode, text and minute but differ in function/baud.
	npages = NPAGERMSG; pager_seq++; pages[0].ric = 42; strcpy(pages[0].text, "same page");
	pages[0].func = 1; pages[0].baud = 5; msgkeep_flush();
	memmove(pages + 1, pages, sizeof pages[0] * (NPAGERMSG - 1)); pages[0].func = 2; pages[0].baud = 12; pager_seq++;
	msgkeep_flush(); restart(); ck("new page with identical text and stamp persisted", npages == NPAGERMSG && pages[0].func == 2 && pages[0].baud == 12);
	pages[0].ric = 43; pager_seq++; fail_program = 1; msgkeep_flush();
	e = erases; msgkeep_tick(60000); ck("pager program failure: retried", erases == e + 1);
	restart(); ck("pager survived retry", npages == NPAGERMSG && pages[0].ric == 43);
	printf("msgkeep_test: %d checks, %d failed\n", n, fails); return fails != 0;
}
