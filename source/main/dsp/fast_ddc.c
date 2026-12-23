/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "fast_ddc.h"
#include "wide32_dsp.h"
#include <math.h>
#define PI 3.14159265358979323846f
int m8f_init(m8f_coef_t *c, unsigned rate, int offset) {
    if (rate != 16000000u || offset != -500) return -1;
    if ((((offset/250+2)%16+16)%16) != 0) return -1;
    float h[193];
    if (w32_fir(rate, h) != M8F_TAPS) return -1;
    for (unsigned k = 0; k < M8F_TAPS; ++k) {   /* identical expression to wide32_dsp.c coefficients() */
        float a = -2*PI*offset*1000.0f*k/rate;
        c->re[k] = lroundf(h[k]*16384*cosf(a));
        c->im[k] = lroundf(h[k]*16384*sinf(a));
    }
    /* Folding needs the exact integer identity re[40-k]==im[k], im[40-k]==re[k]. */
    for (unsigned k = 0; k < M8F_TAPS; ++k)
        if (c->re[M8F_TAPS-1-k] != c->im[k] || c->im[M8F_TAPS-1-k] != c->re[k]) return -1;
    return 0;
}
unsigned m8f_pairs(unsigned count) { return count < M8F_TAPS ? 0 : (count-M8F_TAPS)/M8F_DEC + 1; }
static inline int8_t clamp8(int v) { return v < -128 ? -128 : v > 127 ? 127 : v; }
unsigned m8f_ddc(const m8f_coef_t *c, const uint32_t *raw, unsigned count, unsigned first, unsigned last, int8_t *iq, m8f_work_t *w) {
    unsigned total = m8f_pairs(count);
    if (last > total) last = total;
    if (first >= last) return 0;
    unsigned produced = 0;
    for (unsigned o0 = first; o0 < last; o0 += M8F_TILE) {
        unsigned n = last - o0; if (n > M8F_TILE) n = M8F_TILE;
        unsigned s0 = o0*M8F_DEC, ns = (n-1)*M8F_DEC + M8F_TAPS;
        for (unsigned k = 0; k < ns; ++k) {
            uint32_t x = raw[s0+k];
            w->i[k] = (int)((x&1023u)^512u) - 512;
            w->q[k] = (int)(((x>>10)&1023u)^512u) - 512;
        }
        for (unsigned o = 0; o < n; ++o) {
            const int16_t *xi = w->i + o*M8F_DEC, *xq = w->q + o*M8F_DEC;
            /* Folded exact sum: pair k with 40-k using re[40-k]=im[k], im[40-k]=re[k].
             * Integer addition is associative, so the result equals the direct 41-tap sum. */
            int ai = 0x3fff, aq = 0x3fff;
            const int16_t *re = c->re, *im = c->im;
            for (unsigned k = 0; k < (M8F_TAPS-1)/2; ++k) {
                int a = xi[k], b = xq[k], a2 = xi[M8F_TAPS-1-k], b2 = xq[M8F_TAPS-1-k];
                int r = re[k], m = im[k];
                ai += r*(a - b2) + m*(a2 - b);
                aq += r*(b + a2) + m*(a + b2);
            }
            { int a = xi[20], b = xq[20], r = re[20]; ai += r*(a - b); aq += r*(a + b); }  /* re[20]==im[20] */
            /* w32: ri=dot>>14; phase 0 => i=(ri*16384)>>16 == ri>>2 (arithmetic). */
            int ri = ai >> 14, rq = aq >> 14;
            iq[2*(produced+o)] = clamp8((ri*16384) >> 16);
            iq[2*(produced+o)+1] = clamp8((rq*16384) >> 16);
        }
        produced += n;
    }
    return produced;
}
/* Exact folded rewrite of m8_energy block energy: uses co[j+16]=-co[j], sn[j+16]=-sn[j],
 * co[j+8]=-sn[j], sn[j+8]=co[j] (exact integer table identities) -> 8 complex MACs per 32 samples. */
static const int16_t m8f_co[8] = {32767, 32137, 30273, 27245, 23170, 18204, 12539, 6393};
static const int16_t m8f_sn[8] = {0, 6393, 12539, 18204, 23170, 27245, 30273, 32137};
unsigned m8f_block_energy(const uint32_t *x) {
    int ui[16], uq[16];
    for (unsigned j = 0; j < 16; j++) {
        uint32_t w0 = x[j], w1 = x[j+16];
        ui[j] = ((int)((w0&1023u)^512u)) - ((int)((w1&1023u)^512u));
        uq[j] = ((int)(((w0>>10)&1023u)^512u)) - ((int)(((w1>>10)&1023u)^512u));
    }
    int32_t si = 0, sq = 0;
    for (unsigned j = 0; j < 8; j++) {
        /* v = u[j] + j*u[j+8]  (since w[j+8] = j*w[j]) */
        int vi = ui[j] - uq[j+8], vq = uq[j] + ui[j+8], c = m8f_co[j], n = m8f_sn[j];
        si += vi*c - vq*n; sq += vi*n + vq*c;
    }
    int i = si/65536, q = sq/65536;
    return (unsigned)(i*i + q*q)/256u;
}
/* Segments: only runs of >=8 consecutive blocks with energy>=threshold (same rule as m8_energy). */
unsigned m8f_segments(const uint32_t *raw, unsigned count, unsigned threshold, unsigned gap_blocks,
                      unsigned margin, m8f_seg_t *seg, unsigned max_segments, unsigned *peak_out) {
    unsigned nseg = 0, peak = 0, total = m8f_pairs(count), run = 0, nb = count/32;
    for (unsigned b = 0; b <= nb; b++) {
        unsigned e = 0;
        if (b < nb) { e = m8f_block_energy(raw + 32*b); if (e > peak) peak = e; }
        if (b < nb && e >= threshold) { run++; continue; }
        if (run >= 8) {
            int s = (int)((b-run)*32) - (int)margin; unsigned t = b*32 + margin;
            unsigned f = s < 0 ? 0 : (unsigned)s/M8F_DEC, l = (t+M8F_DEC-1)/M8F_DEC;
            if (l > total) l = total;
            if (nseg && f <= seg[nseg-1].last + gap_blocks*32/M8F_DEC) { if (l > seg[nseg-1].last) seg[nseg-1].last = l; }
            else if (nseg < max_segments) { seg[nseg].first = f; seg[nseg].last = l; nseg++; }
        }
        run = 0;
    }
    if (peak_out) *peak_out = peak;
    return nseg;
}
