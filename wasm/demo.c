// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 in the browser: made-up traffic for demos and the feature video (calls, texts, P25, APRS, WIRES-X).
// Only in the web build; nothing here is in the radio's firmware.
#include <string.h>
#include "../src/ui.h"
#include "../src/dmr.h"
#include "../src/p25.h"
#include "../src/ysf.h"
#include "../src/aprs.h"
#include "../src/wxtext.h"
#include "../src/settings.h"
static char sbuf[64];
static char *bar_of(char *s) { for (; *s; s++) if (*s == '|') return s; return 0; }
__attribute__((export_name("sbuf"))) char *web_sbuf(void) { return sbuf; }	// strings from JavaScript land here first
static void cpy(char *d, int n) { strncpy(d, sbuf, (unsigned)n - 1); d[n - 1] = 0; }
__attribute__((export_name("demo_dmr"))) void demo_dmr(unsigned src, unsigned dst, int group, int active)
{ dmr_call.src = src; dmr_call.dst = dst; dmr_call.group = (uint8_t)group; dmr_call.active = (uint8_t)active; cpy(dmr_call.alias, sizeof dmr_call.alias); dmr_call.seq++; }
__attribute__((export_name("demo_sig"))) void demo_sig(int k, unsigned src) { void sim_sig(char); sim_sig((char)k); if (src) dmr_sig.src = src; }
__attribute__((export_name("demo_dmrtext"))) void demo_dmrtext(unsigned src, int mine)
{ if (dmr_nmsg >= DMR_NMSG) { memmove(dmr_msgs, dmr_msgs + 1, sizeof dmr_msgs[0] * (DMR_NMSG - 1)); dmr_nmsg--; }
  dmr_msg_t *m = &dmr_msgs[dmr_nmsg++]; memset(m, 0, sizeof *m); m->src = src; m->mine = (uint8_t)mine; m->group = 1; cpy(m->text, sizeof m->text); dmr_msg_seq++; }
__attribute__((export_name("demo_wxtext"))) void demo_wxtext(int from, int st)
{ if (wxt.n >= WXT_LOG) { memmove(wxt.log, wxt.log + 1, sizeof wxt.log[0] * (WXT_LOG - 1)); wxt.n--; }
  wx_msg_t *m = &wxt.log[wxt.n++]; memset(m, 0, sizeof *m); cpy(m->t, sizeof m->t); m->from = (uint8_t)from; m->st = (uint8_t)st; wxt.seq++; }
__attribute__((export_name("demo_p25"))) void demo_p25(int nac, int tg, unsigned src, int active)
{ p25.nac = (uint16_t)nac; p25.tg = (uint16_t)tg; p25.src = src; p25.group = 1; p25.active = (uint8_t)active; p25.alg = 0x80; p25.es_ok = 0;
  if (active) { p25.lc_ok++; p25.ldus += 9; p25.frames += 18; p25.voice += 81; } }
__attribute__((export_name("demo_p25site"))) void demo_p25site(int sysid, int site) { p25t.seen = 1; p25t.sysid = (uint16_t)sysid; p25t.site = (uint8_t)site; p25t.rfss = 1; p25t.wacn = 0xBEE00; }
__attribute__((export_name("demo_aprs"))) void demo_aprs(int lat, int lon, int h, int m)
{ if (nstations >= NSTATIONS) return; station_t *s = &stations[nstations++]; memset(s, 0, sizeof *s);
  char *bar = bar_of(sbuf); if (bar) { *bar = 0; strncpy(s->text, bar + 1, sizeof s->text - 1); } strncpy(s->call, sbuf, sizeof s->call - 1);
  s->lat_e5 = lat; s->lon_e5 = lon; s->hour = (uint8_t)h; s->minute = (uint8_t)m; s->count = 1; }
__attribute__((export_name("demo_wx"))) void demo_wx(int cmd, int status, unsigned node, unsigned room)
{ ysf.wx_cmd = (uint8_t)cmd; ysf.wx_status = (uint8_t)status; ysf.wx_node_id = node; ysf.wx_room = room;
  char *bar = bar_of(sbuf); if (bar) { *bar = 0; strncpy(ysf.wx_name, bar + 1, sizeof ysf.wx_name - 1); } strncpy(ysf.wx_node, sbuf, sizeof ysf.wx_node - 1); ysf.wx_seq++; }
__attribute__((export_name("demo_id"))) void demo_id(unsigned id) { saved.dmr_id = id; ui_redraw(); }
// a few made-up callsigns for the ID database (the PC page loads RadioID's list on a real radio)
#include "../src/flash.h"
#include "../src/iddb.h"
#define DREC 24
static uint8_t idrec[16][DREC]; static int nid;
__attribute__((export_name("demo_iddb"))) void demo_iddb(unsigned id)	// sbuf: "CALL|Name"; add in rising ID order
{ if (nid >= 16) return; uint8_t *r = idrec[nid++]; memset(r, 0, DREC); r[0] = (uint8_t)id; r[1] = (uint8_t)(id >> 8); r[2] = (uint8_t)(id >> 16);
  char *bar = bar_of(sbuf); if (bar) { *bar = 0; strncpy((char *)r + 10, bar + 1, 13); } strncpy((char *)r + 3, sbuf, 7); iddb_reset(); }
int demo_flash(uint32_t addr, void *buf, uint32_t len)
{
	if (!nid || addr < FLASH_IDDB || addr >= FLASH_IDDB + 4096u + 16u * DREC) return 0;
	memset(buf, 0xFF, len);
	if (addr == FLASH_IDDB && len >= 12) { uint8_t *h = buf; memcpy(h, "WXID", 4); h[4] = (uint8_t)nid; h[5] = h[6] = h[7] = 0; h[8] = DREC; h[9] = h[10] = h[11] = 0; return 1; }
	uint32_t o = addr - FLASH_IDDB - 4096u;
	if (addr >= FLASH_IDDB + 4096u && o % DREC == 0 && o / DREC < (uint32_t)nid) memcpy(buf, idrec[o / DREC], len < DREC ? len : DREC);
	return 1;
}
__attribute__((export_name("demo_codec"))) void demo_codec(int on) { extern int sim_codec; sim_codec = on; }
__attribute__((export_name("demo_call"))) void demo_call(void) { cpy(saved.call, sizeof saved.call); ui_redraw(); }	// sbuf: the callsign
