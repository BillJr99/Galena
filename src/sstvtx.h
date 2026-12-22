// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: SSTV transmit (1.5). A picture as a list of tones, as the SSTV standards have them (the VIS code, then
// line by line): Robot 36 / 72, Martin M1 / M2, Scottie S1 / S2. The picture is the start-up picture in the data flash
// (whole, with bars at the sides, or filling the frame) or a test card, with your callsign in a bar along the bottom;
// it is made a line at a time as it is sent (there is no room for the picture in RAM). The SSTV app (sstvtx.inc) keys
// the radio and plays the tones.
#pragma once
#include <stdint.h>
#include "gfx.h"

enum { SSTVTX_ROBOT36, SSTVTX_MARTIN1, SSTVTX_SCOTTIE1, SSTVTX_MARTIN2, SSTVTX_SCOTTIE2, SSTVTX_ROBOT72, SSTVTX_NMODES };
enum { SSTVTX_WHOLE, SSTVTX_FILL, SSTVTX_CARD, SSTVTX_NPICS };	// the start-up picture whole or filling the frame, a test card
#define SSTVTX_W 320			// pixels a line
#define SSTVTX_BAR 24			// the callsign's bar: the frame's last lines
const char *sstvtx_name(int mode);
int sstvtx_lines(int mode);		// the frame's lines: 240 (Robot) or 256
uint32_t sstvtx_ms(int mode);		// the time it takes on the air: the leader, the VIS code and the picture
int sstvtx_have_picture(void);		// a start-up picture is stored (240 x 320, the PC page's "WXBI")
// what is sent: the mode, the picture (SSTVTX_WHOLE ...), your callsign; the fonts for the callsign and the test card
void sstvtx_setup(int mode, int pic, const char *call, const font_t *label, const font_t *title);
const uint16_t *sstvtx_row(int y);	// line y of the frame, 320 pixels (RGB565), valid until the next call (not while sending)
const uint16_t *sstvtx_row_w(int y, int w);	// the same squeezed to w pixels (the screen's preview)
// sending: sstvtx_start(), then sstvtx_next() for each tone until it returns 0. A line of the picture is made in the
// call after a sync pulse's tone (so the caller sets that tone first, and the time it takes is inside the pulse)
typedef struct { uint16_t hz; uint8_t sync; int16_t line; uint32_t ns; } sstvtx_tone_t;	// line: -1 the VIS code
void sstvtx_start(void);
int sstvtx_next(sstvtx_tone_t *t);
uint32_t sstvtx_ticks(uint32_t ns, uint32_t *rem);	// a tone's length in 84 MHz timer ticks, the fraction carried in *rem (0 at the start)
