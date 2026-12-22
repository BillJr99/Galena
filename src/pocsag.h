// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: POCSAG pager decoding (512, 1200 and 2400 baud) from the flat discriminator audio; the page list FLEX (flex.c) shares
#pragma once
#include <stdint.h>
#define NPAGERMSG 12
#define PAGER_TXT 201	// a text and its end: POCSAG gives 52 characters, P2000 (FLEX) up to 200; was 53
typedef struct { uint32_t ric; uint8_t func, numeric, hour, minute, baud; char text[PAGER_TXT]; } page_t;
extern page_t pages[NPAGERMSG];
extern int npages;
extern uint32_t pocsag_syncs;
void pocsag_samples(const int16_t *s, int n);
int pocsag_new(void);
extern uint32_t pager_seq;		// counts every page added (POCSAG or FLEX): the UI wakes the screen and chimes on a change
void pager_add(uint32_t ric, uint8_t func, uint8_t numeric, uint8_t baud, const char *text);	// baud: hundreds (5 is 512, 16 is FLEX 1600)
uint32_t pocsag_syn(uint32_t w);	// BCH (31,21) remainder of a code word, 0 when it is one
int pocsag_bch_ok(uint32_t w);	// code word and even parity
extern uint32_t pager_pfx; extern uint8_t pager_pfxn;	// the capcode filter: the first pager_pfxn digits of the 7-digit capcode (0 digits: all)
int pager_match(uint32_t ric);
extern uint8_t pager_mode;	// Settings > Pager mode: 0 POCSAG and FLEX, 1 POCSAG only, 2 FLEX only
int pocsag_busy(void);		// a decoder is inside a transmission (synced)
