// SPDX-License-Identifier: GPL-3.0-or-later
// FLEX decoder test: 8 kHz audio files from tests/flex_gen.py (NAME.raw, NAME.exp, cases.txt) through flex_samples(), in
// the 256-sample pieces the radio's pump() gives it, and the pages that come out against what was sent. Each case says
// how much of it must be found (100: all of it, in order, nothing else); 0 is for the cases that only report.
// Also: a real recording, if given (raw 8 kHz) with multimon-ng's lines for it (tests/flex_test.sh does both).
//   tests/flex_test.sh [path/to/multimon-ng-source]
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/flex.c"		// the statics are reset between cases
radio_view_t rv;
#define MAXP 200
static char got[MAXP][PAGER_TXT + 16]; static int ng;
void pocsag_pager_add(uint32_t ric, uint8_t func, uint8_t numeric, uint8_t baud, const char *text);	// pocsag.c's, for the page list
void pager_add(uint32_t ric, uint8_t func, uint8_t numeric, uint8_t baud, const char *text)
{
	if (baud != 16 || func != 3) printf("FAIL page is not FLEX text (baud %d func %d)\n", baud, func);
	pocsag_pager_add(ric, func, numeric, baud, text);	// pages[]: what the dedup looks at
	if (ng < MAXP) snprintf(got[ng++], sizeof got[0], "%09u|%s", ric, text);
}
static void reset(void)
{
	st = HUNT; sh = sl = 0; cnt = 0; dc = lpf = 0; clk = 0; last = s1 = s2 = 0; flex_syncs = 0; ng = 0; npages = 0;
	memset(fr, 0, sizeof fr); memset(grp, 0, sizeof grp);
}
static int fails;
static int run_file(const char *raw)
{
	FILE *f = fopen(raw, "rb"); if (!f) { printf("FAIL cannot open %s\n", raw); fails++; return 0; }
	static int16_t b[256]; int n; size_t total = 0;
	while ((n = (int)fread(b, 2, 256, f)) > 0) { flex_samples(b, n); total += (size_t)n; }
	fclose(f); return (int)total;
}
static int read_lines(const char *path, char l[MAXP][PAGER_TXT + 16])
{
	FILE *f = fopen(path, "r"); int n = 0; if (!f) return -1;
	while (n < MAXP && fgets(l[n], PAGER_TXT + 16, f)) { l[n][strcspn(l[n], "\n")] = 0; n++; }
	fclose(f); return n;
}
static char exp_[MAXP][PAGER_TXT + 16];
int main(int argc, char **argv)
{
	if (argc < 2) { printf("usage: flex_test CASEDIR [real.raw real.exp]\n"); return 2; }
	char path[512], name[128]; int pct;
	snprintf(path, sizeof path, "%s/cases.txt", argv[1]);
	FILE *cf = strcmp(argv[1], "-") ? fopen(path, "r") : NULL;	// "-": only the real recording
	if (!cf && strcmp(argv[1], "-")) { printf("no %s\n", path); return 2; }
	int nc = 0;
	while (cf && fscanf(cf, "%127s %d", name, &pct) == 2) {
		reset();
		snprintf(path, sizeof path, "%s/%s.raw", argv[1], name); run_file(path);
		snprintf(path, sizeof path, "%s/%s.exp", argv[1], name); int ne = read_lines(path, exp_);
		int found = 0, k = 0;
		for (int i = 0; i < ne; i++) for (int j = k; j < ng; j++) if (!strcmp(exp_[i], got[j])) { found++; k = j + 1; break; }
		int ok = ne ? found * 100 / ne >= pct : 1;
		if (pct == 100 && ng != ne) ok = 0;		// nothing missing and nothing more
		printf("%s %-18s sent %2d  found %2d  pages %2d  syncs %2u%s\n", ok ? "ok  " : "FAIL", name, ne, found, ng, flex_syncs, pct ? "" : "  (info)");
		if (!ok) { fails++; for (int j = 0; j < ng; j++) printf("       got: %.100s\n", got[j]); }
		nc++;
	}
	if (cf) fclose(cf);
	if (argc > 3) {		// a real recording and what multimon-ng made of it: every message of its, once each
		reset(); run_file(argv[2]);
		int ne = read_lines(argv[3], exp_), found = 0; static char used[MAXP];
		memset(used, 0, sizeof used);
		for (int i = 0; i < ne; i++) for (int j = 0; j < ng; j++) {
			const char *a = exp_[i], *b = got[j];
			if (FLEX_DEDUP) { a = strchr(a, '|'); b = strchr(b, '|'); }	// one page for many capcodes: the text only
			if (!used[j] && !strcmp(a, b)) { used[j] = 1; found++; break; }
		}
		int ok = found == ne && ng == ne;
		printf("%s real recording     multimon-ng %2d  found %2d  pages %2d  syncs %2u\n", ok ? "ok  " : "FAIL", ne, found, ng, flex_syncs);
		if (!ok) fails++;
	}
	{	// the capcode filter: the first digits of the capcode as 7 digits
		extern uint32_t pager_pfx; extern uint8_t pager_pfxn; extern int pager_match(uint32_t);
		static const struct { uint32_t pfx; uint8_t n; uint32_t ric; int want; } c[] = {
			{ 0, 0, 1503691, 1 }, { 15, 2, 1503691, 1 }, { 15, 2, 1603691, 0 }, { 1503, 4, 1503691, 1 }, { 1504, 4, 1503691, 0 },
			{ 1503691, 7, 1503691, 1 }, { 1503691, 7, 1503692, 0 }, { 9, 2, 911234, 1 }, { 19, 2, 911234, 0 }, { 0, 2, 150, 1 },
			{ 1, 1, 12345678, 0 }, { 0, 0, 12345678, 1 } };
		int bad = 0;
		for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) { pager_pfx = c[i].pfx; pager_pfxn = c[i].n; if (pager_match(c[i].ric) != c[i].want) { bad++; printf("       filter case %u wrong\n", i); } }
		pager_pfx = 0; pager_pfxn = 0;
		printf("%s capcode filter    %u cases\n", bad ? "FAIL" : "ok  ", (unsigned)(sizeof c / sizeof c[0])); if (bad) fails++; nc++;
	}
	printf("%s: %d cases, %d failed\n", fails ? "FAILED" : "PASSED", nc, fails);
	return fails != 0;
}
