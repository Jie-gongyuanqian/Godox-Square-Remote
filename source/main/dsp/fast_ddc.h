/* SPDX-License-Identifier: GPL-3.0-or-later
 * Fast DDC: exact integer re-implementation of the
 * w32_ddc (wide32_dsp.c, portable dot path) for 16 MS/s, -500 kHz, decimate 4.
 * Same quantised coefficients (rebuilt via public w32_fir + identical float
 * expression), same integer accumulation (0x3fff bias, >>14, >>2, clamp), so
 * every output pair is byte-identical to w32_ddc. Output pair o depends only on
 * input samples [4o, 4o+40]; LO phase step is 0, so any output range can be
 * computed independently ("only needed outputs"). */
#pragma once
#include <stdint.h>
#define M8F_TAPS 41u
#define M8F_DEC 4u
#define M8F_TILE 256u                 /* outputs per unpack tile */
#define M8F_TILE_IN (M8F_TILE*M8F_DEC+M8F_TAPS)
typedef struct { int16_t re[M8F_TAPS], im[M8F_TAPS]; } m8f_coef_t;
typedef struct { int16_t i[M8F_TILE_IN], q[M8F_TILE_IN]; } m8f_work_t;
/* 0 ok; -1 unsupported (only rate 16 MHz, offset -500 kHz: phase step 0). */
int m8f_init(m8f_coef_t *c, unsigned rate, int offset_khz);
/* Total output pairs w32_ddc would produce for count words. */
unsigned m8f_pairs(unsigned count);
/* Compute output pairs [first, last) (clipped to m8f_pairs(count)) into iq (pair 0 = first). Returns pairs. */
unsigned m8f_ddc(const m8f_coef_t *c, const uint32_t *raw, unsigned count, unsigned first, unsigned last, int8_t *iq, m8f_work_t *w);
/* Exact (folded) m8_energy block energy of 32 words. */
unsigned m8f_block_energy(const uint32_t *x);
/* CH8 energy gate segments (same boxcar32 as m8_energy, +500 kHz shift).
 * Runs of >=8 consecutive blocks with energy>=threshold (m8_energy rule) are merged when gaps<=gap_blocks, then each run is
 * widened by margin samples. Output: output-pair ranges [first,last). Returns segment count. */
typedef struct { unsigned first, last; } m8f_seg_t;
unsigned m8f_segments(const uint32_t *raw, unsigned count, unsigned threshold, unsigned gap_blocks,
                      unsigned margin, m8f_seg_t *seg, unsigned max_segments, unsigned *peak);
