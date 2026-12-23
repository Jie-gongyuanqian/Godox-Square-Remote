/* SPDX-License-Identifier: GPL-3.0-or-later
 * wide32 w32_process port for the S3: wideband detect + 2-candidate decode
 * on a single contiguous capture buffer. */
#include "detect_w32.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "dsps_fft2r.h"
#include "dsps_fft4r.h"
#include "w32_fast.h"
#if SR_STEP6I
#include "esp_cpu.h"
volatile uint32_t w32d_st[W32D_NST]; /* accumulated CPU cycles per stage (core1), reset by reader */
#define ST0() uint32_t _c = esp_cpu_get_cycle_count()
#define ST(i) do { uint32_t _n = esp_cpu_get_cycle_count(); w32d_st[i] += _n - _c; _c = _n; } while (0)
#define SCORE w32f_score_channels
#else
#define ST0() do {} while (0)
#define ST(i) do {} while (0)
#define SCORE w32_score_channels
#endif
#define NFFT W32_NFFT_LOCAL
#define W32_NFFT_LOCAL W32_DETECT_NFFT
extern const unsigned w32_frequencies[2][32];
static float *fft, *power, *hann; static int16_t *workspace; static int8_t *baseband; static unsigned bb_cap;
static gx_emit_fn user_emit; static const w32d_cand_t *cur; static w32d_counters_t *cur_ctr;

int w32d_init(unsigned max_words)
{
    fft = heap_caps_aligned_calloc(16, NFFT * 2, sizeof(float), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    power = heap_caps_calloc(NFFT, sizeof(float), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    hann = heap_caps_calloc(NFFT, sizeof(float), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    workspace = heap_caps_aligned_calloc(16, 4096, sizeof(int16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    bb_cap = max_words / 4 + 4;
    baseband = heap_caps_malloc(bb_cap * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!fft || !power || !hann || !workspace || !baseband) return -1;
    if (dsps_fft2r_init_fc32(NULL, NFFT) != 0) return -2;
#if SR_STEP6L
    if (dsps_fft4r_init_fc32(NULL, NFFT / 2) != 0) return -3;
    w32f_mixed_init();
#endif
    for (unsigned i = 0; i < NFFT; ++i) hann[i] = .5f - .5f * cosf(2 * (float)M_PI * i / (NFFT - 1));
    return 0;
}

#if SR_STEP6K
#include "esp_attr.h"
IRAM_ATTR
#endif
unsigned w32d_detect(const uint32_t *raw, unsigned count, unsigned rate, unsigned lo, float threshold,
                     w32d_cand_t cand[W32D_MAXCAND], float *max_score)
{
    ST0(); w32_span_t src = { raw, 0, count, count }; (void)src;
    memset(power, 0, NFFT * sizeof(float));
    for (unsigned win = 0; win < 3; ++win) {
        unsigned at = (count - NFFT) * win / 2; float si = 0, sq = 0;
#if SR_STEP6L
        (void)si; (void)sq; float *E = fft, *O = fft + NFFT;
        w32f_prep_split(raw + at, NFFT, hann, E, O); ST(1);
        dsps_fft4r_fc32(E, NFFT / 2); dsps_bit_rev4r_fc32(E, NFFT / 2);
        dsps_fft4r_fc32(O, NFFT / 2); dsps_bit_rev4r_fc32(O, NFFT / 2); ST(2);
        w32f_combine_maxhold(E, O, NFFT / 2, power); ST(3);
        continue;
#endif
#if SR_STEP6J
        (void)si; (void)sq; w32f_prep(raw + at, NFFT, hann, fft); ST(1);
#else
        w32_unpack(&src, 1, at, NFFT, workspace); ST(0);
        for (unsigned i = 0; i < NFFT; ++i) { si += workspace[i * 2]; sq += workspace[i * 2 + 1]; }
        si /= NFFT; sq /= NFFT;
        for (unsigned i = 0; i < NFFT; ++i) {
            fft[i * 2] = (workspace[i * 2] - si) * hann[i]; fft[i * 2 + 1] = (workspace[i * 2 + 1] - sq) * hann[i];
        }
        ST(1);
#endif
        dsps_fft2r_fc32(fft, NFFT);
#if SR_STEP6J
        w32f_bitrev(fft, NFFT);
#else
        dsps_bit_rev_fc32(fft, NFFT);
#endif
        ST(2);
        for (unsigned i = 0; i < NFFT; ++i) { float p = fft[2 * i] * fft[2 * i] + fft[2 * i + 1] * fft[2 * i + 1]; if (p > power[i]) power[i] = p; }
        ST(3);
    }
    w32_candidate_t c[32]; SCORE(power, rate, lo, W32D_SPAN_KHZ, c); ST(4);
    float scores[32], mx = 0;
    for (unsigned ch = 0; ch < 32; ++ch) if (ch != 9) c[ch].score = 0; /* Studio CH10. */
    for (unsigned ch = 0; ch < 32; ++ch) { scores[ch] = c[ch].score; if (scores[ch] > mx) mx = scores[ch]; }
    *max_score = mx;
    unsigned n = 0;
    for (; n < W32D_MAXCAND; ++n) {
        unsigned best = 0; for (unsigned ch = 1; ch < 32; ++ch) if (scores[ch] > scores[best]) best = ch;
        if (scores[best] < threshold) break;
        cand[n] = (w32d_cand_t){ best + 1, c[best].variant, scores[best], c[best].rf_khz,
                                 (int)(lo * 1000) - (int)w32_frequencies[c[best].variant][best] };
        scores[best] = 0;
    }
    return n;
}

static void relay(void *ctx, const gx_packet_t *packet)
{
    gx_packet_t p = *packet; p.channel = cur->ch; p.variant = cur->variant;
    if (!w32_locate(p.channel, p.variant, p.cfo_hz)) p.flags |= GX_CHANNEL_UNCERTAIN;
    cur_ctr->decoded++; user_emit(ctx, &p);
}

void w32d_decode(const uint32_t *raw, unsigned count, unsigned rate, unsigned lo, const w32d_cand_t *c,
                 uint64_t first_sample, gx_emit_fn emit, w32d_counters_t *ctr)
{
    ST0(); (void)lo; w32_span_t src = { raw, 0, count, count };
    unsigned coarse = w32_coarse(&src, 1, rate, c->offset_khz, baseband, bb_cap, workspace); ST(5);
    float variance; unsigned pe = w32_preamble_errors(baseband, coarse, workspace, &variance); ST(6);
    if (variance < .001f) { ctr->cw_reject++; return; }
    if (pe > 3) { ctr->pre_reject++; return; }
    unsigned n = w32_ddc_spans(&src, 1, rate, c->offset_khz, baseband, bb_cap, workspace); ST(7);
    user_emit = emit; cur = c; cur_ctr = ctr;
    gx_init(relay, NULL); gx_feed(baseband, n, first_sample); gx_flush(); ST(8);
}

#if SR_STEP6J
static int8_t *cbb[2];
/* == for k: w32d_decode(cand[k]) in order; coarse for all candidates shares one unpack pass. */
void w32d_decode_multi(const uint32_t *raw, unsigned count, unsigned rate, unsigned lo, const w32d_cand_t *c, unsigned nc,
                       uint64_t first_sample, gx_emit_fn emit, w32d_counters_t *ctr)
{
    ST0(); (void)lo; w32_span_t src = { raw, 0, count, count };
    if (!cbb[0]) { cbb[0] = heap_caps_malloc(bb_cap * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); cbb[1] = heap_caps_malloc(bb_cap * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); }
    int off[2]; unsigned m = 0, map[2], coarse[2];
    for (unsigned k = 0; k < nc && k < 2; ++k) { map[k] = m; for (unsigned j = 0; j < m; ++j) if (off[j] == c[k].offset_khz) { map[k] = j; goto dup; } off[m++] = c[k].offset_khz; dup:; }
    w32f_coarse_multi(raw, count, rate, off, m, cbb, bb_cap, workspace, coarse); ST(5);
    for (unsigned k = 0; k < nc && k < 2; ++k) {
        float variance; unsigned pe = w32_preamble_errors(cbb[map[k]], coarse[map[k]], workspace, &variance); ST(6);
        if (variance < .001f) { ctr->cw_reject++; continue; }
        if (pe > 3) { ctr->pre_reject++; continue; }
        unsigned n = w32_ddc_spans(&src, 1, rate, c[k].offset_khz, baseband, bb_cap, workspace); ST(7);
        user_emit = emit; cur = &c[k]; cur_ctr = ctr;
        gx_init(relay, NULL); gx_feed(baseband, n, first_sample); gx_flush(); ST(8);
    }
}
#endif
static int cmp_u64(const void *a, const void *b)
{ uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b; return x < y ? -1 : x > y; }
uint64_t w32d_chunk_energy(const uint32_t *raw, unsigned count, uint64_t *median)
{
    enum { CH = 32 }; uint64_t e[CH]; unsigned len = count / CH;
    for (unsigned c = 0; c < CH; ++c) {
        int64_t si = 0, sq = 0; uint64_t pp = 0; const uint32_t *w = raw + c * len;
        for (unsigned k = 0; k < len; ++k) {
            int i = (int)((w[k] & 1023) ^ 512) - 512, q = (int)(((w[k] >> 10) & 1023) ^ 512) - 512;
            si += i; sq += q; pp += (uint64_t)(i * i + q * q);
        }
        uint64_t dc = (uint64_t)((si * si + sq * sq) / (int64_t)len);
        e[c] = pp > dc ? pp - dc : 0;
    }
    uint64_t mx = 0; for (unsigned c = 0; c < CH; ++c) if (e[c] > mx) mx = e[c];
    qsort(e, CH, sizeof(e[0]), cmp_u64);
    *median = e[CH / 2];
    return mx;
}
float w32d_energy_ratio(const uint32_t *raw, unsigned count)
{
    uint64_t med, mx = w32d_chunk_energy(raw, count, &med);
    return (float)mx / (float)(med ? med : 1);
}
