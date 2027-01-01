// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 1.7: each digital mode's own channel settings (the record's bytes are in chans.h). A field that
// isn't set, or a channel from before 1.7, is the radio's setting (Settings > Digital), so old channels work as
// they did.
#pragma once
#include <stdint.h>
#include "radio.h"

enum { CHM_FM = 0, CHM_DMR = 1, CHM_NXDN = 2, CHM_P25 = 3, CHM_NXDN96 = 4, CHM_DPMR = 5, CHM_YSF = 6, CHM_M17 = 7, CHM_DSTAR = 8 };

// base-40 in M17's alphabet (space, A-Z, 0-9, '-', '/', '.'), the first character in the lowest digit; lower case
// reads as upper case. 0: empty, or a character outside the alphabet, or longer than max
uint64_t b40_enc(const char *s, int max);
int b40_dec(uint64_t v, char *s, int max);	// the characters written (s gets a 0 after them), trailing spaces dropped

int chm_any(const chan_t *c);			// a field of the mode's own is set
void chm_reset(chan_t *c);			// every own field back to the radio's (the channel's mode changed)
int chm_has_tg(int mode);			// the mode talks to a number (DMR, P25, NXDN, NXDN96, dPMR)
int chm_has_rxg(int mode);			// and has a receive list

// P25 NAC: -1 the radio's, else 0x000-0xFFF (RX 0xF7E / 0xF7F: any). TX is its own copy in xt[2..3];
// -1 there means "the RX NAC", which is what the encoder sends until this slice's fields are read.
int chm_nac_rx(const chan_t *c);
int chm_nac_tx(const chan_t *c);
// 1 when the TX NAC field itself holds a value; 0 when it reads back as the RX one. The editor's step toggles on this,
// not on the effective value, so a set RX NAC does not make the first step a no-op.
int chm_nac_tx_has(const chan_t *c);
void chm_set_nac_rx(chan_t *c, int nac);
void chm_set_nac_tx(chan_t *c, int nac);
// NXDN RAN: -1 the radio's, else 0-63 (RX 0: every RAN). TX is its own copy in xt[1].
int chm_ran_rx(const chan_t *c);
int chm_ran_tx(const chan_t *c);
int chm_ran_tx_has(const chan_t *c);			// 1 when the TX RAN field itself holds a value
void chm_set_ran_rx(chan_t *c, int ran);
void chm_set_ran_tx(chan_t *c, int ran);
// The value the transmitter sends from a channel ([c] 0 is the VFO): an explicit TX field wins, even the
// wildcard; with TX "Same" the channel's own receive value goes out, except a receive Any (NAC F7E / RAN 0),
// which falls back to [setting] and never sends the wildcard. An unmarked channel or the VFO sends [setting].
int chm_nac_send(const chan_t *c, int setting);
int chm_ran_send(const chan_t *c, int setting);	// 0..63, as nxdntx_cfg.ran takes it
// dPMR color code: -1 the radio's, else 0-63
int chm_dpmr_cc(const chan_t *c);
void chm_set_dpmr_cc(chan_t *c, int cc);
// 1.7: dPMR's IDs. A dPMR radio shows its ID and the one it calls as seven characters, the common ID (ETSI TS 102 658
// annex A): digits; for a talk group, '*' (any digit) in up to the last four places; "n******" calls every radio
// whose ID starts with n, "*******" every radio. WaveX keeps one as a number (a channel's Talk to and My ID,
// Contacts): 0-9999999 the digits ("0000123" is 123), 10000000 + n "nnnnnn*", 11000000 + n "nnnnn**",
// 11100000 + n "nnnn***", 11110000 + n "nnn****", 11111000 + n "n******", DPMR_ALL "*******". On the air it is
// 24 bits (A.1.2.1.1.6): K1 x 1464100 + K2 x 146410 + K3 x 14641 + K4 x 1331 + K5 x 121 + K6 x 11 + K7, a '*'
// counting 10 (1234567 is 1B91FD, table A.2); "n******" is F8339C + n and "*******" F833A6 (tables A.3, A.4)
#define DPMR_ALL 0xFFFFFFu
#define DPMR_RAW 0x1000000u			// | 24 bits received that are no common ID (a gateway's, a reserved one)
uint32_t dpmr_id_air(uint32_t id);		// the 24 bits sent (0: not an ID)
uint32_t dpmr_id_of_air(uint32_t air);		// the number kept for 24 bits received
int dpmr_id_text(uint32_t id, char s[8]);	// its seven characters (0: not an ID)
char *dpmr_id_put(char *p, uint32_t id);	// as shown: "1234567", "123456*", "All call", "ID FFFDC0"
uint32_t dpmr_id_parse(const char *s);		// typed: up to 7 digits, a '*' after them for the rest; 0xFFFFFFFF bad
int dpmr_id_hits(uint32_t to, uint32_t me);	// a call to `to` is for the radio `me`: to all, a group its digits fit, to it
// this radio's ID on the channel: 0 the radio's (DMR, P25, dPMR 24 bit; NXDN 1-65519)
uint32_t chm_own_id(const chan_t *c);
void chm_set_own_id(chan_t *c, uint32_t id);
// P25, NXDN, dPMR: only our talk group, the all call, calls to us and the receive list play (0: every call, as 1.6)
int chm_selective(const chan_t *c);
void chm_set_selective(chan_t *c, int on);

// YSF: TX DG-ID -1 the radio's, else 0-99 (0 kept as 100, the talk group field as 1.6 had it);
// RX DG-ID 0 open (every DG-ID), else 1-99 only that one; the WIRES-X room 0 none, 1-99999 (xb).
int chm_dgid_tx(const chan_t *c);
void chm_set_dgid_tx(chan_t *c, int d);
int chm_dgid_rx(const chan_t *c);
void chm_set_dgid_rx(chan_t *c, int d);
uint32_t chm_room(const chan_t *c);
void chm_set_room(chan_t *c, uint32_t room);
// the voice sent: -1 the radio's (Contacts > YSF settings), 0 DN, 1 VW (xt[1]: 0, 1 DN, 2 VW)
int chm_ysf_vw(const chan_t *c);
void chm_ysf_vw_set(chan_t *c, int vw);

// M17: CAN -1 the radio's, else 0-15; only that CAN is heard
int chm_can(const chan_t *c);
void chm_set_can(chan_t *c, int can);
int chm_can_only(const chan_t *c);
void chm_set_can_only(chan_t *c, int on);
// talk to 0 the radio's, 1 @ALL, 2 ECHO; the reflector the channel links (0 none, module 'A'-'Z')
enum { M17TO_RADIO, M17TO_ALL, M17TO_ECHO };
int chm_m17_to(const chan_t *c);
void chm_set_m17_to(chan_t *c, int to);
int chm_m17_refl(const chan_t *c, char name[8], char *module);	// 1: the channel has one (module 'A'-'Z', or 0)
int chm_set_m17_refl(chan_t *c, const char *name, char module);	// name 0 or "": none; 0 if the name won't fit

// D-STAR: route 0 the radio's, 1-26 through a repeater on module A-Z, 31 direct; the repeater's callsign (none: the
// radio's gateway callsign); UR 0 the radio's, 1 CQCQCQ, 2 echo; the reflector the Link row links (0 none)
#define DS_DIRECT 31
enum { DSUR_RADIO, DSUR_CQ, DSUR_ECHO };
enum { DSR_NONE, DSR_REF, DSR_XRF, DSR_DCS };
#define DSREFL(kind, num, mod) ((uint32_t)(num) | (uint32_t)(kind) << 10 | (uint32_t)(mod) << 12)	// mod 1-26 = A-Z
#define DSREFL_NUM(v) ((int)((v) & 1023))
#define DSREFL_KIND(v) ((int)(((v) >> 10) & 3))
#define DSREFL_MOD(v) ((int)(((v) >> 12) & 31))
int chm_ds_route(const chan_t *c);
void chm_set_ds_route(chan_t *c, int r);
int chm_ds_rpt(const chan_t *c, char call[8]);	// 1: the channel names its repeater
int chm_set_ds_rpt(chan_t *c, const char *call);	// 0 or "": none; 0 if it won't fit (7 characters)
int chm_ds_ur(const chan_t *c);
void chm_set_ds_ur(chan_t *c, int ur);
uint32_t chm_ds_refl(const chan_t *c);
void chm_set_ds_refl(chan_t *c, uint32_t v);
