// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 GPS: NMEA from the radio's GPS module (UART1, 9600 baud).
// APRS+ changes: Copyright (C) 2026 Manuel - EA7JRS (fix quality, satellites used, fix that expires, last position)
#pragma once
#include <stdint.h>

#define GPS_MAX_SATS 32

// sys: 0 GPS, 1 GLONASS, 2 BeiDou, 3 Galileo, 4 other (SBAS, QZSS), and GPS_SAT_USED when it is part of the fix
typedef struct { uint8_t prn, elev, snr, sys; uint16_t az; uint8_t ttl; } gps_sat_t;
#define GPS_SAT_USED 0x80
#define GPS_SYS(s) ((s)->sys & 7)

typedef struct {
	uint8_t fix;			// 0 none, 1 2D/3D fix
	uint8_t used;			// satellites used in the fix
	uint8_t in_view;		// satellites seen (all systems)
	int32_t lat_e5, lon_e5;		// degrees x 100000, + north / + east
	int32_t alt_dm;			// altitude, decimetres
	uint16_t speed_kmh10;		// km/h x 10
	uint16_t course10;		// degrees x 10
	uint8_t hour, minute, second;	// UTC
	uint8_t day, month, year;	// UTC, year since 2000
	uint8_t have_time;
	uint8_t nsat;
	gps_sat_t sat[GPS_MAX_SATS];
	uint32_t sentences;		// good sentences parsed
	// APRS+
	uint8_t mode;			// from GSA: 0 not told, 1 no fix, 2 2D, 3 3D
	uint8_t quality;		// from GGA: 0 none, 1 GPS, 2 differential (SBAS), 4 / 5 RTK, 6 estimated
	uint8_t alt_ok;			// the altitude is from a 3D fix
	uint8_t had_fix;		// there has been a fix since power on: lat_e5 / lon_e5 are the last one
	// The clock. The radio has none of its own: the time comes from the GPS, and now it keeps running by itself
	// when the GPS stops giving it (it froze), and can come from APRS stations heard, the radio's own battery-backed
	// clock (RTC) at power-on, or be typed when there is no GPS
	uint8_t tod_ok;			// hour / minute / second are a time (have_time: the date too)
	uint8_t time_src;		// GPS_TIME_NONE / GPS / APRS / HAND / RTC / RDS
	uint32_t time_age_s;		// seconds since it was last set by its source
	uint8_t have_course;		// course10 is a real one (it has moved since power on)
	uint16_t hdop10, pdop10;	// dilution of precision x 10, 0 not told
	uint32_t age_s;			// seconds since the last fix (0 with a fix)
	// EA7JRS (Copyright (C) 2026 Manuel - EA7JRS): the heading for the compass, steadier at low speed; the position
	// averaged while standing still; fixes that jump further than the speed allows left out
	uint16_t hdg10;			// the heading shown (degrees x 10), filtered
	uint8_t hdg_conf;		// 0 none yet, 1 from the movement (low speed: about 15 degrees), 2 the GPS course (moving)
	uint8_t hdg_live;		// the heading is from now (not the last movement's)
	uint16_t avg_n;			// fixes averaged while standing still (0 moving)
	int32_t avg_la, avg_lo;		// their mean (1e-5 degrees)
	uint16_t jumps;			// fixes left out since power on (a jump the speed can't explain)
} gps_t;

extern gps_t gps;

void gps_byte(char c);		// feed one received character
void gps_power(int on);
void gps_poll(void);		// read whatever the module has sent
enum { GPS_TIME_NONE, GPS_TIME_GPS, GPS_TIME_APRS, GPS_TIME_HAND, GPS_TIME_RTC, GPS_TIME_RDS };	// (RTC: only at power-on, before any other, Eric, PR #157; RDS: WaveX 1.7 (EA7JRS), the clock time of an FM station)
// A time from somewhere else, UTC. year 0: no date (the time of day only). From APRS or an RDS clock time it is only
// taken while the GPS has given none (and a typed one stays until the GPS speaks). 1 taken.
int gps_set_time(int src, int year, int month, int day, int hour, int minute, int second);
void gps_tick(uint32_t ms);	// APRS+: the fix expires when the module stops sending it
int gps_best(int32_t *la, int32_t *lo);	// EA7JRS: the position to keep (the average when standing still a while); 0 none
int gps_error_m(void);			// EA7JRS: the position's likely error in metres from the HDOP (0 not known)
int gps_good(void);		// APRS+: a fix good enough to send (3D or 2D, HDOP 5 or better when it is told)
