// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: DMR voice privacy with your own keys. The keystream goes onto each AMBE+2 frame's 49 parameter bits.
//   Moto Basic (key 1-255), Anytone/Baofeng 16-bit Basic, Moto Enhanced (ARC4, 40-bit key), AES-128 and AES-256
//   (the DMRA scheme: a PI header with algorithm, key ID and a 32-bit MI; OFB, first block skipped, 7 bytes a frame)
#pragma once
#include <stdint.h>
enum { PRIV_OFF, PRIV_BASIC, PRIV_ANYTONE, PRIV_EP, PRIV_AES128, PRIV_AES256, PRIV_N };
extern const char *const priv_names[PRIV_N];
void crypt_set(int type, uint16_t basic_key, uint8_t key_id, const uint8_t key[32], int tx);
int crypt_type(void);
int crypt_tx_on(void);				// our transmissions are encrypted
// receive
void crypt_rx_call(int lc_private);		// a voice LC (header or late entry): a new call
void crypt_rx_new(int lc_private);		// 1.1.2: a voice LC header: a new call, clear until its PI header
void crypt_rx_pi(const volatile uint8_t *pi);	// a PI header
void crypt_rx_burst_a(uint32_t ms);		// burst A heard at this time (the superframe count)
int crypt_rx_frame(uint8_t bits[49], int burst, int f);	// 1 played (decrypted or clear), 0 can't: play silence
int crypt_rx_state(void);			// 0 clear, 1 decrypting, 2 encrypted without our key
// transmit
uint8_t crypt_tx_begin(uint32_t seed, uint8_t pi[10], uint32_t dst);	// 1 if a PI header goes out (pi filled)
void crypt_tx_frame(uint8_t bits[49], int sf, int fi);	// fi 0..17 in superframe sf
void crypt_tx_late(uint8_t *frame27, int sf, int vi);	// the next MI in burst vi's LSBs (AES / EP)
// for tests
void aes_init(const uint8_t *key, int bits);
void aes_block(const uint8_t in[16], uint8_t out[16]);
