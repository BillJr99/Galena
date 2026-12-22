// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "radio.h"
typedef struct { chan_t c; int32_t lat_e5, lon_e5; } rpt_t;
extern const rpt_t rpt[];
extern const int nrpt;
