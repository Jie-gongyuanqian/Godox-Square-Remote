/* bit-exact fast replacement of w32_score_channels (reference version in wide32_dsp.c).
 * Per-(rate,lo,span) integer plan (eligibility, bin, scale) is cached once; float ops are
 * identical in type and order to the original, so scores are bit-identical. */
#include "w32_fast.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#if defined(ESP_PLATFORM) && SR_STEP6K
#include "esp_attr.h"
#define HOT IRAM_ATTR
#define HOTD DRAM_ATTR
#else
#define HOT
#define HOTD
#endif
extern const unsigned w32_frequencies[2][32];
static struct { unsigned rate, lo, span, ok; signed char elig[32][2]; int bin[32][2]; } P;
static void plan(unsigned rate, unsigned lo, unsigned span)
{
    const unsigned nfft = W32_DETECT_NFFT;
    for (unsigned ch = 0; ch < 32; ++ch) for (unsigned v = 0; v < 2; ++v) {
        unsigned f = w32_frequencies[v][ch];
        P.elig[ch][v] = !(abs((int)f - (int)lo * 1000) >= (int)span);
        P.bin[ch][v] = lroundf(((int)lo * 1000 - (int)f) * 1000.0f * nfft / rate);
    }
    P.rate = rate; P.lo = lo; P.span = span; P.ok = 1;
}
HOT void w32f_score_channels(const float *power, unsigned rate, unsigned lo, unsigned span, w32_candidate_t out[32])
{
    const unsigned nfft = W32_DETECT_NFFT, scale = 80000000 / rate; memset(out, 0, 32 * sizeof(*out));
    if (!P.ok || P.rate != rate || P.lo != lo || P.span != span) plan(rate, lo, span);
    for (unsigned ch = 0; ch < 32; ++ch) { out[ch].channel = ch + 1;
        for (unsigned v = 0; v < 2; ++v) { if (!P.elig[ch][v]) continue;
            out[ch].eligible = 1; int bin = P.bin[ch][v], best = bin; float signal = 0, noise = 1;
            for (int d = -(int)(2 * scale); d <= (int)(2 * scale); ++d) { int b = (bin + d) & (nfft - 1); if (power[b] > signal) { signal = power[b]; best = bin + d; } }
            for (int d = 3 * scale; d <= 4 * (int)scale; ++d) noise += power[(bin + d) & (nfft - 1)] + power[(bin - d) & (nfft - 1)];
            float score = signal / (noise / (2 * (scale + 1)));
            if (score > out[ch].score) { out[ch].score = score; out[ch].variant = v; out[ch].rf_khz = lo * 1000.0f - (float)best * rate / (nfft * 1000.0f); }
        }
    }
}

/* ---- bit-exact helpers (all float/int ops identical to wide32_dsp.c / detect_w32.c) ---- */
#define PI_F 3.14159265358979323846f
#ifdef ESP_PLATFORM
#include "dsps_dotprod.h"
static inline int fdot(const int16_t *a, const int16_t *b, unsigned n) { int16_t r; dsps_dotprod_s16_ae32(a, b, &r, n, 1); return r; }
#else
static inline int fdot(const int16_t *a, const int16_t *b, unsigned n) { int sum = 0x3fff; for (unsigned k = 0; k < n; ++k) sum += a[k] * b[k]; return sum >> 14; }
#endif
static unsigned ffir(unsigned rate, float *h, unsigned taps)
{
    float sum = 0, fc = 650000.0f / rate;
    for (unsigned k = 0; k < taps; ++k) { float t = (float)k - (taps - 1) / 2;
        h[k] = (t ? sinf(2 * PI_F * fc * t) / (PI_F * t) : 2 * fc) * (.54f - .46f * cosf(2 * PI_F * k / (taps - 1))); sum += h[k]; }
    for (unsigned k = 0; k < taps; ++k) h[k] /= sum;
    return taps;
}
typedef struct { unsigned rate, taps, age; int offset; int16_t ci[2 * 97], cq[2 * 97]; } ccoef_t;
static ccoef_t cc[4]; static unsigned cc_age;
static ccoef_t *ccoef(unsigned rate, int offset)
{
    ccoef_t *old = &cc[0];
    for (unsigned i = 0; i < 4; ++i) { ccoef_t *c = &cc[i];
        if (c->age && c->rate == rate && c->offset == offset) { c->age = ++cc_age; return c; }
        if (c->age < old->age) old = c; }
    ccoef_t *c = old; float h[97]; c->rate = rate; c->offset = offset; c->age = ++cc_age;
    c->taps = ffir(rate, h, rate == 80000000 ? 97 : rate == 40000000 ? 49 : 21);
    for (unsigned k = 0; k < c->taps; ++k) { float a = -2 * PI_F * offset * 1000.0f * k / rate;
        int re = lroundf(h[k] * 16384 * cosf(a)), im = lroundf(h[k] * 16384 * sinf(a));
        c->ci[2 * k] = re; c->ci[2 * k + 1] = -im; c->cq[2 * k] = im; c->cq[2 * k + 1] = re; }
    return c;
}
static const HOTD int16_t NR[16] = {16384,15137,11585,6270,0,-6270,-11585,-15137,-16384,-15137,-11585,-6270,0,6270,11585,15137};
static const HOTD int16_t NQ[16] = {0,-6270,-11585,-15137,-16384,-15137,-11585,-6270,0,6270,11585,15137,16384,15137,11585,6270};
static inline void unpack_w(const uint32_t *w, unsigned n, int16_t *out)
{ for (unsigned k = 0; k < n; ++k) { uint32_t x = w[k]; *out++ = (int)((x & 1023) ^ 512) - 512; *out++ = (int)(((x >> 10) & 1023) ^ 512) - 512; } }
/* == w32_coarse() for nc (1..2) offsets sharing one unpack pass over the window. */
HOT void w32f_coarse_multi(const uint32_t *raw, unsigned count, unsigned rate, const int *offset, unsigned nc,
                       int8_t *const *iq, unsigned capacity, int16_t *workspace, unsigned *outn)
{
    ccoef_t *c[2] = { 0, 0 }; int step[2] = { 0, 0 }; if (!nc) return; unsigned out = 0, base = 0, dec = rate / 1000000;
    for (unsigned j = 0; j < nc; ++j) { c[j] = ccoef(rate, offset[j]); step[j] = (((offset[j] / 250) % 4 + 4) % 4) * 4; }
    unsigned taps = c[0]->taps;
    while (base + taps <= count && out < capacity) {
        unsigned n = count - base; if (n > 2048) n = 2048;
        unpack_w(raw + base, n, workspace);
        unsigned at = 0;
        for (; at + taps <= n && out < capacity; at += dec) {
            for (unsigned j = 0; j < nc; ++j) {
                int ri = fdot(workspace + 2 * at, c[j]->ci, 2 * taps), rq = fdot(workspace + 2 * at, c[j]->cq, 2 * taps); unsigned ph = (out * step[j]) & 15;
                int i = (ri * NR[ph] - rq * NQ[ph]) >> 16, q = (rq * NR[ph] + ri * NQ[ph]) >> 16;
                iq[j][out * 2] = i < -128 ? -128 : i > 127 ? 127 : i; iq[j][out * 2 + 1] = q < -128 ? -128 : q > 127 ? 127 : q;
            }
            ++out;
        }
        base += at;
    }
    for (unsigned j = 0; j < nc; ++j) outn[j] = out;
}
/* Fused unpack + DC removal + Hann: same values as w32_unpack -> float sums -> (x-si)*hann. Sums of
 * |x|<=512 over 512 samples are exact in both int and float, so si/sq are bit-identical. */
HOT void w32f_prep(const uint32_t *w, unsigned n, const float *hann, float *fft)
{
    int si = 0, sq = 0;
    for (unsigned k = 0; k < n; ++k) { uint32_t x = w[k]; int i = (int)((x & 1023) ^ 512) - 512, q = (int)(((x >> 10) & 1023) ^ 512) - 512;
        fft[2 * k] = i; fft[2 * k + 1] = q; si += i; sq += q; }
    float fi = (float)si / n, fq = (float)sq / n;
    for (unsigned k = 0; k < n; ++k) { fft[2 * k] = (fft[2 * k] - fi) * hann[k]; fft[2 * k + 1] = (fft[2 * k + 1] - fq) * hann[k]; }
}
/* Precomputed swap list bit reversal (pure permutation -> bit-exact vs dsps_bit_rev_fc32_ansi). */
static uint16_t br_a[256], br_b[256]; static unsigned br_n, br_N;
HOT void w32f_bitrev(float *d, unsigned N)
{
    if (br_N != N) { br_n = 0; unsigned bits = 0; while ((1u << bits) < N) bits++;
        for (unsigned i = 0; i < N; ++i) { unsigned r = 0; for (unsigned b = 0; b < bits; ++b) if (i >> b & 1) r |= 1u << (bits - 1 - b);
            if (i < r) { br_a[br_n] = i; br_b[br_n] = r; br_n++; } } br_N = N; }
    for (unsigned k = 0; k < br_n; ++k) { unsigned a = 2 * br_a[k], b = 2 * br_b[k]; float t0 = d[a], t1 = d[a + 1]; d[a] = d[b]; d[a + 1] = d[b + 1]; d[b] = t0; d[b + 1] = t1; }
}
/* 512-point complex FFT as radix-2 DIT split into two 256-point fft4r (256 = 4^4)
 * + one radix-2 combine fused with |X|^2 max-hold. NOT bit-exact vs dsps_fft2r (different
 * rounding); decisions verified on host (tools/hosttest, ANSI fft4r port). */
static float tw512[256 * 2]; static int tw_ok;
void w32f_mixed_init(void)
{
    for (unsigned k = 0; k < 256; ++k) { double a = 2.0 * M_PI * k / 512.0; tw512[2 * k] = (float)cos(a); tw512[2 * k + 1] = (float)sin(a); }
    tw_ok = 1;
}
/* same unpack/DC/Hann values as w32f_prep, even samples -> E, odd -> O (each n/2 complex) */
HOT void w32f_prep_split(const uint32_t *w, unsigned n, const float *hann, float *E, float *O)
{
    int si = 0, sq = 0;
    for (unsigned k = 0; k < n; ++k) { uint32_t x = w[k]; int i = (int)((x & 1023) ^ 512) - 512, q = (int)(((x >> 10) & 1023) ^ 512) - 512;
        float *d = (k & 1) ? O : E; unsigned j = k >> 1; d[2 * j] = i; d[2 * j + 1] = q; si += i; sq += q; }
    float fi = (float)si / n, fq = (float)sq / n;
    for (unsigned k = 0; k < n; ++k) { float *d = (k & 1) ? O : E; unsigned j = k >> 1;
        d[2 * j] = (d[2 * j] - fi) * hann[k]; d[2 * j + 1] = (d[2 * j + 1] - fq) * hann[k]; }
}
/* X[k] = E[k] + W^k O[k], X[k+h] = E[k] - W^k O[k], W = e^{-2 pi i/512}; power = max(power,|X|^2) */
HOT void w32f_combine_maxhold(const float *E, const float *O, unsigned h, float *power)
{
    if (!tw_ok) w32f_mixed_init();
    for (unsigned k = 0; k < h; ++k) {
        float c = tw512[2 * k], s = tw512[2 * k + 1], ore = O[2 * k], oim = O[2 * k + 1];
        float tr = ore * c + oim * s, ti = oim * c - ore * s, er = E[2 * k], ei = E[2 * k + 1];
        float ar = er + tr, ai = ei + ti, br = er - tr, bi = ei - ti;
        float p0 = ar * ar + ai * ai, p1 = br * br + bi * bi;
        if (p0 > power[k]) power[k] = p0;
        if (p1 > power[k + h]) power[k + h] = p1;
    }
}
