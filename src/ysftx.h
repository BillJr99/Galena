// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: YSF DN transmit on the physical layer
#pragma once
#include <stdint.h>
typedef struct { char call[11]; uint8_t dgid; uint8_t gps; int32_t lat, lon; } ysftx_cfg_t;	// (EA7JRS: gps 1: our position in the DCH of frames 6 and 7, as Yaesu radios send theirs)
typedef struct { uint32_t frames, voice, silence; } ysftx_stats_t;
extern ysftx_stats_t ysftx_stats;
void ysftx_start(const ysftx_cfg_t *c);
void ysftx_pcm(const int16_t *x, int n);
void ysftx_poll(void);
void ysftx_stop(void);
int ysftx_chunk(uint8_t out[36]);
void ysftx_wx(const ysftx_cfg_t *c, const uint8_t *unit, int len);	// a WIRES-X request (then ysftx_chunk to its end)
int ysftx_wx_req(int cmd, uint32_t arg, const char *name, uint8_t serial, uint8_t out[60]);	// 1 search, 2 connect, 3 disconnect, 4 rooms, 5 search by name
int ysftx_wx_unit(int cmd, uint32_t room, uint8_t serial, uint8_t out[20]);	// 1 search, 2 connect to room, 3 disconnect
int ysftx_wx_connect_id(const char *id, uint8_t serial, uint8_t out[20]);	// connect to a browsed room by its exact text ID
