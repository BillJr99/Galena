// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: SAME: headers modulated, with noise, and read back; a copy spoilt (the vote); the fields; the match.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../src/same.h"
static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static int16_t au[8000 * 40];
static int put_burst(int n, const char *t, int noise, int spoil)
{
	int k = same_modulate(t, 8000, au + n, (int)(sizeof au / sizeof au[0]) - n - 8000);
	for (int i = 0; i < k; i++) au[n + i] = (int16_t)(au[n + i] + (rand() % (2 * noise + 1)) - noise);
	if (spoil) for (int i = 0; i < 300; i++) au[n + 4000 + i] = (int16_t)(rand() % 16000 - 8000);	// a burst of noise in this copy
	n += k;
	for (int i = 0; i < 8000; i++) au[n++] = (int16_t)((rand() % (2 * noise + 1)) - noise);	// a second between copies
	return n;
}
static int run(const char *t, int noise, int spoil1, same_msg_t *m, int *eom)
{
	same_reset();
	int n = 0;
	for (int i = 0; i < 4000; i++) au[n++] = (int16_t)((rand() % (2 * noise + 1)) - noise);
	for (int c = 0; c < 3; c++) n = put_burst(n, t, noise, c == 1 && spoil1);
	for (int c = 0; c < 3; c++) n = put_burst(n, "NNNN", noise, 0);
	int got = 0; *eom = 0;
	for (int i = 0; i < n; i += 128) { same_samples(au + i, n - i < 128 ? n - i : 128); if (same_poll(m)) got++; if (same_eom()) (*eom)++; }
	return got;
}
// two different alerts back to back: the second starts inside the 12 s window of the first
static int run_two(const char *a, const char *b, same_msg_t *m, int *second)
{
	same_reset();
	int n = 0;
	for (int i = 0; i < 4000; i++) au[n++] = 0;
	for (int c = 0; c < 3; c++) n = put_burst(n, a, 0, 0);
	for (int c = 0; c < 3; c++) n = put_burst(n, b, 0, 0);
	for (int c = 0; c < 3; c++) n = put_burst(n, "NNNN", 0, 0);
	int got = 0; *second = 0;
	for (int i = 0; i < n; i += 128) {
		same_samples(au + i, n - i < 128 ? n - i : 128);
		if (same_poll(m)) { got++; if (!strcmp(m->ev, "SVR")) (*second)++; }
	}
	return got;
}
int main(void)
{
	same_msg_t m; int eom;
	const char *h = "ZCZC-WXR-TOR-036047-036081+0030-3451405-KOKX/NWS-";
	CHECK(run(h, 0, 0, &m, &eom) == 1 && eom == 1, "clean: one header, one end");
	CHECK(!strcmp(m.org, "WXR") && !strcmp(m.ev, "TOR") && m.nloc == 2 && m.loc[0] == 36047 && m.loc[1] == 36081, "fields: %s %s %d %u", m.org, m.ev, m.nloc, m.loc[0]);
	CHECK(m.dur_min == 30 && m.jd == 345 && m.hh == 14 && m.mm == 5 && !strcmp(m.sender, "KOKX/NWS"), "times and sender: %u %u %u:%u %s", m.dur_min, m.jd, m.hh, m.mm, m.sender);
	for (int s = 0; s < 6; s++) { srand(s + 1); CHECK(run(h, 2500, 0, &m, &eom) == 1 && !strcmp(m.ev, "TOR"), "with noise (seed %d)", s); }
	for (int s = 0; s < 6; s++) { srand(s + 21); CHECK(run(h, 7000, 0, &m, &eom) == 1 && m.loc[0] == 36047, "noise near the tones' level (seed %d)", s); }
	for (int s = 0; s < 6; s++) { srand(s + 11); CHECK(run(h, 1500, 1, &m, &eom) == 1 && m.loc[1] == 36081, "a copy spoilt (seed %d)", s); }
	const char *long_h = "ZCZC-CIV-EVI-012001-012003-012005-012007-012009-012011-012013-012015-012017-012019+0100-0011200-WFLA/TV -";
	CHECK(run(long_h, 1000, 0, &m, &eom) == 1 && m.nloc == SAME_LOCS && m.nloc_sent == 10 && !strcmp(m.sender, "WFLA/TV"), "ten areas, eight kept: %d of %d", m.nloc, m.nloc_sent);
	CHECK(!same_parse("ZCZC-WXR-TOR-03604+0030-3451405-KOKX/NWS-", &m) && !same_parse("ZCZC-WXR-TOR-036047+0030-3671405-KOKX/NWS-", &m), "bad headers refused");
	CHECK(!strcmp(same_event_name("SVR"), "Severe Thunderstorm Warning") && same_event_level("TOR") == 3 && same_event_level("RWT") == 0 && same_event_level("XYW") == 2 && !same_event_name("XYZ"), "events");
	CHECK(!strcmp(same_org_name("WXR"), "National Weather Service"), "originator");
	{
		const char *h2 = "ZCZC-WXR-SVR-036047-036081+0030-3451405-KOKX/NWS-";
		int second = 0, got = run_two(h, h2, &m, &second);
		CHECK(got == 2 && second == 1 && !strcmp(m.ev, "SVR"), "an alert right after the last: %d headers, second %s", got, m.ev);
	}
	same_parse("ZCZC-WXR-SVR-036047-136081-042000+0100-3451405-KOKX/NWS-", &m);
	uint32_t kings = 36047, queens_nw = 236081, queens = 36081, pa = 42101, nj = 34013, none[2] = { 0, 0 };
	CHECK(same_matches(&m, &kings, 1), "the county itself");
	CHECK(same_matches(&m, &queens_nw, 1) == 0, "another part of the county (1 sent, 2 mine)");
	CHECK(same_matches(&m, &queens, 1), "the whole county is mine, a part was sent");
	CHECK(same_matches(&m, &pa, 1), "the whole state (CCC 000)");
	CHECK(!same_matches(&m, &nj, 1), "another state");
	CHECK(same_matches(&m, none, 2), "no codes: every message");
	printf("same_test: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
