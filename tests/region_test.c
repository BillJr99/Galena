// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: the IARU region of a place and the bands of each region.
#include <stdio.h>
#include "../src/region.h"
static int checks, fails;
static void at(const char *name, double lat, double lon, int want)
{
	int r = region_of((int32_t)(lat * 1e5), (int32_t)(lon * 1e5));
	checks++; if (r != want) { fails++; printf("FAIL %s: region %d, want %d\n", name, r, want); }
}
#define CHECK(c, what) do { checks++; if (!(c)) { fails++; printf("FAIL %s\n", what); } } while (0)
int main(void)
{
	at("Madrid", 40.42, -3.70, 1); at("Rota", 36.62, -6.36, 1); at("London", 51.5, -0.1, 1); at("Reykjavik", 64.15, -21.94, 1);
	at("Ponta Delgada", 37.74, -25.67, 1); at("Las Palmas", 28.1, -15.4, 1); at("Praia", 14.93, -23.51, 1); at("Jan Mayen", 71.0, -8.5, 1);
	at("Ascension", -7.95, -14.36, 1); at("Tristan da Cunha", -37.1, -12.3, 1); at("Cape Town", -33.9, 18.4, 1); at("Cairo", 30.0, 31.2, 1);
	at("Moscow", 55.75, 37.6, 1); at("Dubai", 25.2, 55.3, 1); at("Muscat", 23.6, 58.4, 1); at("Baghdad", 33.3, 44.4, 1);
	at("Tashkent", 41.3, 69.2, 1); at("Dushanbe", 38.56, 68.79, 1); at("Ashgabat", 37.95, 58.38, 1); at("Almaty", 43.2, 76.9, 1);
	at("Ulaanbaatar", 47.9, 106.9, 1); at("Novosibirsk", 55.0, 82.9, 1); at("Vladivostok", 43.1, 131.9, 1); at("Petropavlovsk", 53.0, 158.65, 1);
	at("Anadyr", 64.73, 177.5, 1); at("Uelen", 66.16, -169.8, 1);
	at("New York", 40.71, -74.0, 2); at("Los Angeles", 34.05, -118.24, 2); at("Honolulu", 21.3, -157.86, 2); at("Anchorage", 61.2, -149.9, 2);
	at("Nome", 64.5, -165.4, 2); at("Attu", 52.9, 173.1, 2); at("Nuuk", 64.18, -51.7, 2); at("Ittoqqortoormiit", 70.48, -21.96, 2);
	at("St. John's", 47.56, -52.71, 2); at("Bermuda", 32.3, -64.8, 2); at("Mexico City", 19.4, -99.1, 2); at("Recife", -8.05, -34.9, 2);
	at("Fernando de Noronha", -3.85, -32.42, 2); at("Buenos Aires", -34.6, -58.4, 2); at("Stanley", -51.7, -57.85, 2); at("Easter Island", -27.1, -109.4, 2);
	at("Galapagos", -0.74, -90.3, 2);
	at("Tokyo", 35.68, 139.76, 3); at("Sapporo", 43.06, 141.35, 3); at("Seoul", 37.57, 126.98, 3); at("Beijing", 39.9, 116.4, 3);
	at("Shanghai", 31.2, 121.5, 3); at("Delhi", 28.6, 77.2, 3); at("Karachi", 24.86, 67.0, 3); at("Bangkok", 13.75, 100.5, 3);
	at("Jakarta", -6.2, 106.8, 3); at("Perth", -31.95, 115.86, 3); at("Sydney", -33.87, 151.2, 3); at("Auckland", -36.85, 174.76, 3);
	at("Suva", -18.14, 178.44, 3); at("Papeete", -17.54, -149.57, 3); at("Apia", -13.83, -171.76, 3); at("Guam", 13.44, 144.79, 3);
	// where the border is not a line the narrower plan (1) is the answer, though these are Region 3 on paper
	at("Tehran (cautious)", 35.7, 51.4, 1); at("Kabul", 34.5, 69.2, 3); at("Harbin (cautious)", 45.8, 126.5, 1); at("Urumqi (cautious)", 43.8, 87.6, 1);
	// the bands
	CHECK(region_ham(1, 144800000) && region_ham(1, 145825000) && region_ham(1, 146000000) && !region_ham(1, 146520000), "Region 1: 144-146");
	CHECK(region_ham(1, 433500000) && !region_ham(1, 446000000) && !region_ham(1, 425000000) && !region_ham(1, 223500000), "Region 1: 430-440, no 1.25 m");
	CHECK(region_ham(2, 146520000) && region_ham(2, 223500000) && region_ham(2, 446000000) && region_ham(2, 420000000) && !region_ham(2, 148500000), "Region 2");
	CHECK(region_ham(3, 147000000) && region_ham(3, 435000000) && !region_ham(3, 445000000) && !region_ham(3, 223500000), "Region 3");
	CHECK(region_ham(0, 145825000) && !region_ham(0, 146520000) && !region_ham(0, 148500000), "unknown region: the narrower plan (144-146)");
	for (int r = 1; r <= 3; r++) CHECK(!region_ham(r, 462562500) && !region_ham(r, 151820000) && !region_ham(r, 162550000) && region_ham(r, 145825000), "no GMRS, MURS or NOAA anywhere; the satellite APRS frequency everywhere");
	printf("region_test: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
