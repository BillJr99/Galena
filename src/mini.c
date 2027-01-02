// SPDX-License-Identifier: GPL-3.0-or-later
#include "mini.h"
// Only in the freestanding builds (the radio, the web emulator). The simulator and the tests on the PC link this file
// too, where the C library is there already and these would replace its functions: this printf swallowed every result
// the tests print, and gcc -O2 turns the memset loop below into a call to memset, itself, which never returns (a test
// hung). Ubuntu's gcc hid both: its default _FORTIFY_SOURCE sends the callers to glibc's __printf_chk / __memset_chk.
#if !__STDC_HOSTED__
void *memset(void *d, int c, size_t n) { unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }
void *memmove(void *d, const void *s, size_t n)
{
	unsigned char *p = d; const unsigned char *q = s;
	if (p < q) while (n--) *p++ = *q++; else { p += n; q += n; while (n--) *--p = *--q; }
	return d;
}
int memcmp(const void *a, const void *b, size_t n)
{
	const unsigned char *p = a, *q = b;
	for (; n--; p++, q++) if (*p != *q) return *p - *q;
	return 0;
}
size_t strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
char *strcpy(char *d, const char *s) { char *r = d; while ((*d++ = *s++)) {} return r; }
int strcmp(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return (unsigned char)*a - (unsigned char)*b; }
char *strncpy(char *d, const char *s, size_t n) { size_t i = 0; for (; i < n && s[i]; i++) d[i] = s[i]; for (; i < n; i++) d[i] = 0; return d; }
// For the IMBE vocoder's error paths (division by zero checks): nothing to print on the radio
int printf(const char *fmt, ...) { (void)fmt; return 0; }
void abort(void) { for (;;) {} }
#endif
