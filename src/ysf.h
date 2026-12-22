// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: Yaesu System Fusion receive (DN and VW voice, callsigns, DG-ID)
#pragma once
#include <stdint.h>
typedef struct {
	uint32_t frames, voice, bad, ids;
	uint8_t active, fi, fn, ft, dt, dgid;
	char src[11], dst[11];
	// WIRES-X: the last answer from the node (YSFGateway / a WIRES-X node), from a Data FR transmission
	uint32_t wx_seq, wx_node_id, wx_room; uint8_t wx_cmd, wx_status;	// status 0 offline, 1 busy, 2 not linked, 3 linked
	char wx_node[11], wx_name[17];
	// EA7JRS: the GPS position a Yaesu radio sent in this transmission (ysf_gps.c): gps_seq counts them
	uint32_t gps_seq;
	int32_t gps_lat, gps_lon; const char *gps_radio;
} ysf_state_t;
extern ysf_state_t ysf;
void ysf_start(void);
void ysf_samples(const int16_t *x, int n);
void ysf_poll(void);
