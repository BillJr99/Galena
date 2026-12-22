/* IMBE vocoder state (was the imbe_vocoder class: one instance) */
#pragma once
#include <stdint.h>
#include "typedef.h"
#include "imbe.h"
#include "dsp_sub.h"
#include "basic_op.h"
#include "math_sub.h"
#include "encode.h"
#include "decode.h"
extern IMBE_PARAM my_imbe_param;
extern Word16 prev_pitch, prev_prev_pitch, prev_e_p, prev_prev_e_p;
extern UWord32 seed ;
extern Word16 num_harms_prev1;
extern Word32 sa_prev1[NUM_HARMS_MAX + 2];
extern Word16 num_harms_prev2;
extern Word32 sa_prev2[NUM_HARMS_MAX + 2];
extern Word16 uv_mem[105];
extern UWord32 ph_mem[NUM_HARMS_MAX];
extern Word16 num_harms_prev3;
extern Word32 fund_freq_prev;
extern Word16 vu_dsn_prev[NUM_HARMS_MAX];
extern Word16 sa_prev3[NUM_HARMS_MAX];
extern Word32 th_max;
extern Word16 v_uv_dsn[NUM_BANDS_MAX];
extern Word16 wr_array[FFTLENGTH / 2 + 1];
extern Word16 wi_array[FFTLENGTH / 2 + 1];
extern Word16 pitch_est_buf[PITCH_EST_BUF_SIZE];
extern Word16 pitch_ref_buf[PITCH_EST_BUF_SIZE];
extern Word32 dc_rmv_mem;
extern Cmplx16 fft_buf[FFTLENGTH];
extern Word16 pe_lpf_mem[PE_LPF_ORD];
extern float d_gain_adjust;

extern void idct(Word16 *in, Word16 m_lim, Word16 i_lim, Word16 *out);
extern void dct(Word16 *in, Word16 m_lim, Word16 i_lim, Word16 *out);
extern void fft_init(void);
extern void fft(Word16 *datam1, Word16 nn, Word16 isign);
extern void encode(IMBE_PARAM *imbe_param, Word16 *frame_vector, Word16 *snd);
extern void parse(int argc, char **argv);
extern void pitch_est_init(void);
/* Word32 autocorr(Word16 *sigin, Word16 shift, Word16 scale_shift); */
extern void e_p(Word16 *sigin, Word16 *res_buf);
extern void pitch_est(IMBE_PARAM *imbe_param, Word16 *frames_buf);
extern void sa_decode_init(void);
extern void sa_decode(IMBE_PARAM *imbe_param);
extern void sa_encode_init(void);
extern void sa_encode(IMBE_PARAM *imbe_param);
extern void uv_synt_init(void);
extern void uv_synt(IMBE_PARAM *imbe_param, Word16 *snd);
extern void v_synt_init(void);
extern void v_synt(IMBE_PARAM *imbe_param, Word16 *snd);
extern void pitch_ref_init(void);
/* Word16 voiced_sa_calc(Word32 num, Word16 den); */
/* Word16 unvoiced_sa_calc(Word32 num, Word16 den); */
extern void v_uv_det(IMBE_PARAM *imbe_param, Cmplx16 *fft_buf);
extern void decode_init(IMBE_PARAM *imbe_param);
extern void decode(IMBE_PARAM *imbe_param, Word16 *frame_vector, Word16 *snd);
extern void encode_init(void);

void imbe_init(void);
void imbe_encode(int16_t *frame_vector, int16_t *snd);
void imbe_decode(int16_t *frame_vector, int16_t *snd);
