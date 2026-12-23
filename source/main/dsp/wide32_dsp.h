/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#define W32_DETECT_NFFT 512u
typedef struct {const uint32_t *words;unsigned first,count,span;} w32_span_t;
void w32_copy_words(const w32_span_t *source,unsigned parts,unsigned at,unsigned count,uint32_t *out);
void w32_unpack(const w32_span_t *source,unsigned parts,unsigned at,unsigned count,int16_t *out);
/* Finite FIR/DDC: drop incomplete edges, never pad missing IQ. */
unsigned w32_ddc(const uint32_t *raw,unsigned count,unsigned rate,int offset_khz,int8_t *iq,unsigned capacity,int16_t *workspace);
unsigned w32_ddc_spans(const w32_span_t *source,unsigned parts,unsigned rate,int offset_khz,int8_t *iq,unsigned capacity,int16_t *workspace);
unsigned w32_fir(unsigned rate,float *coefficients);

unsigned w32_coarse(const w32_span_t *source,unsigned parts,unsigned rate,int offset_khz,int8_t *iq,unsigned capacity,int16_t *workspace);
float w32_fm_variance(const int8_t *iq,unsigned pairs);
unsigned w32_preamble_errors(const int8_t *iq,unsigned pairs,int16_t *workspace,float *variance);

typedef struct {float score,rf_khz;unsigned channel,variant,eligible;} w32_candidate_t;
/* Supported native rates: 80/40/16 MS/s. Detection bands keep physical width. */
void w32_score_channels(const float *power,unsigned rate,unsigned lo_mhz,unsigned span_khz,w32_candidate_t out[32]);
unsigned w32_locate(unsigned channel,unsigned variant,int cfo_hz);
