#include "../src/dvmem.h"
#include "../src/board.h"
#include <stdlib.h>
// WaveX DM-32 simulator: stand-ins for the radio chips and the data flash, with a few fake signals.
#include <stdint.h>
#include <string.h>
#include "../src/rf.h"
#include "../src/flash.h"
#include "../src/settings.h"
#include "../src/ui.h"
#include "../src/digivoice.h"
#include "../src/codec_module.h"

// A flash range test that cannot overflow: `a + n` wrapped in the old checks and let a
// wild address through. `n <= end - a` needs no 64-bit arithmetic.
static int sim_range_hit(uint32_t a, uint32_t n, uint32_t base, uint32_t end)
{
	return a >= base && a <= end && n <= end - a;
}

rf_status_t rf = { 'A', 0, 0, 0, 55, 0, -128, 0, 0, 0, 0 };
static uint32_t at;
uint32_t sim_quick_tune_keyed;	// tests: rf_quick_tune while keyed would retune away the carrier mid-transmission
uint32_t sim_phy_while_tx;		// tests: phy_tx_begin while already keyed, a second transmitter on the air
int sim_phy_fail;			// tests: the next phy_tx_begin fails, as when the TX synthesizer never locks
static struct { uint32_t f; int d; } st[12] = { {146520000,-70},{162550000,-85},{162400000,-104},{446000000,-95},{146640000,-100} };
static unsigned nst = 5;
void sim_stations(int n) { nst = n < 0 ? 0 : n > 12 ? 12 : (unsigned)n; }		// the web emulator's "Signals on the air"
void sim_station(int i, uint32_t hz, int dbm) { if (i >= 0 && i < 12) { st[i].f = hz; st[i].d = dbm; } }
static int fake(uint32_t hz)	// signals: by default 146.52 strong, 162.55 (NOAA 1) medium, 162.40 weak, 446.000
{
	int best = -128;
	for (unsigned i = 0; i < nst; i++) {
		int32_t off = (int32_t)(hz - st[i].f); if (off < 0) off = -off;
		int d = st[i].d - off / 1000;	// 1 dB per kHz off
		if (d > best) best = d;
	}
	return best;
}
void rf_init(void) {}
static uint16_t sim_rtone;	// the tone or code listened for: the made-up stations send none, so it keeps the squelch shut
int sim_tunes;			// tests: how many times the receiver was retuned
void rf_tune(uint32_t hz, int wide, uint16_t t) { at = hz; rf.hz = hz; rf.am = hz >= 108000000 && hz < 136000000; sim_rtone = t; sim_tunes++; }
void rf_scan_tune(uint32_t hz) { rf_tune(hz, 1, 0); }
void rf_poll(int sq)
{
	rf.unsure = 0;
	int monitor = sq < 0; if (monitor) sq = 0;
	rf.dbm = (int16_t)fake(at); rf.noise = (uint8_t)(rf.dbm > -100 ? 10 : 55);
	int want = sq == 0 || rf.noise < 39 - 3 * (sq - 1);
	rf.carrier = (uint8_t)want; rf.open = (uint8_t)(want && (!sim_rtone || rf.am || monitor));
	rf.rssi_raw = (uint16_t)((rf.dbm + 160) * 2);
}
void rf_mute(int m) {}
void rf_peek_mute(int on) { (void)on; }	// 1.7 (#168): the sim does not model the speaker
int rf_level(void) { return fake(at); }
void rf_dcs_probe(uint16_t code) { (void)code; }		// the sim has no chip decoder; the host tests cover it
int rf_dcs_probe_read(void) { return 0; }
void rf_sub_scan(int on) { (void)on; }
int rf_sub_scan_read(uint16_t *v) { (void)v; return 0; }
uint32_t sim_tuned_hz(void) { return at; }
void rf_quick_tune(uint32_t hz) { at = hz; if (rf_transmitting()) sim_quick_tune_keyed++; }
uint16_t rf_reg(uint8_t r) { return 0; }
int bcast_probe(void) { return 0x5804; }
int bcast_on(uint32_t khz) { return 1; }
void bcast_off(void) {}
void bcast_tune(uint32_t khz) {}
void bcast_af_tune(uint32_t khz) {}	// EA7JRS: an RDS AF tried (its name kept)
int bcast_rssi(void) { return 42; }
void bcast_seek(int up) {}
int bcast_seeking(void) { return 0; }	// EA7JRS: the sim models no seek running
void bcast_volume(int v) {}
const char *bcast_call(void) { return "WXFM"; } uint16_t bcast_pi(void) { return 0xB205; }
int bcast_rds(const char **ps, const char **rt) { *ps = "WXFM"; *rt = "Demo station"; return 0; }
void bcast_rds_counts(uint16_t *g, uint16_t *c) { *g = 120; *c = 118; }
int bcast_status(uint32_t *khz, int *rssi, int *stereo, int *done) { *rssi = 42; *stereo = 1; *done = 0; return 1; }
uint32_t flash_id(void) { return 0xEF4018; }
// the user's own backup stands in for the data flash (its codeplug)
int flash_read(uint32_t addr, void *buf, uint32_t len)
{
	static unsigned char *img; static long n = -1;
#ifdef WASM
	{ int demo_flash(uint32_t, void *, uint32_t); if (demo_flash(addr, buf, len)) return 1; }
#endif
	{ int sim_ch_hit(uint32_t, uint32_t); extern unsigned char *sim_ch_mem(void); if (sim_ch_hit(addr, len)) { memcpy(buf, sim_ch_mem() + (addr - 0xF80000u), len); return 1; } }
	{ int sim_ct_hit(uint32_t, uint32_t); if (sim_ct_hit(addr, len)) { int s = addr >= FLASH_CONTACTS2 ? 1 : 0; extern unsigned char *sim_ct_mem(int); memcpy(buf, sim_ct_mem(s) + (addr - (s ? FLASH_CONTACTS2 : FLASH_CONTACTS)), len); return 1; } }	// 1.7: the DMR contacts
	{ int sim_ssdv_read(uint32_t, void *, uint32_t); if (sim_ssdv_read(addr, buf, len)) return 1; }	// APRS+ (EA7JRS)
#ifndef WASM
	{	// EA7JRS: pictures and tests: a repeater list (SIM_RPT, a file as the website or tools/repeaters.html writes it)
		static unsigned char *rp; static long rn = -1;
		if (rn < 0) { rn = 0; extern void *sim_load(const char *, long *); if (getenv("SIM_RPT")) rp = sim_load(getenv("SIM_RPT"), &rn); }
		if (rp && sim_range_hit(addr, len, 0xFC0000u, 0xFF0000u)) {
			uint32_t o = addr - 0xFC0000u;
			for (uint32_t i = 0; i < len; i++) ((unsigned char *)buf)[i] = o + i < (uint32_t)rn ? rp[o + i] : 0xFF;
			return 1;
		}
	}
#endif
	if (n < 0) { n = 0; extern void *sim_load(const char *, long *); img = sim_load(
#ifndef WASM
		getenv("SIM_FLASH") ? getenv("SIM_FLASH") :
#endif
		"backups/dm32-backup-2026-12-06-quick.bin", &n); }
	if (!img || (uint64_t)addr + len > (uint64_t)n) { memset(buf, 0xFF, len); return 1; }
	memcpy(buf, img + addr, len);
	return 1;
}
void delay_ms(uint32_t ms) {}
// (K_NONE: no key held.) 1.5: tests: "scankey:n" makes the n-th call from then on, and the 19 after it, find OK held: a key
// pressed in the middle of something that reads the keys itself (an SSTV picture being sent), then let go
#include "../src/ui.h"
int sim_scan_from, sim_scan_n;
int keys_scan(void)
{
	if (!sim_scan_from) return K_NONE;
	if (++sim_scan_n >= sim_scan_from + 20) { sim_scan_from = 0; return K_NONE; }
	return sim_scan_n >= sim_scan_from ? K_OK : K_NONE;
}
#ifdef WASM
void *sim_load(const char *path, long *n) { (void)path; *n = 0; return 0; }	// the web emulator: no codeplug (WaveX's own channels only)
#else
#include <stdio.h>
#include <stdlib.h>
void *sim_load(const char *path, long *n)
{
	FILE *f = fopen(path, "rb"); if (!f) return 0;
	fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, 0, SEEK_SET);
	void *p = malloc((size_t)*n); if (fread(p, 1, (size_t)*n, f) != (size_t)*n) *n = 0; fclose(f); return p;
}
#endif
void rf_tune_tone(uint32_t hz, int wide, uint16_t t, uint16_t d) { rf_tune(hz, wide, (uint16_t)(t ? t : d)); }
static int sim_tx;
int tx_policy_ok(uint32_t hz, int digital);
extern int radio_tx_listen_only(void);
uint32_t sim_tx_on_n, sim_tx_off_n;	// tests: how many times the transmitter was keyed and released
int rf_tx_on(uint32_t hz, int wide, int power, int tone, uint16_t value, uint8_t tail) { (void)tail; if (!radio_tx_listen_only() && tx_policy_ok(hz, 0)) { sim_tx = 1; sim_tx_on_n++; return 1; } return 0; }
int tx_policy(void) { return 0; }
static int sim_ais_touch(uint32_t hz) { return (hz > 161975000u - 12500u && hz < 161975000u + 12500u) || (hz > 162025000u - 12500u && hz < 162025000u + 12500u); }
int tx_policy_ok(uint32_t hz, int digital) {
	if (sim_ais_touch(hz)) return 0;
	if (dvmem_owner == DV_TETRA) return 0;
	return (hz >= 144000000 && hz <= 148000000) || (hz >= 420000000 && hz <= 450000000); }	// as rf.c: the ham bands only
const char *rf_tx_why(uint32_t hz, int digital)	// (as rf.c, for the sim)
{
	if (sim_ais_touch(hz)) return "AIS channel: never transmitted";
	if (hz >= 406000000u && hz <= 406100000u) return "406.0-406.1 MHz: distress\nbeacons, never transmitted";
	if (!((hz >= 136000000u && hz <= 174000000u) || (hz >= 400000000u && hz <= 470000000u))) return hz < 136000000u ? "No transmitter below 136 MHz\nTX: 136-174, 400-470 MHz" : "No transmitter on this frequency\nTX: 136-174, 400-470 MHz";
	if (!tx_policy_ok(hz, digital)) {
		if (hz >= 156000000u && hz <= 162025000u) return "Marine VHF: receive only\nTX: 2 m and 70 cm";
		return "Not in this install's TX bands\nTX: 2 m and 70 cm";
	}
	return "TX synthesizer did not lock\nTry again (Radio check counts it)";
}
void rf_tx_off(void) { sim_tx = 0; sim_tx_off_n++; }
int rf_transmitting(void) { return sim_tx; }
uint16_t rf_tx_drive(void) { return 0; }
void c7_init(uint8_t c) {}
void c7_mic_gain(uint8_t db) {}
volatile uint16_t c7_mic_pk; int c7_mic_peak(void) { int v = c7_mic_pk; c7_mic_pk = 0; return v; }	// 1.5 (#76): SIM_MICPK sets it
void c7_mod_bias(uint8_t c, uint16_t m) {}
void c7_tx_tone(int t, uint16_t v) {}
void c7_fm_tx(int w) {}
void c7_fm_idle(void) {}
int c7_dcs_tail(void) { return 0; }
void c7_ctcss_tail(uint8_t t) { (void)t; }
int c7_ctcss_tail_run(int on) { (void)on; return 0; }
int rf_tx_tail(void) { return 0; }
void rf_sub_peek(void) {}
uint8_t cal_sub_level(int dcs) { return (uint8_t)(dcs ? 0x2A : 0x42); }
void c7_tone(uint32_t hz) {}
void c7_tone_freq(uint32_t hz) {}
// the channel area (1.1) is kept in memory, so editing channels works in the simulators
static unsigned char sim_ch[0x30000]; static int sim_ch_init;
unsigned char *sim_ch_mem(void) { return sim_ch; }
int sim_ch_hit(uint32_t a, uint32_t n)
{
	if (!sim_ch_init) {
		memset(sim_ch, 0xFF, sizeof sim_ch); sim_ch_init = 1;
#ifndef WASM
		if (getenv("SIM_CH")) {		// pictures and tests: a channel area (48 sectors, as the PC tools write it)
			long len = 0; void *p = sim_load(getenv("SIM_CH"), &len);
			if (p && len > 0) memcpy(sim_ch, p, (size_t)len < sizeof sim_ch ? (size_t)len : sizeof sim_ch);
		}
#endif
	}
	return sim_range_hit(a, n, 0xF80000u, 0xFB0000u);
}
// the DMR contacts (contacts.c) are kept in memory too, so the Contacts pages work in the simulators
static unsigned char sim_ct[2][4096]; static int sim_ct_init;
int sim_ct_hit(uint32_t a, uint32_t n)
{
	if (!sim_ct_init) { memset(sim_ct, 0xFF, sizeof sim_ct); sim_ct_init = 1; }
	int s = a >= FLASH_CONTACTS && a < FLASH_CONTACTS + 4096 ? 0 : a >= FLASH_CONTACTS2 && a < FLASH_CONTACTS2 + 4096 ? 1 : -1;
	return s >= 0 && n <= 4096 && a + n <= (s ? FLASH_CONTACTS2 : FLASH_CONTACTS) + 4096;
}
unsigned char *sim_ct_mem(int s) { return sim_ct[s]; }
int flash_save(uint32_t a, const void *b, uint32_t n)
{
	if (sim_ch_hit(a, n)) { memcpy(sim_ch + (a - 0xF80000u), b, n); return 1; }
	if (sim_ct_hit(a, n)) { int s = a >= FLASH_CONTACTS2 ? 1 : 0; memcpy(sim_ct[s] + (a - (s ? FLASH_CONTACTS2 : FLASH_CONTACTS)), b, n); }
	return 1;
}
int sim_route; void rf_decode(int on) { sim_route = on; }	// 1.5: tests ("route")
int sim_mic_adc = 90;	// 1.5: the mic level on ADC channel 1 (tests: "vox:<level>:<ms>"; about 90 when quiet)
int adc_poll(int ch) { return ch == 1 ? sim_mic_adc : -1; }
void c7_fm_rx(int w) {}
void c7_play(int on) {}
volatile uint32_t c7_tap_lost;
int c7_audio_half(int16_t *o) { return 0; }
uint32_t board_ticks(void) { return 0; }
uint32_t millis(void) { return 0; }	// 1.3.1 (ui_pc_note: the PC notes are drawn on the radio only)
// 1.7 (Eric, PR #157): the RTC stand-in. The tests set sim_rtc / sim_rtc_ok with the "rtc:" command;
// with no battery clock (sim_rtc_ok 0) board_rtc_read says so, as the driver does.
uint8_t sim_rtc[7]; int sim_rtc_ok;
uint16_t sim_rtc_day; uint8_t sim_rtc_h, sim_rtc_m, sim_rtc_s; int sim_rtc_write_n;
int board_rtc_read(uint8_t values[7]) { if (!sim_rtc_ok) return 0; memcpy(values, sim_rtc, 7); return 1; }
int board_rtc_write(uint16_t day, uint8_t hour, uint8_t minute, uint8_t second)
{
	sim_rtc_day = day; sim_rtc_h = hour; sim_rtc_m = minute; sim_rtc_s = second; sim_rtc_write_n++;
	sim_rtc[0] = second; sim_rtc[1] = minute; sim_rtc[2] = hour; sim_rtc[3] = (uint8_t)day; sim_rtc[4] = (uint8_t)(day >> 8);
	sim_rtc[5] = 2; sim_rtc[6] = 1; sim_rtc_ok = 1;
	return RTC_WRITE_UPDATED;
}
int sim_codec;
#ifdef VOICE_AMBE	// a build with the voice source: its own codec functions
int voice_ready = 1;
int codec_ready(void) { return sim_codec; }
const char *codec_status(void) { return "no codec (sim)"; }
int codec_selftest(void) { return 0; }
#else			// the published build's stand-ins, as the radio has them with no module
int voice_ready;
int codec_start(void) { return 0; }
int codec_ready(void) { return 0; }
int codec_selftest(void) { return 0; }
const char *codec_status(void) { return "no codec (sim)"; }
void codec_decode(const uint8_t bits[49], int16_t pcm[CODEC_FRAME]) { (void)bits; memset(pcm, 0, CODEC_FRAME * sizeof *pcm); }
void codec_encode(const int16_t pcm[CODEC_FRAME], uint8_t bits[49]) { (void)pcm; memset(bits, 0, 49); }
int ambe_decode(const uint8_t frame[9], uint8_t bits[49]) { (void)frame; memset(bits, 0, 49); return 0; }
int ambe_decode_e0(const uint8_t frame[9], uint8_t bits[49], int *e0) { *e0 = 0; return ambe_decode(frame, bits); }
void ambe_encode(const uint8_t bits[49], uint8_t frame[9]) { (void)bits; memset(frame, 0, 9); }
int conceal_ambe(conceal_t *c, uint8_t bits[49], int r, int e0) { (void)c; (void)bits; (void)r; (void)e0; return CONCEAL_MUTE; }
const char *codec_module_name(void) { return ""; }
const char *codec_module_status(void) { return "none"; }
void codec_module_remove(void) {}
#endif
#include "../src/dmr.h"
dmr_call_t dmr_call; dmr_stats_t dmr_stats;
// Tools > DMR check: with SIM_DMRCHK set, a made-up over (for pictures of the screen; the modem isn't simulated)
dmr_diag_t dmr_diag; dmr_cap_t dmr_cap; uint8_t dmr_cc_mode, dmr_bset; uint32_t dmr_rftx_n;
// (Tools > DMR check, key 9: the newer RF section's receive set-up; the modem isn't simulated, the screen is)
void dmr_bset_set(int s) { if (s < 0 || s > 4) return; dmr_bset = (uint8_t)s; if (rf.section == 'B') dmr_diag.bset = (uint8_t)(s ? s : 1); }
static uint32_t sim_rf_mode = 0x03260860;
uint32_t c7_rf_mode(void) { return sim_rf_mode; }
void c7_rf_mode_gain(int g) { sim_rf_mode = (sim_rf_mode & ~0x00FF0000u) | ((uint32_t)(g & 0xFF) << 16); }
void c7_rf_mode_flip(void) { sim_rf_mode ^= 0x8000; }
uint32_t dmr_phase_now(void) { return dmr_diag.phase; }
uint32_t fsk4_syncs, fsk4_lost;
void fsk4_idle(int on) { (void)on; }			// the sim's digital decoders are stand-ins; the real gate is tests/fsk4_idle_test.c
static int sim_dmr;
extern int sim_codec;
void dmr_start(uint32_t hz, int cc, int ts) { sim_dmr = 1; at = hz;	/* EA7JRS: the receiver on it (its level for roaming) */ dmr_diag.any = (uint8_t)(dmr_cc_mode == 2 || (dmr_cc_mode != 1 && rf.section != 'B')); if (sim_codec) return;
#ifndef WASM
	if (getenv("SIM_CODEC")) return;	// (EA7JRS: before the first poll has read it too: no made-up call)
#endif
	dmr_call.active = 1; dmr_call.src = 3106789;
#ifndef WASM
	if (getenv("SIM_DMRID")) dmr_call.src = (uint32_t)atol(getenv("SIM_DMRID"));	// pictures: a made-up caller ID
#endif
	dmr_call.dst = 91; dmr_call.group = 1;
#ifndef WASM
	if (getenv("SIM_DMRPRIV")) { dmr_call.dst = (uint32_t)atol(getenv("SIM_DMRPRIV")); dmr_call.group = 0; }	// 1.6: tests: a private call to that ID (bug 42)
#endif
	dmr_call.seq++; }
void dmr_stop(void) { sim_dmr = 0; }
int dmr_active(void) { return sim_dmr; }
int dmr_rx_encrypted(void) { return 0; }
static int sim_dmrtx;
uint32_t sim_gw_dst; int sim_gw_grp;	// APRS+: the last destination sent (gateway tests)
int dmr_tx(int on, uint32_t a, int b, uint32_t c, int d, uint32_t e) { sim_dmrtx = on; if (on) { sim_gw_dst = c; sim_gw_grp = d; }
#ifndef WASM
	if (on && getenv("SIM_DMRFAIL")) sim_dmrtx = 0;	// EA7JRS: tests: the repeater doesn't answer the wake-up
#endif
	return on; }
int dmr_transmitting(void) { return sim_dmrtx; }
void dmr_poll(void)
{
#ifndef WASM
	static int chk = -1, n;
	if (chk < 0) {
		chk = getenv("SIM_DMRCHK") ? atoi(getenv("SIM_DMRCHK")) : 0;
		if (getenv("SIM_RFB")) rf.section = 'B';	// the newer RF section, for the screen's wording
		if (getenv("SIM_CODEC")) { sim_codec = 1; if (!saved.dmr_id) saved.dmr_id = 3136001; }	// so PTT keys up on DMR (in a build with VOICE_DIR)
		if (chk == 3) {		// tests: every count at its widest, every number at its longest
			uint32_t big = 4294967000u;
			dmr_diag.sys_ints = dmr_diag.ticks = dmr_diag.tx_ticks = dmr_diag.stuck = dmr_diag.stalls = dmr_diag.stale = big;
			dmr_stats.bursts = dmr_stats.lcs = dmr_stats.terms = dmr_stats.bad_frames = dmr_stats.restarts = big; rf.pll_fail = big;
			dmr_diag.deframes = dmr_diag.usable = 4000000000u; dmr_call.src = dmr_call.dst = 16777215; dmr_call.cc = 15;
			dmr_diag.phase = dmr_diag.phase_bad = 0x20002000u; dmr_diag.info = dmr_diag.info_bad = 0xFFFFFFFFu; dmr_diag.err = 0xFFFFFFFFu;
		}
	}
	dmr_diag.any = (uint8_t)(dmr_cc_mode == 2 || (dmr_cc_mode != 1 && rf.section != 'B'));
	sim_rf_mode = (sim_rf_mode & ~0x1000u) | (dmr_diag.any ? 0 : 0x1000u);
	if (!chk || !sim_dmr || ++n % 12) return;
	dmr_diag.sys_ints += 2; dmr_diag.ticks += 2;
	if (sim_dmrtx) { dmr_diag.tx_ticks += 2; dmr_stats.tx_bursts++; dmr_rftx_n++; rf.pa_keys++; return; }
	dmr_diag.deframes++;
	if (chk == 2) { dmr_stats.unusable++; dmr_diag.info_bad = 0x00000015; dmr_diag.phase_bad = (uint32_t)(905 << 16) | (uint32_t)(-1322 & 0x3FFF); return; }	// sync, nothing usable
	dmr_diag.usable++; dmr_stats.bursts++; if (!(dmr_stats.bursts % 6)) dmr_stats.lcs++;
	dmr_diag.info = 0x00001015u + ((dmr_stats.bursts % 6) << 12); dmr_diag.err = 0x01000012; dmr_diag.phase = (uint32_t)(1216 << 16) | (uint32_t)(-1149 & 0x3FFF);
	dmr_call.cc = 1;
#endif
}
uint32_t cal_page(void) { return 0xA7000; }
uint32_t cal_radio_id(void) { return 0x3F2A91C0u; }
uint16_t cal_drive(uint32_t hz, int level) { return (uint16_t)(1400 + 800 * level); }
static int sim_high = 1; void cal_set_high_full(int on) { sim_high = on; } int cal_high_full(void) { return sim_high; }	// 1.5 (PR #86)
// 1.5: the radio-chip and DMR additions (the sim has neither chip)
static int sim_atten; void rf_atten(int on) { sim_atten = on; } int rf_atten_on(void) { return sim_atten; }
void rf_fm_rx_db(int db) { (void)db; } void rf_trim_tenths(int t) { (void)t; } void c7_tone_level(uint8_t l) { (void)l; }
dmr_ev_t dmr_ev; uint32_t dmr_my_id;
void dmr_set_my_id(uint32_t id) { dmr_my_id = id; } void dmr_text_format(int f) { (void)f; }
int dmr_reply_poll(uint32_t tx_hz, int power, int allowed) { (void)tx_hz; (void)power; (void)allowed; return 0; }
int sim_checks; int dmr_send_check(uint32_t tx_hz, int power, uint32_t dst, int alert) { (void)tx_hz; (void)power; (void)dst; (void)alert; if (radio_tx_listen_only()) return 0; sim_checks++; return 1; }
#include "../src/nxdn.h"
nxdn_state_t nxdn;
void nxdn_start(void) {} void nxdn_samples(const int16_t *x, int n) {} void nxdn_poll(void) {}
void c7_tap(int on) {} void voice_init(void) {} void voice_stop(void) {}
static int sim_rfdmr_on; static uint32_t sim_rfdmr_hz;
void rf_dmr(int on, uint32_t hz) { sim_rfdmr_on = on; sim_rfdmr_hz = hz; }
int sim_rfdmr_state(int *on, uint32_t *hz) { *on = sim_rfdmr_on; *hz = sim_rfdmr_hz; return 0; }
#include "../src/p25.h"
p25_state_t p25;
void p25_start(void) { p25.alg = 0x80; } void p25_samples(const int16_t *x, int n) {} void p25_poll(void) {} uint32_t p25_t_dem, p25_t_fec, p25_t_voc;
int p25_encrypted(void) { return p25.prot || (p25.es_ok && p25.alg != 0x80); }	// as src/p25.c, for the sim
void p25_trunked(int on) { (void)on; }				// the sim has no P25 trunked call
#include "../src/p25tx.h"
#include "../src/phy.h"
p25tx_stats_t p25tx_stats; phy_stats_t phy_stats;
static int sim_tx;
void p25tx_start(const p25tx_cfg_t *c) { sim_gw_dst = c->dst; sim_gw_grp = c->group; } void p25tx_pcm(const int16_t *x, int n) {} void p25tx_poll(void) {}
void p25tx_stop(void) { sim_tx = 0; } int p25tx_chunk(uint8_t o[36]) { return 0; } int p25tx_queued(void) { return 0; }
void phy_data_burst(void) {}
void rf_ssb(int on) { (void)on; }
void rf_am(int on) { (void)on; }			// 1.1.3
uint8_t sim_cb_bits = 4;	// EA7JRS: bit 0 FM, bit 1 the UK channels too, bit 2 the band setting applies to the VFO
void rf_cb_fm(int on) { if (on) sim_cb_bits |= 1; else sim_cb_bits &= (uint8_t)~1; }
void rf_cb_am_uk(int on) { if (on) sim_cb_bits |= 2; else sim_cb_bits &= (uint8_t)~2; }
void rf_cb_auto(int on) { if (on) sim_cb_bits |= 4; else sim_cb_bits &= (uint8_t)~4; }
void rf_vox_listen(int on) { (void)on; }
int rf_mic_level(void) {	// (EA7JRS: SIM_MIC, a made-up mic amplitude while transmitting, for the meter's pictures)
#ifndef WASM
	if (getenv("SIM_MIC") && rv.tx) return atoi(getenv("SIM_MIC"));
#endif
	return -1; }
int rf_quiet_dbm(void) { return 0; }
void dmr_rx_groups(const uint32_t *tg, int n) { (void)tg; (void)n; }

int phy_tx_begin(uint32_t hz, int p, uint16_t d, uint8_t i, phy_source_t s, phy_mic_t m) { if (sim_tx) sim_phy_while_tx++; if (sim_phy_fail) { sim_phy_fail = 0; return 0; } if (!radio_tx_listen_only()) { sim_tx = 1; return 1; } return 0; }
int sim_phy_off_asks;	// 1.5: phy_busy() asked with the layer off (the firmware's turns the modem's interrupts off then)
void phy_poll(void) {} int phy_busy(void) { if (!sim_tx) sim_phy_off_asks++; return sim_tx; } void phy_abort(void) { sim_tx = 0; }
p25_trunk_t p25t;
uint16_t p25t_patch_member(uint16_t sg) { (void)sg; return 0; }	// as src/p25.c, for the sim
void p25_rx_reset(void) { p25.alg = 0x80; p25.prot = 0; }	// 1.5: (as p25.c: the last call's encryption forgotten; 1.7 #178 clears prot too)
#include "../src/nxdntx.h"
nxdntx_stats_t nxdntx_stats;
void nxdntx_start(const nxdntx_cfg_t *c) { sim_gw_dst = c->dst; sim_gw_grp = 1; } void nxdntx_pcm(const int16_t *x, int n) {} void nxdntx_poll(void) {}
void nxdntx_stop(void) { sim_tx = 0; } int nxdntx_chunk(uint8_t o[36]) { return 0; }
void nxdn_start_rate(int r) {}
void c7_dtmf(uint16_t l, uint16_t h) {} void c7_mic_pcm(int on) {}
void voice_out(const int16_t *p) {}
int voice_room(void) { return 1; }
void voice_idle_check(void) {}
void voice_agc(int on) { (void)on; }
void voice_gain_db(int db) { (void)db; }	// EA7JRS (#76)
void irq_set(int n, void (*f)(void)) {} void irq_enable(int n, int on) {}
int dmr_emergency;
void backlight(int on) {}
#include "../src/dpmr.h"
dpmr_state_t dpmr; void dpmr_start(void) {} void dpmr_samples(const int16_t *x, int n) {} void dpmr_poll(void) {}
#include "../src/ysf.h"
ysf_state_t ysf; void ysf_start(void) {} void ysf_samples(const int16_t *x, int n) {} void ysf_poll(void) {}
ysf_wx_list_t *ysf_wx_list = 0;
ysf_wx_list_t *ysf_wx_list_ok(void) { if (dvmem_owner != DV_YSFLIST || !ysf_wx_list) { ysf_wx_list = 0; return 0; } return ysf_wx_list; }
#include "../src/ysftx.h"
ysftx_stats_t ysftx_stats; void ysftx_start(const ysftx_cfg_t *c) {} void ysftx_pcm(const int16_t *x, int n) {} void ysftx_poll(void) {} void ysftx_stop(void) { sim_tx = 0; } int ysftx_chunk(uint8_t o[36]) { return 0; }
void dmr_set_repeater(int on) {}
int dmr_tx_failed(void) {
#ifndef WASM
	if (getenv("SIM_DMRFAIL")) return 1;
#endif
	return 0; } void dmr_tx_cleanup(void) {}
int dmr_tx_woke_take(void) { return 0; }
dmr_msg_t dmr_msgs[DMR_NMSG]; int dmr_nmsg; uint32_t dmr_msg_seq; uint16_t dmr_clock_min;
uint32_t sim_chtx_hz, sim_chtx_dst; int sim_chtx_grp, sim_chtx_ts, sim_chtx_cc, sim_chtx_n;	// tests: the last DMR text sent
int dmr_send_text(uint32_t a, int b, uint32_t c, int d, uint32_t e, const char *t)
{
	if (radio_tx_listen_only()) return 0;
	sim_chtx_hz = a; sim_chtx_dst = c; sim_chtx_grp = d; sim_chtx_ts = rv.ts; sim_chtx_cc = rv.cc; sim_chtx_n++;
	if (dmr_nmsg == DMR_NMSG) { memmove(&dmr_msgs[0], &dmr_msgs[1], sizeof dmr_msgs[0] * (DMR_NMSG - 1)); dmr_nmsg--; }
	dmr_msg_t *m = &dmr_msgs[dmr_nmsg++];
	m->src = e; m->dst = c; m->group = (uint8_t)d; m->mine = 1; m->unread = 0; m->st = DMR_ST_SENDING; m->at = dmr_clock_min;
	strncpy(m->text, t, sizeof m->text - 1); m->text[sizeof m->text - 1] = 0;
	dmr_msg_seq++;
	return 1;
}
dmr_sig_t dmr_sig;
int dmr_send_sig(uint32_t a, int b, uint32_t c, uint32_t d, char k) { (void)a;(void)b;(void)c;(void)d;(void)k; if (!radio_tx_listen_only()) return 1; return 0; }
void sim_sig(char k) { if (!saved.dmr_id) saved.dmr_id = 3136001; dmr_sig.src = 3187654; dmr_sig.dst = saved.dmr_id; dmr_sig.kind = k; dmr_sig.seq++; }
int dmr_send_position(uint32_t a, int b, uint32_t c, uint32_t d, int32_t e, int32_t f) { (void)a;(void)b;(void)c;(void)d;(void)e;(void)f; if (!radio_tx_listen_only()) return 1; return 0; }
const char *const port_names[6] = { "PC link", "Hotspot", "KISS TNC", "CAT", "NMEA out", "Network" };	// (as src/port.c: PORT_N of them)
void port_set_mode(int m) { (void)m; }
int port_mode(void) { return 0; }
void port_kiss_ax25(const uint8_t *f, int n) { (void)f; (void)n; }
int hotspot_on(void) { return 0; }
#include "../src/m17.h"
#include "../src/dstar.h"
m17_state_t m17; dstar_state_t dstar; int dstar_tx_invert;
void m17_start(void) {} void m17_samples(const int16_t *x, int n) { (void)x; (void)n; } void m17_poll(void) {}
const char *m17_meta_text(void) { return ""; }	// tests: the sim makes no META text
char sim_m17_dst[10];
void m17tx_start(const char *a, const char *b, uint8_t c) { (void)a; (void)c; strncpy(sim_m17_dst, b, 9); } void m17tx_pcm(const int16_t *x, int n) { (void)x; (void)n; }
void m17tx_poll(void) {} void m17tx_stop(void) {} int m17tx_chunk(uint8_t o[36]) { (void)o; return 0; }
void dstar_start(void) {} void dstar_samples(const int16_t *x, int n) { (void)x; (void)n; } void dstar_poll(void) {}
void dstartx_start(const char *a, const char *b, const char *c) { (void)a; (void)b; (void)c; }
char sim_dstar_ur[9], sim_dstar_rpt1[9];	// APRS+: what the last D-STAR transmission would have carried (gateway tests)
void dstartx_start_via(const char *a, const char *b, const char *r1, const char *r2, const char *c) { (void)a; (void)r2; (void)c; strncpy(sim_dstar_ur, b ? b : "", 8); strncpy(sim_dstar_rpt1, r1 ? r1 : "DIRECT", 8); } void dstartx_pcm(const int16_t *x, int n) { (void)x; (void)n; }
void dstartx_poll(void) {} void dstartx_stop(void) {} int dstartx_chunk(uint8_t o[36]) { (void)o; return 0; }
static int sim_wide; void rf_wide_rx(int on) { sim_wide = on; } uint32_t rf_rx_max(void) { return sim_wide ? 1300000000u : 740000000u; }
int rf_is_am(uint32_t hz) { return (hz >= 108000000u && hz < 136000000u) || ((sim_cb_bits & 4) && !(sim_cb_bits & 1) && hz >= 26955000u && hz <= ((sim_cb_bits & 2) ? 27995000u : 27410000u)); }
int rf_is_air(uint32_t hz) { return hz >= 108000000u && hz < 136000000u; }
dmr_pos_t dmr_pos[DMR_NPOS]; uint32_t dmr_pos_seq;
const dmr_pos_t *dmr_pos_of(uint32_t id) { static dmr_pos_t p = { 3187654, 4071280, -7400600 }; return id == p.id ? &p : 0; }
int radio_share_position_sim;
const char *port_clone(void) { return "No radio on the cable"; }
void rf_trim_ppm(int p) { (void)p; }
char dmr_offer[64]; uint32_t dmr_offer_from, dmr_offer_seq;
void backlight_set(int a, int b, int c) {} void backlight_full(void) {} void backlight_hard_off(void) {}
void ui_refresh_sim(void) {}
void port_nmea(char c) { (void)c; }
void ysftx_wx(const ysftx_cfg_t *c, const uint8_t *u, int len) { (void)c; (void)u; (void)len; } int ysftx_wx_unit(int cmd, uint32_t r, uint8_t s, uint8_t o[20]) { (void)r; (void)s; (void)o; return cmd >= 1 && cmd <= 3; }
int ysftx_wx_req(int cmd, uint32_t a, const char *n, uint8_t s, uint8_t o[60]) { (void)a; (void)n; (void)s; (void)o; return cmd >= 1 && cmd <= 5 ? 20 : 0; }
int ysftx_wx_connect_id(const char *id, uint8_t s, uint8_t o[20]) { (void)id; (void)s; (void)o; return 1; }
int net_up(void) { return 0; } uint32_t net_hits(void) { return 0; }
void net_sstv_row(const uint16_t *px, int y0, int y1) { (void)px; (void)y0; (void)y1; }
int net_audio_on(void) { return 0; } void net_audio(const int16_t *s, int n) { (void)s; (void)n; }
void dmr_set_alias(const char *t) { (void)t; }
uint8_t port_sect[4096];
void board_cpuid(uint32_t w[4]) { w[0] = 0x0A240000u; w[1] = 0x10000000u; w[2] = 0x20000000u; w[3] = 0x30000000u; }	// (made up, for the picture)
uint32_t board_stack_free(void) { return 0; } crash_t crash_log; void wd_start(void) {} void wd_stop(void) {} void wd_feed(void) {} void wd_up_10s(void) {}
static int sim_fc_on;
void rf_counter(int on) { sim_fc_on = on != 0; } int rf_counter_read(uint32_t *a, uint32_t *b) { *a = 0x8000; *b = 0; return 0; }
#ifdef GALENA_SIM
int rf_counter_on(void) { return sim_fc_on; }	// tests: the counter register is still taken
#endif
int sim_nap; void rf_sleep(int on) { sim_nap = on; } int rf_napping(void) { return sim_nap; }
// APRS+ (EA7JRS): the SSDV picture's sectors (FLASH_SSDV) kept in memory, so the app finds its packets again
static unsigned char sim_ssdv[0x7000]; static int sim_ssdv_init;
static int sim_ssdv_hit(uint32_t a, uint32_t n) { if (!sim_ssdv_init) { memset(sim_ssdv, 0xFF, sizeof sim_ssdv); sim_ssdv_init = 1; } return sim_range_hit(a, n, 0xFB1000u, 0xFB8000u); }
int flash_erase(uint32_t a) { if (sim_ssdv_hit(a, 4096)) memset(sim_ssdv + (a - 0xFB1000u), 0xFF, 4096); return 1; }
int flash_program(uint32_t a, const void *b, uint32_t n) { if (sim_ssdv_hit(a, n)) memcpy(sim_ssdv + (a - 0xFB1000u), b, n); return 1; }
int sim_ssdv_read(uint32_t a, void *b, uint32_t n) { if (!sim_ssdv_hit(a, n)) return 0; memcpy(b, sim_ssdv + (a - 0xFB1000u), n); return 1; }
uint32_t board_sys_mhz = 168, board_uart_div = 45;
uint32_t port_rx_count(void) { return 0; }
uint8_t cal_tx_center(void) { return 0x80; }
uint16_t cal_rx_adjust(void) { return 0x80 + 384; }
uint32_t port_frames_ok(void) { return 12; }
uint32_t port_errors(void) { return 0; }
