// SPDX-License-Identifier: GPL-3.0-or-later
// Draw before the rings and stations. The road coordinates are metres from the extract centre.
#include "aprs_roads.inc"

static void highway_segment(int x, int y, int end_x, int end_y)
{
	if ((x < -MAP_R && end_x < -MAP_R) || (x > MAP_R && end_x > MAP_R) ||
	    (y < -MAP_R && end_y < -MAP_R) || (y > MAP_R && end_y > MAP_R)) return;
	int dx = end_x - x, dy = end_y - y;
	int steps = dx < 0 ? -dx : dx;
	if (steps < dy) steps = dy;
	if (steps < -dy) steps = -dy;
	for (int k = 0; k <= steps; k++) {
		int xx = x + (steps ? dx * k / steps : 0);
		int yy = y + (steps ? dy * k / steps : 0);
		if (xx * xx + yy * yy < MAP_R * MAP_R)
			gfx_fill(MAP_CX + xx, MAP_CY + yy, 1, 1, C_GROUP);
	}
}

static int aprs_highways(int32_t lat, int32_t lon, int km)
{
#ifdef GALENA_SIM
	extern int sim_no_roads;
	if (sim_no_roads) return 0;
#endif
	if (km != 1 || aprs_map_team) return 0;
	// Keep the entire 1 km view within the extract, including at its corners.
	int de = geo_lon_diff_e5(lon, ROAD_LON), dn = lat - ROAD_LAT;
	if (de < -34300 || de > 34300 || dn < -26500 || dn > 26500) return 0;
	int east = (int)(de * ROAD_EAST_M), north = (int)(dn * ROAD_NORTH_M);
	for (unsigned i = 0; i < sizeof road_paths / sizeof road_paths[0]; i++) {
		int start = road_paths[i][0], n = road_paths[i][1];
		int px = 0, py = 0;
		for (int j = start; j < start + n; j++) {
			int x = (road_xy[j][0] - east) * MAP_R / 1000;
			int y = (north - road_xy[j][1]) * MAP_R / 1000;
			if (j != start) highway_segment(px, py, x, y);
			px = x;
			py = y;
		}
	}
	return 1;
}
