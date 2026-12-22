// what p25.c needs around its code word decoder, for conceal_test
#include <stdint.h>
uint32_t board_ticks(void) { return 0; }
void voice_out(const int16_t *p) { (void)p; } int voice_room(void) { return 0; } void voice_idle_check(void) {}
void imbe_decode(const int16_t *f, int16_t *p) { (void)f; (void)p; } void imbe_init(void) {}
void fsk4_start(const void *c) { (void)c; } void fsk4_samples(const int16_t *x, int n) { (void)x; (void)n; } int fsk4_locked(void) { return 0; }
void fsk4_next_ok(void) {} uint32_t rf_rx_max(void) { return 0; }
const uint8_t *fsk4_rel_of(const int8_t *s) { (void)s; return 0; }	// (EA7JRS: the soft decoding; not reached here)
