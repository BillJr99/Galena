/* IMBE vocoder (Pavel Yazev, OP25, GPL-3.0), adapted to C for WaveX: the class's state as one set of globals */
#include <string.h>
#include "imbe_state.h"
#include "encode.h"
#include "decode.h"
IMBE_PARAM my_imbe_param;
Word16 prev_pitch, prev_prev_pitch, prev_e_p, prev_prev_e_p;
UWord32 seed ;
Word16 num_harms_prev1;
Word32 sa_prev1[NUM_HARMS_MAX + 2];
Word16 num_harms_prev2;
Word32 sa_prev2[NUM_HARMS_MAX + 2];
Word16 uv_mem[105];
UWord32 ph_mem[NUM_HARMS_MAX];
Word16 num_harms_prev3;
Word32 fund_freq_prev;
Word16 vu_dsn_prev[NUM_HARMS_MAX];
Word16 sa_prev3[NUM_HARMS_MAX];
Word32 th_max;
Word16 v_uv_dsn[NUM_BANDS_MAX];
Word16 wr_array[FFTLENGTH / 2 + 1];
Word16 wi_array[FFTLENGTH / 2 + 1];
Word16 pitch_est_buf[PITCH_EST_BUF_SIZE];
Word16 pitch_ref_buf[PITCH_EST_BUF_SIZE];
Word32 dc_rmv_mem;
Cmplx16 fft_buf[FFTLENGTH];
Word16 pe_lpf_mem[PE_LPF_ORD];
float d_gain_adjust;

void imbe_init(void)
{
	prev_pitch = prev_prev_pitch = prev_e_p = prev_prev_e_p = 0;
	seed = 1; num_harms_prev1 = num_harms_prev2 = num_harms_prev3 = 0;
	fund_freq_prev = 0; th_max = 0; dc_rmv_mem = 0; d_gain_adjust = 0;
	memset(wr_array, 0, sizeof wr_array); memset(wi_array, 0, sizeof wi_array);
	memset(pitch_est_buf, 0, sizeof pitch_est_buf); memset(pitch_ref_buf, 0, sizeof pitch_ref_buf);
	memset(pe_lpf_mem, 0, sizeof pe_lpf_mem); memset(fft_buf, 0, sizeof fft_buf);
	memset(sa_prev1, 0, sizeof sa_prev1); memset(sa_prev2, 0, sizeof sa_prev2); memset(uv_mem, 0, sizeof uv_mem);
	memset(ph_mem, 0, sizeof ph_mem); memset(vu_dsn_prev, 0, sizeof vu_dsn_prev); memset(sa_prev3, 0, sizeof sa_prev3);
	memset(v_uv_dsn, 0, sizeof v_uv_dsn); memset(&my_imbe_param, 0, sizeof my_imbe_param);
	decode_init(&my_imbe_param);
	encode_init();
}
void imbe_encode(int16_t *frame_vector, int16_t *snd) { encode(&my_imbe_param, frame_vector, snd); }
void imbe_decode(int16_t *frame_vector, int16_t *snd) { decode(&my_imbe_param, frame_vector, snd); }
