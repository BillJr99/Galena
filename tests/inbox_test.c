// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// inbox.c on the PC: newest first, 16 kept, the same one within ten minutes once, unread counted and cleared.
#include <stdio.h>
#include <string.h>
#include "../src/inbox.h"
static int fails;
static void check(const char *w, int ok) { printf("%s  %s\n", ok ? "ok  " : "FAIL", w); if (!ok) fails++; }
int main(void)
{
	inbox_clock(12, 30, 0);
	inbox_add(IN_APRS, "EA7XYZ-9", "Hola desde el coche");
	inbox_add(IN_POCSAG, "1234567", "PAGE TEST");
	check("newest first", ninbox == 2 && inbox[0].type == IN_POCSAG && !strcmp(inbox[1].from, "EA7XYZ-9"));
	check("stamped with the clock", inbox[0].hour == 12 && inbox[0].minute == 30);
	check("two new", inbox_unread() == 2);
	inbox_add(IN_DSTAR, "EA7JRS", "D-STAR text   ");
	inbox_add(IN_DSTAR, "EA7JRS", "D-STAR text");
	check("the same one twice within ten minutes: once (trailing spaces off)", ninbox == 3 && !strcmp(inbox[0].text, "D-STAR text"));
	inbox_clock(12, 41, 11);
	inbox_add(IN_DSTAR, "EA7JRS", "D-STAR text");
	check("eleven minutes later: again", ninbox == 4);
	inbox_read(0); inbox_read(1);
	check("read: two left new", inbox_unread() == 2);
	inbox_add(IN_M17, "EA7JRS", "");
	check("an empty text is not kept", ninbox == 4);
	char t[80]; for (int i = 0; i < 20; i++) { snprintf(t, sizeof t, "msg %d", i); inbox_add(IN_DMR, "2141234", t); }
	check("16 kept, the newest at the top", ninbox == NINBOX && !strcmp(inbox[0].text, "msg 19") && !strcmp(inbox[15].text, "msg 4"));
	inbox_add(IN_APRS, "X", "\x01" "bad\x7f" "chars");
	check("only printable characters", !strcmp(inbox[0].text, " bad chars"));
	check("type names", !strcmp(inbox_type_name(IN_FLEX), "FLEX") && !strcmp(inbox_type_name(IN_WAVEX), "WaveX"));
	printf("inbox_test: %s\n", fails ? "FAILED" : "all passed");
	return fails != 0;
}
