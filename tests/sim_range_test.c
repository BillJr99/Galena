/* The simulator's flash range tests must not overflow: `a + n` wrapped and let a wild
 * address reach memcpy (sweep item 1). Build: gcc -Isrc tests/sim_range_test.c sim/sim_hw.c */
#include <assert.h>
#include <stdint.h>

#include "../src/settings.h"
#include "../src/ui.h"

/* defined in sim/sim_hw.c */
saved_t saved;
radio_view_t rv;

extern int sim_ch_hit(uint32_t a, uint32_t n);
int radio_tx_listen_only(void) { return 0; }	// F1: sim_hw's guard has no trunking state here

int main(void)
{
    /* the old check admitted 0xFFFFFF00 + 0x200 because the sum wrapped to 0x100 */
    assert(!sim_ch_hit(0xFFFFFF00u, 0x200));
    assert(!sim_ch_hit(0xFB0000u, 1));
    assert(!sim_ch_hit(0xF80000u, 0x40000u));
    /* the real range still works */
    assert(sim_ch_hit(0xF80000u, 0x30000u));
    assert(sim_ch_hit(0xFAFFF0u, 0x10u));
    return 0;
}
