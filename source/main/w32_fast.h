#pragma once
#include "wide32_dsp.h"
void w32f_score_channels(const float *power, unsigned rate, unsigned lo_mhz, unsigned span_khz, w32_candidate_t out[32]);
#include <stdint.h>
void w32f_coarse_multi(const uint32_t *raw, unsigned count, unsigned rate, const int *offset, unsigned nc,
                       int8_t *const *iq, unsigned capacity, int16_t *workspace, unsigned *outn);
void w32f_prep(const uint32_t *w, unsigned n, const float *hann, float *fft);
void w32f_bitrev(float *d, unsigned N);
void w32f_mixed_init(void);
void w32f_prep_split(const uint32_t *w, unsigned n, const float *hann, float *E, float *O);
void w32f_combine_maxhold(const float *E, const float *O, unsigned h, float *power);
