// SPDX-License-Identifier: GPL-3.0-or-later
// src/wxtext.c:49: a message still on the air keeps its place in the log. log_add() drops the oldest entry when the
// log is full and shifts the rest down, but out_slot (the entry a confirmation or a failure is written to) was not
// moved with them. So after one more received message the reply landed on the received entry and the real outgoing
// entry stayed WX_SENDING. This fills the log, sends, receives one more, then lets the far radio confirm.
#include <stdio.h>
#include <string.h>
#include "../src/wxtext.c"

static int fails, n;
static void ck(const char *what, int ok) { n++; if (!ok) { printf("FAIL %s\n", what); fails++; } }
static int slot_of(const char *t) { for (int i = 0; i < wxt.n; i++) if (!strcmp(wxt.log[i].t, t)) return i; return -1; }
static void reply(uint8_t to_id)		// a reply confirming message to_id, as the far radio sends it
{
	uint8_t p[32]; memset(p, 0, sizeof p);
	p[0] = 0xB5; p[1] = 9; p[2] = 77; p[3] = 0; p[4] = me; p[5] = to_id;
	p[29] = sum(p);
	uint8_t s[32]; memcpy(s, p, 32); scramble(s);	// check() unscrambles what it reads
	for (int i = 0; i < 32; i++) rx[i] = s[i ^ 1];	// and reads the FIFO words swapped
	take();
}
int main(void)
{
	wxtext_init(1);
	for (int i = 0; i < WXT_LOG; i++) { char t[8]; sprintf(t, "f%d", i); log_add(t, 3, WX_GOT, 2); }
	ck("the log is full", wxt.n == WXT_LOG);
	ck("send accepted", wxtext_send("out") == 1);
	ck("the outgoing entry is the newest", slot_of("out") == wxt.n - 1 && slot_of("out") == (int)wxt.out_slot);
	log_add("got", 3, WX_GOT, 3);			// the log rotates under the outgoing entry
	ck("the outgoing entry moved down with the log", slot_of("out") == (int)wxt.out_slot);
	reply(wxt.out_id);				// they read us: the confirmation must land on the outgoing entry
	ck("the outgoing entry is confirmed", wxt.log[slot_of("out")].st == WX_OK);
	ck("the received entry keeps its own state", wxt.log[slot_of("got")].st == WX_GOT);
	ck("no longer sending", !wxt.sending);
	if (fails) { printf("wxtext_log_test: %d of %d failed\n", fails, n); return 1; }
	printf("wxtext_log_test: all %d passed\n", n);
	return 0;
}
