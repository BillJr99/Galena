// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 1.7: the receive half of each digital mode's own channel settings, in the bytes chans.h lists
// (chan_t keeps them raw: xt = record bytes 22-25, xb = 35-39, x28 = byte 28 bits 5-7; x28 bit 2 = "set").
// Every reader checks the value is in range and takes anything else as the radio's setting, so a damaged or
// foreign byte never becomes a NAC or RAN.
//
// Galena adds settings_mode (radio.h): the mode the settings belong to. A marked record is read only while it is
// still that mode, so changing a channel's mode cannot read one mode's bytes as another's. mark() sets it when a
// setter writes a field and chm_reset() clears it on a mode change.
#include "chmode.h"

static const char B40[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-/.";
uint64_t b40_enc(const char *s, int max)
{
	int n = 0; while (s && s[n] && n <= max) n++;
	while (n && s[n - 1] == ' ') n--;
	if (!n || n > max) return 0;
	uint64_t v = 0;
	for (int i = n - 1; i >= 0; i--) {
		char ch = s[i]; if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
		int k = 0; while (k < 40 && B40[k] != ch) k++;
		if (k == 40) return 0;
		v = v * 40u + (uint64_t)k;
	}
	return v;
}
int b40_dec(uint64_t v, char *s, int max)
{
	int n = 0;
	while (v && n < max) { s[n++] = B40[v % 40u]; v /= 40u; }
	while (n && s[n - 1] == ' ') n--;
	s[n] = 0;
	return n;
}

static uint32_t g24(const uint8_t *b) { return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16; }
static void p24(uint8_t *b, uint32_t v) { b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); b[2] = (uint8_t)(v >> 16); }
static uint32_t g16(const uint8_t *b) { return (uint32_t)b[0] | (uint32_t)b[1] << 8; }
static void p16(uint8_t *b, uint32_t v) { b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); }
static int on(const chan_t *c) { return (c->x28 & 4) != 0 && c->settings_mode == c->digital; }
// Start a new settings block before writing the first field of a different mode.
static void mark(chan_t *c)
{
	if (c->settings_mode != c->digital) chm_reset(c);
	c->x28 |= 4;
	c->settings_mode = c->digital;
}

int chm_any(const chan_t *c)
{
	if (!on(c)) return 0;
	for (int i = 0; i < 4; i++) if (c->xt[i]) return 1;
	for (int i = 0; i < 5; i++) if (c->xb[i]) return 1;
	return (c->x28 & 3) != 0;
}
void chm_reset(chan_t *c)
{
	for (int i = 0; i < 4; i++) c->xt[i] = 0;
	for (int i = 0; i < 5; i++) c->xb[i] = 0;
	c->x28 = 0;
	c->settings_mode = 0;
}
int chm_has_tg(int m) { return m == CHM_DMR || m == CHM_P25 || m == CHM_NXDN || m == CHM_NXDN96 || m == CHM_DPMR; }
int chm_has_rxg(int m) { return chm_has_tg(m); }

// ---- P25 ----
static int nac_of(uint32_t v) { return (v & 0x8000) && !(v & 0x7000) ? (int)(v & 0xFFF) : -1; }
int chm_nac_rx(const chan_t *c) { return on(c) && c->digital == CHM_P25 ? nac_of(g16(c->xt)) : -1; }
// TX is its own copy in xt[2..3]. Until a caller reads it the encoder sends the RX NAC, so an unset
// TX field reads back as the RX one (WaveX 1.7 keeps the same meaning for "the radio's").
int chm_nac_tx(const chan_t *c)
{
	if (!on(c) || c->digital != CHM_P25) return -1;
	int t = nac_of(g16(c->xt + 2));
	return t >= 0 ? t : chm_nac_rx(c);
}
int chm_nac_tx_has(const chan_t *c)
{
	if (!on(c) || c->digital != CHM_P25) return 0;
	return nac_of(g16(c->xt + 2)) >= 0;
}
void chm_set_nac_rx(chan_t *c, int nac) { mark(c); p16(c->xt, nac < 0 || nac > 0xFFF ? 0 : 0x8000u | (uint32_t)nac); }
void chm_set_nac_tx(chan_t *c, int nac) { mark(c); p16(c->xt + 2, nac < 0 || nac > 0xFFF ? 0 : 0x8000u | (uint32_t)nac); }

// ---- NXDN ----
static int nxdn(const chan_t *c) { return on(c) && (c->digital == CHM_NXDN || c->digital == CHM_NXDN96); }
int chm_ran_rx(const chan_t *c) { return nxdn(c) && c->xt[0] >= 1 && c->xt[0] <= 64 ? c->xt[0] - 1 : -1; }
// TX is its own copy in xt[1]; unset reads back as the RX RAN, as above.
int chm_ran_tx(const chan_t *c)
{
	if (!nxdn(c)) return -1;
	if (c->xt[1] >= 1 && c->xt[1] <= 64) return c->xt[1] - 1;
	return chm_ran_rx(c);
}
int chm_ran_tx_has(const chan_t *c) { return nxdn(c) && c->xt[1] >= 1 && c->xt[1] <= 64; }
void chm_set_ran_rx(chan_t *c, int ran) { mark(c); c->xt[0] = (uint8_t)(ran < 0 || ran > 63 ? 0 : ran + 1); }
void chm_set_ran_tx(chan_t *c, int ran) { mark(c); c->xt[1] = (uint8_t)(ran < 0 || ran > 63 ? 0 : ran + 1); }

// The value the transmitter sends from this channel: an explicit TX field wins, even the wildcard (NAC F7E /
// RAN 0); with the TX field unset the channel's own receive value goes out, except a receive Any, which falls
// back to [setting] so the wildcard is never sent by accident. [c] 0 is the VFO, and an unmarked record has
// no field of its own, so both send [setting]. The values are what p25tx / nxdntx put on the air.
int chm_nac_send(const chan_t *c, int setting)
{
	if (!c) return setting;
	if (chm_nac_tx_has(c)) return chm_nac_tx(c);
	int rx = chm_nac_rx(c);
	return (rx >= 0 && rx < 0xF7E) ? rx : setting;	// never F7E / F7F (Any)
}
int chm_ran_send(const chan_t *c, int setting)
{
	if (!c) return setting;
	if (chm_ran_tx_has(c)) return chm_ran_tx(c);
	int rx = chm_ran_rx(c);
	return rx > 0 ? rx : setting;			// never RAN 0 (Any)
}

// ---- dPMR ----
int chm_dpmr_cc(const chan_t *c) { return on(c) && c->digital == CHM_DPMR && c->xt[0] >= 1 && c->xt[0] <= 64 ? c->xt[0] - 1 : -1; }
void chm_set_dpmr_cc(chan_t *c, int cc) { mark(c); c->xt[0] = (uint8_t)(cc < 0 || cc > 63 ? 0 : cc + 1); }
// 1.7: the common ID (chmode.h). An ID as kept -> its digits K1..K7 (10 for a '*'); how many '*' end it (-1: none kept)
static int dpk(uint32_t id, uint8_t k[7])
{
	static const uint32_t base[7] = { 0, 10000000u, 11000000u, 11100000u, 11110000u, 0, 11111000u };
	int st = id == DPMR_ALL ? 7 : id < 10000000u ? 0 : id < 11000000u ? 1 : id < 11100000u ? 2 : id < 11110000u ? 3 :
		id < 11111000u ? 4 : id < 11111010u ? 6 : -1;
	if (st < 0) return -1;
	uint32_t n = st == 7 ? 0 : id - base[st];
	for (int i = 6; i >= 0; i--) if (i >= 7 - st) k[i] = 10; else { k[i] = (uint8_t)(n % 10u); n /= 10u; }
	return st;
}
uint32_t dpmr_id_air(uint32_t id)
{
	static const uint32_t w[7] = { 1464100u, 146410u, 14641u, 1331u, 121u, 11u, 1u };
	if (id & DPMR_RAW) return id & 0xFFFFFFu;	// (as it was received)
	uint8_t k[7]; int st = dpk(id, k);
	if (st < 0) return 0;
	if (st == 7) return 0xF833A6u;			// ALLTALK10
	if (st == 6) return 0xF8339Cu + k[0];		// ALLTALKn
	uint32_t a = 0;
	for (int i = 0; i < 7; i++) a += k[i] * w[i];
	return a;
}
uint32_t dpmr_id_of_air(uint32_t a)
{
	static const uint32_t base[5] = { 0, 10000000u, 11000000u, 11100000u, 11110000u };
	a &= 0xFFFFFFu;
	if (a >= 0xF8339Cu && a <= 0xF833A5u) return 11111000u + (a - 0xF8339Cu);
	if (a == 0xF833A6u) return DPMR_ALL;
	if (a > 0xDF6767u) return DPMR_RAW | a;		// (999****: the plan's last)
	uint32_t n = a / 14641u, r = a % 14641u;	// K1-K3 decimal, K4-K7 base 11
	uint8_t k[7] = { (uint8_t)(n / 100u), (uint8_t)(n / 10u % 10u), (uint8_t)(n % 10u),
		(uint8_t)(r / 1331u), (uint8_t)(r / 121u % 11u), (uint8_t)(r / 11u % 11u), (uint8_t)(r % 11u) };
	int st = 0;
	while (st < 4 && k[6 - st] == 10) st++;
	uint32_t v = 0;
	for (int i = 0; i < 7 - st; i++) { if (k[i] == 10) return DPMR_RAW | a; v = v * 10u + k[i]; }	// ('*' between digits)
	return base[st] + v;
}
int dpmr_id_text(uint32_t id, char s[8])
{
	uint8_t k[7];
	s[0] = 0;
	if (dpk(id, k) < 0) return 0;
	for (int i = 0; i < 7; i++) s[i] = k[i] == 10 ? '*' : (char)('0' + k[i]);
	s[7] = 0;
	return 1;
}
static char *dcat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
char *dpmr_id_put(char *p, uint32_t id)
{
	char s[8];
	if (id == DPMR_ALL) return dcat(p, "All call");
	if (id & DPMR_RAW) {
		static const char hx[] = "0123456789ABCDEF";
		p = dcat(p, "ID ");
		for (int i = 20; i >= 0; i -= 4) *p++ = hx[(id >> i) & 15];
		*p = 0; return p;
	}
	return dcat(p, dpmr_id_text(id, s) ? s : "?");
}
uint32_t dpmr_id_parse(const char *s)
{
	static const uint32_t base[7] = { 0, 10000000u, 11000000u, 11100000u, 11110000u, 0, 11111000u };
	uint32_t v = 0; int nd = 0;
	while (s[nd] >= '0' && s[nd] <= '9') { if (nd == 7) return 0xFFFFFFFFu; v = v * 10u + (uint32_t)(s[nd] - '0'); nd++; }
	if (!s[nd]) return v;
	if (s[nd] != '*') return 0xFFFFFFFFu;
	for (int i = nd; s[i]; i++) if (s[i] != '*') return 0xFFFFFFFFu;
	if (!nd) return DPMR_ALL;			// "*": every radio
	if (nd == 2 || nd == 7) return 0xFFFFFFFFu;	// ('*' only in the last four places, or "n******")
	return base[7 - nd] + v;
}
int dpmr_id_hits(uint32_t to, uint32_t me)
{
	uint8_t kt[7], km[7];
	if (to == (DPMR_RAW | 0xFFFDF0u)) return 1;	// ALLI: every ID (table 13.4)
	int st = dpk(to, kt);
	if (st < 0 || dpk(me, km) != 0) return 0;
	for (int i = 0; i < 7; i++) if (kt[i] != 10 && kt[i] != km[i]) return 0;
	return 1;
}

// ---- the radio's own ID, selective ----
static int has_id(int m) { return m == CHM_DMR || m == CHM_P25 || m == CHM_NXDN || m == CHM_NXDN96 || m == CHM_DPMR; }
uint32_t chm_own_id(const chan_t *c)
{
	if (!on(c) || !has_id(c->digital)) return 0;
	if (c->digital == CHM_NXDN || c->digital == CHM_NXDN96) { uint32_t v = g16(c->xb); return v <= 65519 ? v : 0; }
	return g24(c->xb);
}
void chm_set_own_id(chan_t *c, uint32_t id)
{
	mark(c);
	if (c->digital == CHM_NXDN || c->digital == CHM_NXDN96) { if (id > 65519) id = 0; p16(c->xb, id); c->xb[2] = 0; }
	else p24(c->xb, id > 0xFFFFFF ? 0 : id);
}
static int has_sel(int m) { return m == CHM_P25 || m == CHM_NXDN || m == CHM_NXDN96 || m == CHM_DPMR; }
int chm_selective(const chan_t *c) { return on(c) && has_sel(c->digital) && (c->xb[3] & 1); }
void chm_set_selective(chan_t *c, int s) { mark(c); c->xb[3] = (uint8_t)((c->xb[3] & ~1u) | (s ? 1 : 0)); }

// ---- YSF ----
// TX DG-ID is the talk group field, as 1.6 kept it: 1-99 that one, 100 shown as 00. It has no "set" bit,
// so an old record keeps its talk group (radio.c's ch_dgid reads 1-99 with no mark check); only tg 0 or over
// 100 reads as the radio's setting.
int chm_dgid_tx(const chan_t *c)
{
	if (c->digital != CHM_YSF || !c->tg || c->tg > 100) return -1;
	// A pre-1.7 record has no per-channel DG-ID of its own. Its talk group 100 used to fall through to Reflectors or
	// as-heard; only a 1.7 settings block (mark set, same mode) turns 100 into the sent 00.
	if (!on(c) && c->tg == 100) return -1;
	return c->tg == 100 ? 0 : (int)c->tg;
}
void chm_set_dgid_tx(chan_t *c, int d) { mark(c); c->tg = (uint8_t)(d < 0 || d > 99 ? 0 : d == 0 ? 100 : d); }
int chm_dgid_rx(const chan_t *c) { return on(c) && c->digital == CHM_YSF && c->xt[0] <= 99 ? c->xt[0] : 0; }
void chm_set_dgid_rx(chan_t *c, int d) { mark(c); c->xt[0] = (uint8_t)(d < 1 || d > 99 ? 0 : d); }
// the WIRES-X room, in xb[0..2]; 0 none. Out of range reads as none rather than a cut number.
uint32_t chm_room(const chan_t *c)
{
	uint32_t r = on(c) && c->digital == CHM_YSF ? g24(c->xb) : 0;
	return r <= 99999 ? r : 0;
}
void chm_set_room(chan_t *c, uint32_t room) { mark(c); p24(c->xb, room > 99999 ? 0 : room); }
// the voice sent, xt[1]: 0 unset (the radio's), 1 DN, 2 VW. Anything else reads as the radio's.
int chm_ysf_vw(const chan_t *c)
{
	if (!on(c) || c->digital != CHM_YSF) return -1;
	return c->xt[1] >= 1 && c->xt[1] <= 2 ? c->xt[1] - 1 : -1;
}
void chm_ysf_vw_set(chan_t *c, int vw) { mark(c); c->xt[1] = (uint8_t)(vw < 0 || vw > 1 ? 0 : vw + 1); }

// ---- M17 ----
static int m17(const chan_t *c) { return on(c) && c->digital == CHM_M17; }
int chm_can(const chan_t *c) { int v = c->xt[0] & 31; return m17(c) && v >= 1 && v <= 16 ? v - 1 : -1; }
void chm_set_can(chan_t *c, int can) { mark(c); c->xt[0] = (uint8_t)((c->xt[0] & 0x80) | (can < 0 || can > 15 ? 0 : can + 1)); }
int chm_can_only(const chan_t *c) { return m17(c) && (c->xt[0] & 0x80) && chm_can(c) >= 0; }
void chm_set_can_only(chan_t *c, int o) { mark(c); c->xt[0] = (uint8_t)((c->xt[0] & 0x7F) | (o ? 0x80 : 0)); }
int chm_m17_to(const chan_t *c) { return m17(c) && c->xt[1] <= M17TO_ECHO ? c->xt[1] : M17TO_RADIO; }
void chm_set_m17_to(chan_t *c, int to) { mark(c); c->xt[1] = (uint8_t)(to < 0 || to > M17TO_ECHO ? 0 : to); }
int chm_m17_refl(const chan_t *c, char name[8], char *module)
{
	name[0] = 0; if (module) *module = 0;
	if (!m17(c)) return 0;
	uint64_t v = (uint64_t)g16(c->xt + 2) | (uint64_t)g24(c->xb) << 16;
	if (!v || !b40_dec(v, name, 7)) { name[0] = 0; return 0; }
	if (module) *module = c->xb[3] >= 'A' && c->xb[3] <= 'Z' ? (char)c->xb[3] : 0;
	return 1;
}
int chm_set_m17_refl(chan_t *c, const char *name, char module)
{
	uint64_t v = name && name[0] ? b40_enc(name, 7) : 0;
	if (name && name[0] && !v) return 0;
	mark(c);
	p16(c->xt + 2, (uint32_t)v); p24(c->xb, (uint32_t)(v >> 16));
	if (module >= 'a' && module <= 'z') module = (char)(module - 32);
	c->xb[3] = (uint8_t)(v && module >= 'A' && module <= 'Z' ? module : 0);
	return 1;
}

// ---- D-STAR ----
static int ds(const chan_t *c) { return on(c) && c->digital == CHM_DSTAR; }
int chm_ds_route(const chan_t *c) { int r = c->xb[0] & 31; return ds(c) && ((r >= 1 && r <= 26) || r == DS_DIRECT) ? r : 0; }
void chm_set_ds_route(chan_t *c, int r) { mark(c); c->xb[0] = (uint8_t)((c->xb[0] & 0xE0) | ((r >= 1 && r <= 26) || r == DS_DIRECT ? r : 0)); }
int chm_ds_rpt(const chan_t *c, char call[8])
{
	call[0] = 0;
	if (!ds(c)) return 0;
	uint64_t v = (uint64_t)g16(c->xt) | (uint64_t)g16(c->xt + 2) << 16 | (uint64_t)c->xb[4] << 32;
	return v && b40_dec(v, call, 7) ? 1 : (call[0] = 0, 0);
}
int chm_set_ds_rpt(chan_t *c, const char *call)
{
	uint64_t v = call && call[0] ? b40_enc(call, 7) : 0;
	if (call && call[0] && !v) return 0;
	mark(c);
	p16(c->xt, (uint32_t)v); p16(c->xt + 2, (uint32_t)(v >> 16)); c->xb[4] = (uint8_t)(v >> 32);
	return 1;
}
int chm_ds_ur(const chan_t *c) { int u = (c->xb[0] >> 5) & 3; return ds(c) && u <= DSUR_ECHO ? u : DSUR_RADIO; }
void chm_set_ds_ur(chan_t *c, int ur) { mark(c); c->xb[0] = (uint8_t)((c->xb[0] & 0x9F) | ((ur < 0 || ur > DSUR_ECHO ? 0 : ur) << 5)); }
uint32_t chm_ds_refl(const chan_t *c)
{
	if (!ds(c)) return 0;
	uint32_t v = g16(c->xb + 1) | (uint32_t)(c->x28 & 1) << 16;
	int n = DSREFL_NUM(v), k = DSREFL_KIND(v), m = DSREFL_MOD(v);
	return n >= 1 && n <= 999 && k >= DSR_REF && m >= 1 && m <= 26 ? v : 0;
}
void chm_set_ds_refl(chan_t *c, uint32_t v)
{
	int n = DSREFL_NUM(v), k = DSREFL_KIND(v), m = DSREFL_MOD(v);
	if (!(n >= 1 && n <= 999 && k >= DSR_REF && m >= 1 && m <= 26)) v = 0;
	mark(c);
	p16(c->xb + 1, v & 0xFFFF); c->x28 = (uint8_t)((c->x28 & ~1u) | ((v >> 16) & 1));
}
