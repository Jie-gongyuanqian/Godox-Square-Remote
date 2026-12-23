/* SPDX-License-Identifier: GPL-3.0-or-later
 * wide32 w32_process: wideband detection + candidate decode for a single
 * detection + candidate decode for a single contiguous capture. */
#pragma once
#include <stdint.h>
#include "wide32_dsp.h"
#include "godox_rx.h"
#define W32D_THRESHOLD 8.0f   /* wide32 detection threshold = 8 */
#define W32D_SPAN_KHZ 6000u   /* SCAN16 base span at 16 MS/s */
#define W32D_MAXCAND 2u
typedef struct { unsigned ch, variant; float score, rf_khz; int offset_khz; } w32d_cand_t;
typedef struct { unsigned cw_reject, pre_reject, decoded; } w32d_counters_t;
int w32d_init(unsigned max_words);
/* 3 x NFFT FFT (DC removal + hann), max-hold power, score channels, pick top-2 >= threshold.
 * Returns candidate count; *max_score = best channel score this capture. */
unsigned w32d_detect(const uint32_t *raw, unsigned count, unsigned rate, unsigned lo_mhz, float threshold,
                     w32d_cand_t cand[W32D_MAXCAND], float *max_score);
/* Coarse CW / preamble screen, then full w32_ddc_spans + gx decode (emit gets channel/variant set). */
void w32d_decode(const uint32_t *raw, unsigned count, unsigned rate, unsigned lo_mhz, const w32d_cand_t *c,
                 uint64_t first_sample, gx_emit_fn emit, w32d_counters_t *ctr);
/* Cheap wideband pre-gate: 32 chunks of count/32 samples, DC-removed I^2+Q^2 per chunk.
 * Returns max/median chunk energy ratio (self-normalising to noise floor). */
float w32d_energy_ratio(const uint32_t *raw, unsigned count);
/* per-chunk energy stats (32 chunks, DC-removed I^2+Q^2): returns max chunk energy, *median = median chunk. */
uint64_t w32d_chunk_energy(const uint32_t *raw, unsigned count, uint64_t *median);

/* stage cycle counters: 0 unpack,1 dc+hann,2 fft+bitrev,3 maxhold,4 score32,5 coarse,6 preamble,7 ddc,8 gx */
#define W32D_NST 9
extern volatile uint32_t w32d_st[W32D_NST];
void w32d_decode_multi(const uint32_t *raw, unsigned count, unsigned rate, unsigned lo_mhz, const w32d_cand_t *c, unsigned nc,
                       uint64_t first_sample, gx_emit_fn emit, w32d_counters_t *ctr);
