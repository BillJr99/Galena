// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the programming cable's serial port (UART0, 115200 8N1) while WaveX runs. One of three jobs
// (Settings > Cable port, saved.x[101]):
//   0 PC link: the WaveX PC page (settings, channels, keys, the boot screen) - request and answer, the PC asks
//   1 Hotspot: the MMDVM modem protocol for MMDVMHost / Pi-Star / WPSD (DMR, simplex, timeslot 2)
//   2 KISS TNC: APRS packets heard go to the PC as KISS frames (an iGate or map program), frames from it are sent
// The cable's RX line is the PTT line too: while the PC talks, PTT is ignored (port_ptt_masked), and the radio
// answers only after the line has been quiet a few ms (both ends sending at once can latch the pad).
#pragma once
#include <stdint.h>
enum { PORT_PC, PORT_HOTSPOT, PORT_KISS, PORT_CAT, PORT_NMEA, PORT_NET, PORT_N };	// NET: PPP, the radio at 10.73.0.1 (net.h)	// NMEA: the GPS sentences out (maps, APRS programs)	// CAT: Kenwood TS-2000 style commands (hamlib, flrig)
// a PC settings session with no command for this long is ended (the cable was pulled)
#define PORT_SESSION_TIMEOUT_MS 30000u
extern const char *const port_names[PORT_N];
void port_init(void);
void port_poll(void);			// every main loop pass
int port_mode(void);
void port_set_mode(int m);
int port_ptt_masked(void);		// a byte from the PC in the last 200 ms: the PTT line is serial data
int port_line_busy(void);		// the computer is sending right now (3 ms)
int port_getc(void);			// -1 none (for the hotspot)
void port_write(const uint8_t *p, int n);	// waits for a quiet line, then sends
void port_kiss_ax25(const uint8_t *frame, int n);	// a heard APRS frame (address field on), KISS mode only
uint32_t port_rx_count(void);
uint32_t port_frames_ok(void);		// 1.1.2: PC frames taken
uint32_t port_errors(void);		// 1.1.2: frames with a bad checksum, and line errors (overrun, framing, break)
// the boot screen in the data flash: "WXBI", width, height, then RGB565 rows (low byte first)
#define BOOT_IMG_ADDR 0x720000u
int boot_screen(void);
const char *port_clone(void);
// the CAT's state (src/cat.inc), for rigctld too (net.c): VFO A and B, split, tones in 0.1 Hz, mode as TS-2000's MD
uint32_t cat_get(int which);		// 0 the VFO received on, 1 A, 2 B
int cat_set_hz(int which, uint32_t hz);	// 0 if out of range
int cat_split(int on);			// < 0 reads
int cat_vfo(int b);			// < 0 reads; 1 = B
uint16_t cat_tone(int rx, int set, uint16_t t);
int cat_md(int set);			// 4 FM, 2 USB, 5 AM; < 0 reads
void port_nmea(char c);			// a character from the GPS (sent on, whole lines, in NMEA mode)		// settings and channels to another WaveX DM-32 on the cable: "" done, else why not			// shows it if one is stored (main, before the UI)
