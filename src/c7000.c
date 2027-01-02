// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the HR_C7000's FM side. It does the transmit modulation (two-point, through the FD6818), the microphone
// codec, the transmitted CTCSS / DCS and the tone sender (1750 Hz, roger beep, AFSK).
#include "c7000.h"
#include "widetap.h"
#include "hw.h"
#include "board.h"
#include "rf.h"
#include "cal.h"
// 1.1.2: RF_MODE bit 15 is the receive inversion: set for the FD6818 (section A), clear for the FD6818B (section B,
// 01.050 radios), whose discriminator comes out the other way up (as OpenDMR sets it by the chip). With it set, B radios
// transmitted DMR fine but never synced on any received burst
// 1.3 test6: by the audio output the RF driver has on, not by the section alone: section B's DMR receive through the
// stock firmware's output comes the classic way up (rf_dmr_b_af, the comment at b_dmr in rf.c)
#define RFM(v) ((v) & (rf_dmr_b_af() ? ~0u : ~0x00008000u))
// 1.1.2: the modulator's high half from the factory calibration on section B only; section A (classic radios) keeps
// tx_center + 384 as in 1.1-beta1 (the change was meant for B's DMR and made A's FM sound worse)
// 1.1.2c: tx_center + 384 on both sections, as RadioFoundry's hrc7000_mod_bias (the cal-page value from test4 is gone)
static uint16_t mod_hi(uint8_t tc) { return (uint16_t)(tc + 384u); }

#define C7(o)		REG(0x11000000u + (o))
#define CODEC(r)	(*(volatile uint8_t *)(0x16000000u + 0x9C0u + (r)))

#define SOFT_RSTN	0x000
#define DAC_CONTROL	0x070
#define ADC_CONTROL	0x074
#define AUDIO_CONTROL	0x080
#define AUDIO_BUF_CLR	0x084
#define LINEOUT_CTRL	0x088
#define WORK_MODE	0x100
#define RF_MODE		0x104
#define SIG_CENTER	0x108
#define RF_MOD_BIAS	0x114
#define DEV_LIMITER	0x118
#define FM_BANDWIDTH	0x500
#define FM_DEV_COEF	0x504
#define SUBVOICE_COEF	0x50C
#define FM_MOD		0x510
#define CTCSS_ADDR	0x518
#define USER_CTC	0x51C
#define CDCSS_ADDR	0x520
#define TONE_SEND	0x528
#define FM_TONE1	0x550
#define FM_TONE2	0x554
#define FM_TONE3	0x558
#define FM_TONE4	0x55C
#define FM_PTT		0x560

#define MOD_CTCSS	(1u << 3)
#define MOD_CTCSS_TAIL	(3u << 12)	// 1.7 (N2UGS): at FM_PTT off, CTCSS's phase shift: 1 = 240 (120 the other way), 2 = 180
#define CTCSS_TAIL_HZ	550u		// 1.7 (N2UGS): the 55 Hz tail, written as a user tone (the chip has no such tail)
#define MOD_DCS		(1u << 2)
#define MOD_DTMF	(1u << 1)
#define MOD_DCS_TXINV	(1u << 11)
#define MOD_DCS_TURNOFF	(1u << 9)
#define TONE1_DEF	0x05930629u
#define TONE3_DEF	0x09AC0AB0u
#define AUDIO_I2S	(1u << 1)
#define AUDIO_FM_PLAY	(1u << 6)
#define SV_NARROW	0x32u		// CTCSS deviation at 12.5 kHz (about 375 Hz); twice that at 25 kHz

static uint8_t mic_db = 10, tone_on;	// stock level 3 = 10 dB
static uint8_t ctcss_tail;		// 1.7 (N2UGS): 0 Off, 1 180, 2 120, 3 55 Hz
void c7_ctcss_tail(uint8_t t) { ctcss_tail = t <= 3 ? t : 0; }
void c7_dmr_init(void);
static uint32_t subvoice_saved;

static void codec(uint8_t r, uint8_t v) { CODEC(r) = v; }

void c7_init(uint8_t tx_center)
{
	C7(FM_BANDWIDTH) = 0x5F;
	C7(FM_DEV_COEF) = 0x33500;
	// The audio codec, as the stock DM32_NRF_049 firmware starts it: read-modify-write on the reset values, the AGC
	// and mic-1 gain left as they reset, the speaker DAC at 0xAB
	CODEC(0x12) |= 0x03;				// powered down
	C7(SOFT_RSTN) = C7(SOFT_RSTN) & ~0x10u;		// codec reset pulse
	for (volatile int i = 0; i < 400; i++) {}
	delay_ms(2);
	CODEC(0x12) &= (uint8_t)~0x01; delay_ms(100);	// power up in two steps
	CODEC(0x12) &= (uint8_t)~0x02;
	codec(0x13, 0x40);
	codec(0x0B, 0x00);
	CODEC(0x0C) |= 0x40;				// the microphone input
	codec(0x09, 0xC0);				// ADC interface
	CODEC(0x0F) &= (uint8_t)~0x10; delay_ms(100);
	CODEC(0x0F) &= (uint8_t)~0x80;			// ADC on
	codec(0x08, 0xC0);				// DAC interface
	CODEC(0x0D) &= (uint8_t)~0x10; delay_ms(100);
	CODEC(0x0D) &= (uint8_t)~0x80; delay_ms(100);	// DAC on
	codec(0x1F, 0xAB);				// speaker DAC gain
	codec(0x25, (uint8_t)(0x80 | mic_db));		// mic gain
	C7(LINEOUT_CTRL) = 0x01;
	C7(SIG_CENTER) = (uint32_t)tx_center << 24 | (uint32_t)tx_center << 16;
	C7(RF_MOD_BIAS) = ((uint32_t)mod_hi(tx_center)) << 16 | 0x4D4D;
	C7(RF_MODE) = RFM(0x03269860u);			// two-point TX
	C7(DEV_LIMITER) = 0x0000FF00u;
	C7(SOFT_RSTN) = 0x190;
	C7(DAC_CONTROL) = 0x8000001Bu;
	C7(ADC_CONTROL) = C7(ADC_CONTROL) | 0x41C3u;
	C7(AUDIO_CONTROL) = AUDIO_I2S;
	C7(AUDIO_BUF_CLR) = 0x03;
	C7(WORK_MODE) = 0x80;				// FM
	C7(FM_TONE1) = TONE1_DEF; C7(FM_TONE2) = 0x06D10787u; C7(FM_TONE3) = TONE3_DEF; C7(FM_TONE4) = 0x0BD10D10u;
	C7(SUBVOICE_COEF) = (C7(SUBVOICE_COEF) & ~0xFF00u) | (SV_NARROW << 8);
	C7(FM_MOD) = 0;
	C7(FM_PTT) = 0;
	c7_dmr_init();
}

volatile uint16_t c7_mic_pk;
int c7_mic_peak(void) { int v = c7_mic_pk; c7_mic_pk = 0; return v; }
void c7_mic_gain(uint8_t db) { mic_db = db > 42 ? 42 : db; codec(0x25, (uint8_t)(0x80 | mic_db)); }

void c7_mod_bias(uint8_t tx_center, uint16_t modcal) { C7(RF_MOD_BIAS) = ((uint32_t)mod_hi(tx_center)) << 16 | modcal; }

// The chip's own CTCSS table (address 1..51); others go in the user-defined word
static const uint16_t ctcss_addr[] = { 0, 670, 719, 744, 770, 797, 825, 854, 885, 915, 948, 974, 1000, 1035, 1072,
	1109, 1148, 1188, 1230, 1273, 1318, 1365, 1413, 1462, 1514, 1567, 1622, 1679, 1738, 1799, 1862, 1928, 2035,
	2107, 2181, 2257, 2336, 2418, 2503, 693, 625, 1598, 1655, 1713, 1773, 1835, 1899, 1966, 1995, 2065, 2291, 2541 };

void c7_tx_tone(int type, uint16_t value)	// TX sub-audio: 0 none, 1 CTCSS (0.1 Hz), 2 DCS, 3 DCS inverted (octal code)
{
	uint32_t mod = C7(FM_MOD) & ~(MOD_CTCSS | MOD_DCS | MOD_DCS_TXINV | MOD_DCS_TURNOFF | (1u << 10));
	if (type == 1) {
		uint32_t a = 0;
		for (uint32_t i = 1; i < sizeof ctcss_addr / sizeof ctcss_addr[0]; i++) if (ctcss_addr[i] == value) a = i;
		C7(CTCSS_ADDR) = (C7(CTCSS_ADDR) & ~0xFFu) | a;
		C7(USER_CTC) = a ? 0 : (1u << 31) | (((uint32_t)value * 65536u + 5000u) / 10000u & 0x1FFFFFu);
		mod |= MOD_CTCSS;
		if (ctcss_tail == 1) mod |= 1u << 12; else if (ctcss_tail == 2) mod |= 2u << 12;	// 180 / 120 at FM_PTT off
	} else if (type >= 2) {
		C7(CDCSS_ADDR) = (C7(CDCSS_ADDR) & ~0x1FFu) | (value & 0x1FFu);
		mod |= MOD_DCS | MOD_DCS_TURNOFF | (type == 3 ? MOD_DCS_TXINV : 0);
	}
	C7(FM_MOD) = mod;
}

void c7_fm_tx(int wide)
{
	c7_wide_close();
	c7_audio_off();				// test4: the audio pump off (see c7_audio_pump)
	C7(FM_BANDWIDTH) = wide ? 0x5F : 0x50;
	C7(FM_DEV_COEF) = (uint32_t)(wide ? 0x0F : 0x05) << 16 | (wide ? 0x0A20u : 0x0A25u);
	uint32_t sv = wide ? SV_NARROW * 2 : SV_NARROW;
	if (C7(FM_MOD) & MOD_DCS) { sv *= 3; if (sv > 0x7F) sv = 0x7F; }	// DCS reads the field signed
	C7(SUBVOICE_COEF) = (C7(SUBVOICE_COEF) & ~0xFF00u) | (sv << 8);
	C7(AUDIO_CONTROL) = C7(AUDIO_CONTROL) & ~AUDIO_FM_PLAY;
	C7(WORK_MODE) = 0x80;
	C7(FM_PTT) = 1;
}

int c7_dcs_tail(void)		// DCS: the 134.4 Hz turn-off tail; the caller keeps the carrier ~150 ms
{
	if (!(C7(FM_MOD) & MOD_DCS)) return 0;
	C7(FM_PTT) = 0;
	return 1;
}

// 1.7 (N2UGS): the CTCSS tail at the end of a transmission. 180 / 120 unkey the modem and the chip turns the
// tone's phase; 55 Hz has no chip tail, so another tone (55 Hz) is written with FM_PTT off, as the DCS code is.
// 1: the caller keeps the carrier (about 180 ms); 0: no tail to send
int c7_ctcss_tail_run(int on)
{
	if (!(C7(FM_MOD) & MOD_CTCSS) || !ctcss_tail) return 0;
	if (ctcss_tail == 3) {
		C7(FM_PTT) = 0;
		C7(CTCSS_ADDR) = (C7(CTCSS_ADDR) & ~0xFFu);
		C7(USER_CTC) = (1u << 31) | (((uint32_t)CTCSS_TAIL_HZ * 65536u + 5000u) / 10000u & 0x1FFFFFu);
		C7(FM_PTT) = 1;
		return 1;
	}
	C7(FM_PTT) = on ? 0 : 1;
	return 1;
}

static uint32_t step_of(uint32_t hz) { return (hz * 2048u + 500u) / 1000u; }

static uint8_t tone_lvl = 0xFF;		// 1.5: the tone's deviation (0xFF full; the roger tones can go out lower)
void c7_tone_level(uint8_t l) { tone_lvl = l ? l : 0xFF; }
void c7_tone(uint32_t hz)	// a single tone on the transmitter instead of the mic (0 = off); full deviation
{
	if (hz) {
		if (!tone_on) subvoice_saved = C7(SUBVOICE_COEF);
		C7(SUBVOICE_COEF) = (subvoice_saved & ~0xFF00u) | ((uint32_t)tone_lvl << 8);
		C7(FM_TONE1) = step_of(hz) << 16 | (TONE1_DEF & 0xFFFF);
		C7(FM_TONE3) = step_of(hz) << 16 | (TONE3_DEF & 0xFFFF);
		C7(FM_MOD) = C7(FM_MOD) | MOD_DTMF;
		C7(TONE_SEND) = (1u << 7) | 1u;
		tone_on = 1;
	} else if (tone_on) {
		C7(TONE_SEND) = 0;
		C7(FM_MOD) = C7(FM_MOD) & ~MOD_DTMF;
		C7(FM_TONE1) = TONE1_DEF; C7(FM_TONE3) = TONE3_DEF;
		C7(SUBVOICE_COEF) = subvoice_saved;
		tone_on = 0;
	}
}

void c7_dtmf(uint16_t low, uint16_t high)	// a DTMF pair instead of the mic (0, 0 = off): the generator's digit 1 retuned
{
	if (!low) { c7_tone(0); return; }
	// The pair is set before the digit starts, with the generator stopped first (GitHub bugs 4 and 36, OE1PNN: the
	// carrier went out with no tones). It was started on one tone and retuned while sending; the single tones (roger
	// beep, 1750 Hz) are set before they start, and those are heard. (Copyright (C) 2026 Manuel - EA7JRS)
	if (!tone_on) subvoice_saved = C7(SUBVOICE_COEF);
	C7(TONE_SEND) = 0;
	C7(SUBVOICE_COEF) = (subvoice_saved & ~0xFF00u) | ((uint32_t)tone_lvl << 8);
	C7(FM_TONE1) = step_of(low) << 16 | (TONE1_DEF & 0xFFFF);
	C7(FM_TONE3) = step_of(high) << 16 | (TONE3_DEF & 0xFFFF);
	C7(FM_MOD) = C7(FM_MOD) | MOD_DTMF;
	C7(TONE_SEND) = (1u << 7) | 1u;
	tone_on = 1;
}
void c7_mic_pcm(int on) { C7(AUDIO_CONTROL) = on ? C7(AUDIO_CONTROL) | (1u << 4) : C7(AUDIO_CONTROL) & ~(1u << 4); }

void c7_tone_freq(uint32_t hz)	// change a running tone's frequency (AFSK: 1200 / 2200 Hz)
{
	C7(FM_TONE1) = step_of(hz) << 16 | (TONE1_DEF & 0xFFFF);
	C7(FM_TONE3) = step_of(hz) << 16 | (TONE3_DEF & 0xFFFF);
}

void c7_fm_idle(void)
{
	c7_wide_close();
	c7_tone(0);
	C7(FM_PTT) = 0;
	C7(AUDIO_CONTROL) = C7(AUDIO_CONTROL) & ~AUDIO_FM_PLAY;
}

// ---- receive audio for the decoders (APRS, pager) ----
#define FM_ADDR_SW	0x56C
#define RX_AUDIO	((volatile uint8_t *)(0x16000000u + 0x4B0u + 0x30u))	// two halves of 256 samples, big-endian

void c7_fm_rx(int wide)
{
	c7_wide_close();
	C7(FM_BANDWIDTH) = wide ? 0x4F : 0x40;
	C7(FM_DEV_COEF) = wide ? 0x40A20 : 0x40A25;
	C7(FM_PTT) = 0;
	C7(WORK_MODE) = 0x80;
}

void c7_play(int on)	// the HR_C7000 plays its FM receive audio to the speaker (decoders route)
{
	C7(AUDIO_CONTROL) = on ? (C7(AUDIO_CONTROL) | AUDIO_FM_PLAY) : (C7(AUDIO_CONTROL) & ~AUDIO_FM_PLAY);
}

// 1.4: the receive audio's halves are taken by the 2 ms timer interrupt (voice.c) into a ring, and the main loop
// reads them from there. Read only by the main loop, a half was lost whenever a pass took longer than a half (32 ms:
// a screen redraw): the P25 / NXDN / YSF receivers slipped and whole frames were lost (cut-outs, "errors" on P25)
// test4: only while a receiver is taking the audio (c7_audio_half called within the last 400 ms) and never while the
// radio transmits: reading the HR_C7000's RAM there in the middle of a P25 / NXDN transmission (its TX slots are in the
// same RAM) went with "Transmit stopped (no slots)". Every way into transmit switches it off at once (c7_audio_off)
#define TAPN 2048
static int16_t tap_ring[TAPN];
static volatile uint32_t tap_w, tap_r;
static uint32_t tap_last;
static volatile uint32_t pump_idle = 1000;	// 2 ms ticks since the main loop last asked for audio
volatile uint32_t c7_tap_lost;			// halves dropped because the ring was full (the main loop held > 250 ms)
void c7_audio_off(void) { pump_idle = 1000; }
static volatile int in_dmr;		// the modem is in DMR (c7_dmr_enter .. c7_dmr_leave): the audio read as in 1.3, no pump
void c7_audio_pump(void)			// interrupt (voice.c's 2 ms timer)
{
	if (pump_idle >= 200) return;		// nobody reading (or transmitting): the modem's RAM left alone
	pump_idle++;
	uint32_t h = C7(FM_ADDR_SW) & 3u;
	if (h == tap_last || (h != 1 && h != 2)) return;
	tap_last = h;
	volatile uint8_t *p = RX_AUDIO + (h == 2 ? 512 : 0);
	uint32_t w = tap_w;
	for (int i = 0; i < 256; i++) tap_ring[(w + (uint32_t)i) & (TAPN - 1)] = (int16_t)(p[2 * i] << 8 | p[2 * i + 1]);
	tap_w = w + 256;
	c7_wide_block();
	if (tap_w - tap_r > TAPN) { tap_r = tap_w - TAPN; c7_tap_lost++; }
}
int c7_audio_half(int16_t *out)	// the next 256 samples (8 kHz) the pump took, or 0 if none is waiting
{
	if (in_dmr) {				// DMR: exactly as 1.3 read it (a newly filled half, from the main loop)
		static uint32_t last;
		uint32_t h = C7(FM_ADDR_SW) & 3u;
		if (h == last || (h != 1 && h != 2)) return 0;
		last = h;
		volatile uint8_t *q = RX_AUDIO + (h == 2 ? 512 : 0);
		for (int i = 0; i < 256; i++) out[i] = (int16_t)(q[2 * i] << 8 | q[2 * i + 1]);
		return 256;
	}
	uint32_t p = irq_off();
	if (pump_idle >= 200) {			// the pump was off: start it clean, from the half being filled now
		tap_r = tap_w; tap_last = C7(FM_ADDR_SW) & 3u;
	}
	pump_idle = 0;
	if (tap_w - tap_r < 256) { irq_restore(p); return 0; }
	uint32_t r = tap_r;
	for (int i = 0; i < 256; i++) out[i] = tap_ring[(r + (uint32_t)i) & (TAPN - 1)];
	tap_r = r + 256;
	irq_restore(p);
	return 256;
}
void c7_audio_flush(void) { uint32_t p = irq_off(); tap_r = tap_w; irq_restore(p); }	// old audio dropped (a new frequency or mode)

// ---- DMR: the modem's layer-2 set-up (once), entering and leaving DMR ----
void c7_dmr_init(void)
{
	static const uint32_t regs[][2] = {
		{0x12C,0xD5D7F7},{0x130,0x7FD757},{0x134,0x77D55F},{0x138,0x7DFD77},	// TX sync: MS data, RC
		{0x13C,0xD5D7F7},{0x140,0x7FD757},{0x144,0xDFF57D},{0x148,0x75DF5D},	// RX sync: MS, BS
		{0x14C,0xF7FDD5},{0x150,0xDDFD55},{0x154,0xD7557F},{0x158,0x5FF7F5},	// TDMA direct slots 1, 2
		{0x15C,0x77D55F},{0x160,0x7DFD77},
		{0x120,0x0978786F},{0x350,0x6969},{0x354,0x969696},{0x358,0},{0x35C,0x999999},{0x360,0},
		{0x364,0xA5A5},{0x368,0xAAAA},{0x36C,0xCCCC},{0x370,0xF0},{0x374,0x1FF},{0x378,0x10F},{0x37C,0},
		{0x380,0},{0x388,0},{0x38C,0},{0x39C,0x1187F},{0x424,0x551010},{0x428,0x900},{0x438,0},
		{0x168,0x14},{0x1B4,0x36B0},{0x1B0,0x0BB800},{0x10C,0x0BB800},
	};
	for (unsigned i = 0; i < sizeof regs / sizeof regs[0]; i++) C7(regs[i][0]) = regs[i][1];
	C7(0x13C) |= 1u << 31; C7(0x144) |= 1u << 31; C7(0x14C) |= 1u << 31; C7(0x154) |= 1u << 31;
	C7(0x110) = 0x1Au | (4u << 16) | (26u << 8);	// RF control: RF TX interrupt 2.6 ms ahead, TX pre-on 0.4 ms
}

// 1.3 test5: the color code and which bursts the chip deframes. any 0: only the channel's code (LOCAL_CC cc_opt 0),
// with the sync threshold that follows the signal (RF_MODE b12), as the stock firmware, RadioFoundry on a channel and
// OpenDMR receive. any 1: every code (cc_opt 1), which needs the fixed threshold (b12 clear). Until now WaveX always
// received the second way. The newer radios (01.050, FD6818B) are deaf to DMR like that and hear it on the other
// firmwares: their RF chip's audio comes at another level, and the fixed threshold was set for the classic section's.
// The order as RadioFoundry's set_cc: b12 cleared before cc_opt goes to 1, set after it goes back to 0
void c7_dmr_cc(int cc, int any)
{
	uint32_t mode = C7(RF_MODE), want = any ? mode & ~(1u << 12) : mode | (1u << 12);
	if (any && want != mode) C7(RF_MODE) = want;
	C7(0x384) = (uint32_t)(cc & 15) | (any ? 1u << 8 : 0u);
	if (!any && want != mode) C7(RF_MODE) = want;
}
void c7_dmr_enter(uint8_t tx_center, uint16_t modcal, int cc, int any)
{
	c7_wide_close();
	c7_audio_off();				// test4: the audio pump off (see c7_audio_pump); DMR as in 1.3
	in_dmr = 1;
	C7(FM_PTT) = 0;
	C7(AUDIO_CONTROL) = C7(AUDIO_CONTROL) & ~AUDIO_FM_PLAY;
	C7(RF_MOD_BIAS) = ((uint32_t)mod_hi(tx_center)) << 16 | modcal;
	codec(0x25, (uint8_t)(0x80 | mic_db));
	REG(0x140F0000u) &= ~0x02u;			// DAC B (PA drive) powered
	C7(RF_MODE) = RFM(0x03269860u & ~(1u << 12));	// (b12 comes back with the color code filter, c7_dmr_cc)
	c7_dmr_cc(cc, any);
	C7(WORK_MODE) = 0x80;				// through FM: resets the DMR state machine
	C7(WORK_MODE) = 0x6E;				// DMR, Tier II, layer 2
}
// Tools > DMR check: the receive word as it is, and two of its fields set by hand for a test on the bench (the AF gain
// in sixteenths, b23:16; the receive polarity, b15). The next tune writes the usual word again
uint32_t c7_rf_mode(void) { return C7(RF_MODE); }
void c7_rf_mode_gain(int sixteenths) { C7(RF_MODE) = (C7(RF_MODE) & ~0x00FF0000u) | ((uint32_t)(sixteenths & 0xFF) << 16); }
void c7_rf_mode_flip(void) { C7(RF_MODE) ^= 0x00008000u; }
// the receive inversion as the RF driver's audio output needs it now (dmr.c, after it changed section B's set-up)
void c7_rx_way(void) { uint32_t m = C7(RF_MODE), w = rf_dmr_b_af() ? m | 0x00008000u : m & ~0x00008000u; if (w != m) C7(RF_MODE) = w; }
void c7_dmr_leave(void)
{
	c7_wide_close();
	in_dmr = 0;
	C7(0x408) = 0; C7(0x404) = 0; C7(0x400) = 0xC0;
	C7(WORK_MODE) = 0x80;
	C7(RF_MODE) = RFM(0x03269860u);
	C7(AUDIO_CONTROL) = AUDIO_I2S;
}

// The physical layer for transmit (P25, NXDN): the CPU's symbols sent as they are, 144 a slot from two 36-byte TX
// RAM halves, the chip's own 4FSK pulse. The modulation bytes are the DMR ones scaled to the mode's outer deviation
// (the calibrated DMR bytes give 1820 Hz). Through FM resets the state machine; 0x22 = physical layer, timeslot mode
// (the carrier stays up from slot to slot); LAYER2 0x82 = transmit on our own slot timing. The mic PCM to the CPU.
void c7_phy_begin(uint8_t tx_center, uint16_t modcal, uint16_t dev_hz, uint8_t idle)
{
	c7_wide_close();
	c7_audio_off();				// test4: the audio pump off (see c7_audio_pump)
	in_dmr = 0;
	uint32_t m2 = ((modcal >> 8) * dev_hz + 910u) / 1820u, m1 = ((modcal & 0xFF) * dev_hz + 910u) / 1820u;
	if (m2 < 1) m2 = 1;
	if (m2 > 255) m2 = 255;
	if (m1 < 1) m1 = 1;
	if (m1 > 255) m1 = 255;
	C7(FM_PTT) = 0;
	C7(AUDIO_CONTROL) = C7(AUDIO_CONTROL) & ~AUDIO_FM_PLAY;
	C7(RF_MOD_BIAS) = ((uint32_t)mod_hi(tx_center)) << 16 | m2 << 8 | m1;
	codec(0x25, (uint8_t)(0x80 | mic_db));
	REG(0x140F0000u) &= ~0x02u;			// DAC B (PA drive) powered
	C7(RF_MODE) = RFM(0x03269860u & ~(1u << 12));
	C7(0x408) = 0; C7(0x404) = 0;
	C7(WORK_MODE) = 0x80;
	C7(WORK_MODE) = 0x22;
	volatile uint8_t *tx = (volatile uint8_t *)0x16000000u;
	for (int i = 0; i < 72; i++) tx[i] = idle;	// both halves idle until the first slot
	C7(0x400) = 0x82;
	C7(AUDIO_BUF_CLR) = 0x03;
	C7(AUDIO_CONTROL) |= 1u << 4;			// mic PCM to the CPU
}
void c7_phy_end(void)
{
	C7(0x408) = 0;
	C7(AUDIO_CONTROL) &= ~(1u << 4);
	C7(0x400) = 0xC0;
	C7(WORK_MODE) = 0x80;
	C7(RF_MODE) = RFM(0x03269860u);
}

// The receive tap for software demodulators (NXDN, P25): the discriminator's audio, band-pass off, to the RX RAM
void c7_tap(int on)
{
	c7_wide_close();
	in_dmr = 0;				// (out of DMR whichever way it was left)
	c7_audio_flush();
	C7(0x408) = 0; C7(0x404) = 0; C7(0x400) = 0xC0;
	C7(FM_PTT) = 0;
	C7(AUDIO_CONTROL) = C7(AUDIO_CONTROL) & ~AUDIO_FM_PLAY;
	C7(FM_BANDWIDTH) = on ? 0x00 : 0x5F;
	C7(FM_DEV_COEF) = on ? 0x40A25 : 0x33500;
	C7(WORK_MODE) = 0x80;
}
