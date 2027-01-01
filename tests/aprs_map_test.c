// SPDX-License-Identifier: GPL-3.0-or-later
// Host test for the N2MP reader: a made-up town built from the published field facts, walked through
// src/aprs_map.c, the malformed-image refusals and a fixed-seed fuzz loop. No radio, no other code.
#include <stdio.h>
#include <string.h>
#include "../src/aprs_map.h"

#define FIXTURE "tests/data/n2mp_town.n2map"

static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

static int enc_line(uint8_t *o, int cls, const int16_t *pts, int n)
{
	int k = 0;
	o[k++] = (uint8_t)cls; o[k++] = (uint8_t)n;
	put16(o + k, (uint16_t)pts[0]); put16(o + k + 2, (uint16_t)pts[1]); k += 4;
	for (int i = 1; i < n; i++) {
		int dx = pts[2 * i] - pts[2 * i - 2], dy = pts[2 * i + 1] - pts[2 * i - 1];
		if (dx >= -127 && dx <= 127 && dy >= -127 && dy <= 127) {
			o[k++] = (uint8_t)(dx & 0xFF); o[k++] = (uint8_t)(dy & 0xFF);
		} else {
			o[k++] = 0x80; put16(o + k, (uint16_t)dx); put16(o + k + 2, (uint16_t)dy); k += 4;
		}
	}
	return k;
}

static void fix_crc(uint8_t *b, uint32_t size) { put32(b + 12, aprs_map_crc32(b + APRS_MAP_HEADER, size - APRS_MAP_HEADER)); }

static uint32_t make_map(uint8_t *b)
{
	const int16_t major[] = { 0, 0, 1000, 1000 };
	const int16_t street[] = { 500, 500, 500, 900 };
	uint8_t d0[32], d1[32], idx0[8], idx1[8 * 8 * 4 + 4];
	int n0 = enc_line(d0, 0, major, 2), n1 = enc_line(d1, 5, street, 2);
	memset(idx0, 0, sizeof idx0); put32(idx0 + 4, n0);
	memset(idx1, 0, sizeof idx1);
	for (int c = 0; c <= 64; c++) put32(idx1 + c * 4, c < 17 ? 0 : (uint32_t)n1);
	uint32_t i1 = APRS_MAP_HEADER + sizeof idx0;
	uint32_t dat = i1 + sizeof idx1;		// both indexes first, then the level data
	uint32_t d1at = dat + n0;
	uint32_t size = d1at + n1;
	put32(b, APRS_MAP_MAGIC); b[4] = APRS_MAP_VERSION; b[5] = 2; put16(b + 6, APRS_MAP_HEADER); put32(b + 8, size);
	memcpy(b + 16, "Made Up", 7);
	put32(b + 40, 429600000u); put32(b + 44, (uint32_t)-787000000);
	put32(b + 48, (uint32_t)(0.011132 * 4294967296.0)); put32(b + 52, (uint32_t)(0.0110574 * 4294967296.0));
	put32(b + 56, 8000); put32(b + 60, 8000);
	uint8_t *o = b + 64;
	put16(o, 4000); o[2] = 2; put16(o + 4, 1); put16(o + 6, 1); put32(o + 8, APRS_MAP_HEADER); put32(o + 12, dat);
	o += 16;
	put16(o, 1000); o[2] = 0; put16(o + 4, 8); put16(o + 6, 8); put32(o + 8, i1); put32(o + 12, d1at);
	memcpy(b + APRS_MAP_HEADER, idx0, sizeof idx0);
	memcpy(b + i1, idx1, sizeof idx1);
	memcpy(b + dat, d0, n0);
	memcpy(b + d1at, d1, n1);
	fix_crc(b, size);
	return size;
}

struct src {
	const uint8_t *b;
	uint32_t len;
	uint32_t highest;
	int oob;
};
static int src_get(void *ctx, uint32_t off, void *buf, uint32_t n)
{
	struct src *s = ctx;
	if (off > s->len || n > s->len - off) { s->oob++; return 0; }
	if (off + n > s->highest) s->highest = off + n;
	memcpy(buf, s->b + off, n);
	return 1;
}

static int segs, bad;
static void seg(void *ctx, int cls, int x0, int y0, int x1, int y1)
{
	(void)ctx;
	segs++;
	if (cls == 0 && x0 == 0 && y0 == 0 && x1 == 4000 && y1 == 4000) return;
	if (cls == 5 && x0 == 500 && y0 == 2500 && x1 == 500 && y1 == 2900) return;
	bad++;
}

static uint32_t rng = 123456789u;
static uint32_t rnd(void) { rng = rng * 1664525u + 1013904223u; return rng; }

static int walk_all(const aprs_map_t *m, int expect_ok)
{
	segs = 0; bad = 0;
	for (int k = 0; k < m->nlev; k++) {
		int r = aprs_map_walk(m, k, seg, 0);
		if (expect_ok && r != 1) { printf("FAIL walk level %d stopped: %d\n", k, r); return 1; }
	}
	return 0;
}

static int fuzz(uint8_t *base, uint32_t size, uint8_t *work)
{
	int opened = 0;
	for (int it = 0; it < 4000; it++) {
		memcpy(work, base, size);
		uint32_t len = size;
		if (rnd() & 1) len = rnd() % (size + 1);
		int nmut = 1 + rnd() % 8;
		for (int k = 0; k < nmut && len; k++) work[rnd() % len] = (uint8_t)rnd();
		if (len == size) fix_crc(work, len);	// a corrected CRC: only bounds can refuse it
		aprs_map_t fm;
		if (!aprs_map_open(work, len, &fm)) continue;
		opened++;
		segs = 0; bad = 0;
		walk_all(&fm, 0);
		if (segs > 1000000) { printf("FAIL fuzz: unbounded walk\n"); return 1; }
	}
	printf("fuzz: 4000 images, %d passed open()\n", opened);
	if (opened < 500) { printf("FAIL fuzz: only %d images reached the walk, want at least 500\n", opened); return 1; }
	return 0;
}


// ---- exact resume equivalence and view-cell coverage ----
#define MAX_REC 8192
struct segrec { int cls, x0, y0, x1, y1; };
static struct segrec rec_full[MAX_REC], rec_view[MAX_REC];
static int nfull, nview;
static void full_cb(void *ctx, int cls, int x0, int y0, int x1, int y1)
{
	(void)ctx;
	if (nfull < MAX_REC) { struct segrec *r = &rec_full[nfull]; r->cls = cls; r->x0 = x0; r->y0 = y0; r->x1 = x1; r->y1 = y1; }
	nfull++;
}
static void view_cb(void *ctx, int cls, int x0, int y0, int x1, int y1)
{
	(void)ctx;
	if (nview < MAX_REC) { struct segrec *r = &rec_view[nview]; r->cls = cls; r->x0 = x0; r->y0 = y0; r->x1 = x1; r->y1 = y1; }
	nview++;
}
static int same_recs(int n)
{
	if (nfull != n) return 0;
	for (int i = 0; i < n; i++) if (memcmp(&rec_full[i], &rec_view[i], sizeof rec_full[0])) return 0;
	return 1;
}

// Every budget from 1 to the segment total must join into exactly one full walk.
static int check_resume(const aprs_map_t *m, int level, const char *what)
{
	nfull = 0;
	if (aprs_map_walk(m, level, full_cb, 0) != 1) { printf("FAIL %s: full walk\n", what); return 1; }
	if (nfull > MAX_REC) { printf("FAIL %s: more than %d segments\n", what, MAX_REC); return 1; }
	uint32_t cells = (uint32_t)m->levels[level].nx * m->levels[level].ny;
	for (uint32_t budget = 1; budget <= (uint32_t)nfull + cells; budget++) {
		nview = 0;
		uint32_t next = 0xFFFFFFFFu, off = 0, skip = 0, calls = 0;
		for (;;) {
			int r = aprs_map_walk_view(m, level, 0, 0, m->width, m->height, budget, &next, &off, &skip, view_cb, 0);
			if (r < 0) { printf("FAIL %s: view walk bad at budget %u\n", what, budget); return 1; }
			if (++calls > (uint32_t)nfull + cells + 2) { printf("FAIL %s: view walk did not finish at budget %u\n", what, budget); return 1; }
			if (r == 0) break;
		}
		if (!same_recs(nfull)) { printf("FAIL %s: budget %u gave %d segments, want %d\n", what, budget, nview, nfull); return 1; }
	}
	return 0;
}

struct rcell { int segs; };
static uint32_t make_random_map(uint8_t *b, uint32_t seed, struct rcell *cells, int *ncell, uint16_t *cellsz, uint16_t *nxo, uint16_t *nyo)
{
	rng = seed * 2654435761u + 1;
	uint16_t cell = (uint16_t)(500u << (rnd() % 3));
	uint16_t shift = cell > 1000 ? 1 : 0, range = cell >> shift;
	uint16_t nx = 1 + (uint16_t)(rnd() % 4), ny = 1 + (uint16_t)(rnd() % 4);
	if ((int)nx * ny > 16) { nx = 4; ny = 1; }
	uint8_t idx[16 * 4 + 4], dat[16 * 3 * 80];
	memset(idx, 0, sizeof idx);
	int dn = 0;
	struct rcell rc[16];
	for (uint16_t c = 0; c < nx * ny; c++) {
		put32(idx + c * 4, (uint32_t)dn);
		rc[c].segs = 0;
		int nl = (int)(rnd() % 4);
		for (int l = 0; l < nl; l++) {
			int16_t pts[8][2];
			int np = 2 + (int)(rnd() % 4);
			for (int p = 0; p < np; p++) { pts[p][0] = (int16_t)(rnd() % range); pts[p][1] = (int16_t)(rnd() % range); }
			dn += enc_line(dat + dn, (int)(rnd() % 12), &pts[0][0], np);
			rc[c].segs += np - 1;
		}
	}
	put32(idx + nx * ny * 4, (uint32_t)dn);
	uint32_t size = APRS_MAP_HEADER + sizeof idx + (uint32_t)dn;
	put32(b, APRS_MAP_MAGIC); b[4] = APRS_MAP_VERSION; b[5] = 1; put16(b + 6, APRS_MAP_HEADER); put32(b + 8, size);
	put32(b + 40, 429600000u); put32(b + 44, (uint32_t)-787000000);
	put32(b + 48, (uint32_t)(0.011132 * 4294967296.0)); put32(b + 52, (uint32_t)(0.0110574 * 4294967296.0));
	put32(b + 56, (uint32_t)cell * nx); put32(b + 60, (uint32_t)cell * ny);
	uint8_t *o = b + 64;
	put16(o, cell); o[2] = (uint8_t)shift; put16(o + 4, nx); put16(o + 6, ny);
	put32(o + 8, APRS_MAP_HEADER); put32(o + 12, APRS_MAP_HEADER + sizeof idx);
	memcpy(b + APRS_MAP_HEADER, idx, sizeof idx);
	memcpy(b + APRS_MAP_HEADER + sizeof idx, dat, dn);
	fix_crc(b, size);
	memcpy(cells, rc, sizeof rc);
	*ncell = nx * ny; *cellsz = cell; *nxo = nx; *nyo = ny;
	return size;
}

// Two adjacent cells each hold their own run of one road; a view of the right cell must still see it.
static uint32_t make_crossing(uint8_t *b)
{
	const int16_t west[] = { 0, 500, 999, 500 }, east[] = { 0, 500, 999, 500 };
	uint8_t d0[32], d1[32], idx[12];
	int n0 = enc_line(d0, 0, west, 2), n1 = enc_line(d1, 0, east, 2);
	put32(idx, 0); put32(idx + 4, n0); put32(idx + 8, n0 + n1);
	uint32_t size = APRS_MAP_HEADER + sizeof idx + n0 + n1;
	put32(b, APRS_MAP_MAGIC); b[4] = APRS_MAP_VERSION; b[5] = 1; put16(b + 6, APRS_MAP_HEADER); put32(b + 8, size);
	put32(b + 48, (uint32_t)(0.011132 * 4294967296.0)); put32(b + 52, (uint32_t)(0.0110574 * 4294967296.0));
	put32(b + 56, 2000); put32(b + 60, 1000);
	uint8_t *o = b + 64;
	put16(o, 1000); o[2] = 0; put16(o + 4, 2); put16(o + 6, 1); put32(o + 8, APRS_MAP_HEADER); put32(o + 12, APRS_MAP_HEADER + sizeof idx);
	memcpy(b + APRS_MAP_HEADER, idx, sizeof idx);
	memcpy(b + APRS_MAP_HEADER + sizeof idx, d0, n0);
	memcpy(b + APRS_MAP_HEADER + sizeof idx + n0, d1, n1);
	fix_crc(b, size);
	return size;
}

int main(int argc, char **argv)
{
	static uint8_t buf[APRS_MAP_HEADER + 8 + 8 * 8 * 4 + 4 + 64], work[sizeof buf];
	uint32_t size = make_map(buf);
	static uint8_t base[sizeof buf];
	memcpy(base, buf, size);
	aprs_map_t m;
	if (!aprs_map_open(buf, size, &m)) { printf("FAIL open\n"); return 1; }
	if (m.nlev != 2 || m.width != 8000 || m.height != 8000) { printf("FAIL header\n"); return 1; }
	if (walk_all(&m, 1) || segs != 2 || bad) { printf("FAIL walk: %d segments, %d unexpected\n", segs, bad); return 1; }
	// The header projects a position to metres from the south-west corner.
	double e, n;
	aprs_map_proj(&m, 4296000, -7870000, &e, &n);
	if (e < -0.001 || e > 0.001 || n < -0.001 || n > 0.001) { printf("FAIL project origin %.3f %.3f\n", e, n); return 1; }
	aprs_map_proj(&m, 4296000, -7869990, &e, &n);
	if (e < 11.1 || e > 11.2) { printf("FAIL project east %.3f\n", e); return 1; }
	if (aprs_map_level_for(&m, 2000) != 1 || aprs_map_level_for(&m, 20000) != 0) { printf("FAIL level pick\n"); return 1; }

	if (argc > 1 && !strcmp(argv[1], "--fixture")) {
		FILE *w = fopen(FIXTURE, "wb");
		if (!w || fwrite(base, 1, size, w) != size) { printf("FAIL writing fixture\n"); return 1; }
		fclose(w);
	}

	// The same image, from the committed fixture, drives the JavaScript reader too.
	FILE *f = fopen(FIXTURE, "rb");
	if (!f) { printf("FAIL fixture %s missing\n", FIXTURE); return 1; }
	static uint8_t file[sizeof buf];
	size_t got = fread(file, 1, sizeof file, f);
	fclose(f);
	if (got != size || memcmp(file, buf, size)) { printf("FAIL fixture differs from the built map\n"); return 1; }
	if (!aprs_map_open(file, got, &m) || walk_all(&m, 1) || segs != 2 || bad) { printf("FAIL fixture walk\n"); return 1; }

	// The flash-style byte source: checked only by the write path, never re-reading 700 KB at boot.
	struct src fs = { buf, size, 0, 0 };
	if (!aprs_map_open_flash(&fs, src_get, size, 1, &m)) { printf("FAIL flash source open\n"); return 1; }
	if (aprs_map_open_flash(&fs, src_get, size, 0, &m)) { printf("FAIL unchecked flash open\n"); return 1; }
	segs = 0; bad = 0;
	for (int k = 0; k < m.nlev; k++) if (aprs_map_walk(&m, k, seg, 0) != 1) { printf("FAIL flash source walk\n"); return 1; }
	if (segs != 2 || bad || fs.oob || fs.highest > size) { printf("FAIL flash source bounds\n"); return 1; }
	if (!aprs_map_check(&fs, src_get, size)) { printf("FAIL check good image\n"); return 1; }
	memcpy(work, buf, size);
	work[size - 1] ^= 1;
	struct src badfs = { work, size, 0, 0 };
	if (aprs_map_check(&badfs, src_get, size)) { printf("FAIL check damaged image\n"); return 1; }

	// H1: nx = ny = 0x8000 once wrapped the 32-bit index-size check. 64-bit math must refuse it.
	memcpy(work, buf, size);
	put16(work + 64 + 4, 0x8000); put16(work + 64 + 6, 0x8000); fix_crc(work, size);
	if (aprs_map_open(work, size, &m)) { printf("FAIL H1 huge grid accepted\n"); return 1; }

	// H2: a line claiming 255 points in a short cell must stop, never read past the cell or file.
	memcpy(work, buf, size);
	work[APRS_MAP_HEADER + 8 + 8 * 8 * 4 + 4 + 1] = 255;	// level 0's line count byte, after both indexes
	fix_crc(work, size);
	if (!aprs_map_open(work, size, &m)) { printf("FAIL H2 open refused\n"); return 1; }
	segs = 0;
	if (aprs_map_walk(&m, 0, seg, 0) != 0) { printf("FAIL H2 malformed cell not reported\n"); return 1; }

	// M1: a shift above 15 is refused (1u << 32 would be undefined).
	memcpy(work, buf, size);
	work[64 + 2] = 16; fix_crc(work, size);
	if (aprs_map_open(work, size, &m)) { printf("FAIL M1 shift 16 accepted\n"); return 1; }

	// M5: a version other than 1 is refused.
	memcpy(work, buf, size);
	work[4] = 2; fix_crc(work, size);
	if (aprs_map_open(work, size, &m)) { printf("FAIL M5 version 2 accepted\n"); return 1; }

	// M2/H1 resume: every per-call budget must join into exactly the full walk, mid-line included.
	if (!aprs_map_open(buf, size, &m)) { printf("FAIL reopen\n"); return 1; }
	if (check_resume(&m, 0, "fixture level 0")) return 1;
	if (check_resume(&m, 1, "fixture level 1")) return 1;
	// M2: an empty cell still costs budget; with a budget of 1 one pass visits one cell.
	{
		uint32_t nv = 0xFFFFFFFFu, no = 0, ns = 0, vc = 0;
		for (;;) {
			int r = aprs_map_walk_view(&m, 1, 0, 0, m.width, m.height, 1, &nv, &no, &ns, view_cb, 0);
			if (r < 0) { printf("FAIL M2 bad view\n"); return 1; }
			vc++;
			if (vc > 200) { printf("FAIL M2 did not finish\n"); return 1; }
			if (r == 0) break;
		}
		// One pass per cell plus one per segment: the budget bounds both.
		if (vc != 8 * 8 + 1) { printf("FAIL M2: %u passes for 64 cells and 1 segment\n", vc); return 1; }
	}
	for (uint32_t seed = 0; seed < 200; seed++) {
		static struct rcell rc[16]; int nc; uint16_t cs, nx, ny;
		uint32_t rs = make_random_map(work, seed, rc, &nc, &cs, &nx, &ny);
		if (!aprs_map_open(work, rs, &m)) { printf("FAIL random %u open\n", seed); return 1; }
		char nm[32]; snprintf(nm, sizeof nm, "random %u", seed);
		if (check_resume(&m, 0, nm)) return 1;
		// Only the cells of the rectangle are visited: one cell's own runs come back.
		for (int c = 0; c < nc && c < 8; c++) {
			int cx = c % nx, cy = c / nx;
			nview = 0;
			uint32_t nv = 0xFFFFFFFFu, no = 0, ns = 0;
				int64_t x0 = (int64_t)cx * cs, y0 = (int64_t)cy * cs;
			aprs_map_walk_view(&m, 0, x0, y0, x0 + cs - 1, y0 + cs - 1, 1000000, &nv, &no, &ns, view_cb, 0);
			if (nview != rc[c].segs) { printf("FAIL cell %u of %u: %d segments, want %d\n", seed, c, nview, rc[c].segs); return 1; }
		}
	}
	// A road run that starts in a neighbour cell is still present in its own cell.
	uint32_t csz = make_crossing(work);
	if (!aprs_map_open(work, csz, &m)) { printf("FAIL crossing open\n"); return 1; }
	nview = 0;
	uint32_t nv = 0xFFFFFFFFu, no = 0, ns = 0;
	aprs_map_walk_view(&m, 0, 1000, 0, 1999, 999, 100, &nv, &no, &ns, view_cb, 0);
	if (nview != 1 || rec_view[0].x0 != 1000 || rec_view[0].y0 != 500 || rec_view[0].x1 != 1999 || rec_view[0].y1 != 500) {
		printf("FAIL crossing run in the right cell\n"); return 1;
	}

	// N1: the load timeout is 10 s in ticks, and unsigned subtraction survives the tick wrap.
	if (APRS_MAP_TIMEOUT_TICKS != 10000u * APRS_MAP_TICK_MS || APRS_MAP_TIMEOUT_TICKS == 0) { printf("FAIL N1 timeout constant\n"); return 1; }
	if (aprs_map_timed_out(APRS_MAP_TIMEOUT_TICKS + 1u, 0) == 0) { printf("FAIL N1 10 s not timed out\n"); return 1; }
	if (aprs_map_timed_out(9000u * APRS_MAP_TICK_MS, 0) != 0) { printf("FAIL N1 9 s timed out\n"); return 1; }
	if (aprs_map_timed_out(11000u * APRS_MAP_TICK_MS, 0) == 0) { printf("FAIL N1 11 s not timed out\n"); return 1; }
	if (aprs_map_timed_out((uint32_t)(0xFFFFFFF0u + 9000u * APRS_MAP_TICK_MS), 0xFFFFFFF0u) != 0) { printf("FAIL N1 wrap timed out\n"); return 1; }

	buf[size - 1] ^= 1;
	if (aprs_map_open(buf, size, &m)) { printf("FAIL damaged image accepted\n"); return 1; }
	if (aprs_map_open(buf, 8, &m)) { printf("FAIL short image accepted\n"); return 1; }
	if (fuzz(base, size, work)) return 1;
	printf("all passed\n");
	return 0;
}
