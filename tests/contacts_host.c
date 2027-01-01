// Host test of your DMR contacts (src/contacts.c) on a RAM flash: add, sort, change, find, delete, the ID limit,
// a full list, a duplicate ID, a 12-character name with no end byte, a damaged sector, WaveX's own single-sector
// list, and a write cut off after the erase (the other sector keeps the last good list).
// Build: gcc -O1 -Isrc -o build/contacts_host tests/contacts_host.c src/contacts.c && ./contacts_host
#include <stdio.h>
#include <string.h>
#include "contacts.h"
#include "flash.h"

static unsigned char mem[2][4096];
static int cut;				// a write that loses power after the erase
uint8_t port_sect[4096];
static int sector(uint32_t a) { return a >= FLASH_CONTACTS && a < FLASH_CONTACTS + 4096 ? 0 : a >= FLASH_CONTACTS2 && a < FLASH_CONTACTS2 + 4096 ? 1 : -1; }
static uint32_t sector_base(int s) { return s ? FLASH_CONTACTS2 : FLASH_CONTACTS; }
// clear a sector's seq/check, as WaveX's write_back left it (bytes 9-15 zero, byte 8 the seeded flag)
static void sec_force_wavex(void)
{
	for (int s = 0; s < 2; s++) if (!memcmp(mem[s], "WXCT", 4)) { memset(mem[s] + 8, 0, 8); mem[s][8] = 0; }
}
int flash_read(uint32_t a, void *b, uint32_t n)
{
	int s = sector(a);
	if (s < 0 || n > 4096 || a + n > sector_base(s) + 4096) return 0;
	memcpy(b, mem[s] + (a - sector_base(s)), n);
	return 1;
}
int flash_save(uint32_t a, const void *b, uint32_t n)
{
	int s = sector(a);
	if (s < 0 || n != 4096 || a != sector_base(s)) return 0;
	if (cut) { memset(mem[s], 0xFF, 4096); return 0; }	// erased, then the power went
	memcpy(mem[s], b, 4096);
	return 1;
}

static int fails, checks;
#define CHECK(c, what) do { checks++; if (!(c)) { fails++; printf("FAIL %s\n", what); } } while (0)
static contact_t mk(const char *n, uint32_t id, int p) { contact_t c; memset(&c, 0, sizeof c); strncpy(c.name, n, CT_NAME); c.id = id; c.priv = (uint8_t)p; return c; }
static const char *name_at(int i) { static contact_t c; return contacts_get(i, &c) ? c.name : "?"; }

int main(void)
{
	memset(mem, 0xFF, sizeof mem);
	CHECK(contacts_count() == 0, "two erased sectors: no contacts");
	contact_t c = mk("JOSE", 2431111, 1);
	CHECK(contacts_put(-1, &c) == 0, "the first one goes in at 0");
	c = mk("ANA", 214, 0); CHECK(contacts_put(-1, &c) == 0, "ANA sorts before JOSE");
	c = mk("bea", 2142, 0); CHECK(contacts_put(-1, &c) == 1, "lower-case bea sorts as BEA, between them");
	CHECK(contacts_count() == 3 && !strcmp(name_at(0), "ANA") && !strcmp(name_at(1), "bea") && !strcmp(name_at(2), "JOSE"), "the order ANA, bea, JOSE");
	contact_t f; CHECK(contacts_find(2431111, &f) == 2 && f.priv && !strcmp(f.name, "JOSE"), "find JOSE by his ID");
	CHECK(contacts_find(999, 0) == -1, "an unknown ID: not found");
	c = mk("ZOE", 2431111, 1); CHECK(contacts_put(2, &c) == 2, "JOSE renamed ZOE stays last");
	CHECK(contacts_find(2431111, &f) == 2 && !strcmp(f.name, "ZOE"), "find sees the new name (cache cleared)");
	c = mk("AAA", 1, 0); CHECK(contacts_put(2, &c) == 0, "ZOE renamed AAA moves first");
	CHECK(contacts_count() == 3, "a change adds nothing");
	c = mk("DUP", 214, 1); CHECK(contacts_put(-1, &c) == -2, "a duplicate ID at another place is refused");
	c = mk("BIG", CT_ID_MAX, 1); CHECK(contacts_put(-1, &c) >= 0, "16777215 is taken");
	c = mk("TOOBIG", CT_ID_MAX + 1, 1); CHECK(contacts_put(-1, &c) == -1, "16777216 is refused");
	c = mk("ZERO", 0, 1); CHECK(contacts_put(-1, &c) == -1, "ID 0 is refused");
	c = mk("123456789012", 3999, 1); CHECK(contacts_put(-1, &c) >= 0, "a 12-character name goes in");
	{ contact_t g; int at = contacts_find(3999, &g); CHECK(at >= 0 && !strcmp(g.name, "123456789012"), "a 12-character name reads back with no end byte"); }
	c = mk("A\001B", 4242, 0); CHECK(contacts_put(-1, &c) >= 0, "an odd-byte name goes in");
	{ contact_t g; CHECK(contacts_find(4242, &g) && !strcmp(g.name, "A?B"), "an odd-byte name reads as ?"); }
	CHECK(contacts_del(0) && contacts_count() > 0 && strcmp(name_at(0), "ANA"), "delete the first");
	contacts_reload(); CHECK(contacts_count() > 0, "read again from the flash");
	// a write cut off after the erase: the sector in use is untouched, so the list survives
	{ int before = contacts_count(); cut = 1; c = mk("LOST", 555001, 1); CHECK(contacts_put(-1, &c) == -1, "a cut-off write reports failure");
	  cut = 0; contacts_reload(); CHECK(contacts_count() == before, "a write cut off after the erase keeps the old list"); }
	for (int i = contacts_count(); i < CT_MAX; i++) { char n[13]; snprintf(n, sizeof n, "N%03d", i); c = mk(n, 3000000u + (uint32_t)i, 1); contacts_put(-1, &c); }
	CHECK(contacts_count() == CT_MAX, "255 fit");
	c = mk("ONEMORE", 3999999, 1); CHECK(contacts_put(-1, &c) == -1 && contacts_count() == CT_MAX, "the 256th is refused");
	c = mk("CHANGED", 3999999, 1); CHECK(contacts_put(5, &c) >= 0 && contacts_count() == CT_MAX, "a change in a full list still works");
	{	// the built-in talk groups: put in once, into a list that has some already; deleted ones stay deleted
		static const ct_default_t d[] = { { 91, "Worldwide" }, { 214, "Spain" }, { 9, "Local" } };
		memset(mem, 0xFF, sizeof mem); contacts_reload();
		c = mk("ANA", 214, 0); contacts_put(-1, &c);
		sec_force_wavex();	// as a list made before this (no flag, WaveX's own header)
		contacts_reload();
		CHECK(contacts_seed(d, 3) && contacts_count() == 3, "seeded: 91 and 9 added, 214 was there");
		CHECK(!strcmp(name_at(0), "ANA") && !strcmp(name_at(1), "Local") && !strcmp(name_at(2), "Worldwide"), "seeded in name order");
		CHECK(contacts_del(2) && contacts_count() == 2, "Worldwide deleted");
		CHECK(!contacts_seed(d, 3) && contacts_count() == 2, "not put back at the next start");
	}
	{	// WaveX's own single-sector list at FLASH_CONTACTS still loads
		memset(mem, 0xFF, sizeof mem);
		uint8_t *s = mem[0];
		memcpy(s, "WXCT", 4); s[4] = 2; s[5] = 0; s[6] = 16; s[7] = 0; s[8] = 1;	// WaveX: bytes 9-15 zero
		memset(s + 9, 0, 7);
		memcpy(s + 16 + 4, "ANA", 3); s[16 + 0] = 214; s[16 + 1] = 0; s[16 + 2] = 0; s[16 + 3] = 0;
		memcpy(s + 32 + 4, "JOSE", 4); s[32 + 0] = 0x87; s[32 + 1] = 0x18; s[32 + 2] = 0x25; s[32 + 3] = 1;	// 2431111, private
		contacts_reload();
		CHECK(contacts_count() == 2 && !strcmp(name_at(0), "ANA") && !strcmp(name_at(1), "JOSE"), "WaveX's own list loads");
		CHECK(contacts_find(2431111, &f) == 1 && f.priv, "WaveX's JOSE is private");
	}
	{	// H1: NUL ends the name, so a shorter prefix sorts before a longer one (A before A1)
		memset(mem, 0xFF, sizeof mem); contacts_reload();
		c = mk("A1", 2, 0); CHECK(contacts_put(-1, &c) == 0, "A1 goes in");
		c = mk("A", 1, 0); CHECK(contacts_put(-1, &c) == 0, "A goes in");
		CHECK(contacts_count() == 2 && !strcmp(name_at(0), "A") && !strcmp(name_at(1), "A1"), "A sorts before A1 (NUL is the end)");
		c = mk("A-1", 3, 0); CHECK(contacts_put(-1, &c) == 1, "A-1 goes between A and A1");
		CHECK(!strcmp(name_at(0), "A") && !strcmp(name_at(1), "A-1") && !strcmp(name_at(2), "A1"), "A, A-1, A1");
		char full[CT_NAME + 1]; memset(full, 'A', CT_NAME); full[CT_NAME] = 0;
		c = mk(full, 4, 0); CHECK(contacts_put(-1, &c) == 3, "a full-length name goes in");
		CHECK(!strcmp(name_at(3), full), "a full-length name reads back");
	}
	{	// a damaged sector is an empty list, not a crash
		memset(mem[0], 0xA5, 4096); memset(mem[1], 0x5A, 4096); contacts_reload();
		CHECK(contacts_count() == 0, "two damaged sectors: an empty list");
		contact_t x; CHECK(!contacts_get(0, &x) && contacts_find(214, &x) == -1, "a damaged sector answers nothing");
	}
	printf("contacts_host: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
