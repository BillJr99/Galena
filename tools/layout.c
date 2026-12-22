// prints saved_t's layout for the PC page (tools/make_flasher.py)
#include <stdio.h>
#include <stddef.h>
#include "settings.h"
saved_t saved;
int main(void)
{
	printf("{\"size\":%zu,\"mem\":%zu,\"memsz\":%zu,\"nmem\":%d,\"call\":%zu,\"ssid\":%zu,\"beacon\":%zu,\"dmr_id\":%zu,"
	       "\"nxdn_id\":%zu,\"nxdn_tg\":%zu,\"nxdn_ran\":%zu,\"x\":%zu,"
	       "\"m_rx\":%zu,\"m_tx\":%zu,\"m_rxt\":%zu,\"m_txt\":%zu,\"m_wide\":%zu,\"m_used\":%zu}",
	       sizeof(saved_t), offsetof(saved_t, mem), sizeof(mem_t), NMEM, offsetof(saved_t, call), offsetof(saved_t, ssid),
	       offsetof(saved_t, beacon), offsetof(saved_t, dmr_id), offsetof(saved_t, nxdn_id), offsetof(saved_t, nxdn_tg),
	       offsetof(saved_t, nxdn_ran), offsetof(saved_t, x), offsetof(mem_t, rx), offsetof(mem_t, tx),
	       offsetof(mem_t, rx_tone), offsetof(mem_t, tx_tone), offsetof(mem_t, wide), offsetof(mem_t, used));
	return 0;
}
