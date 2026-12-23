/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <stddef.h>
#define GX_RAW_MAX 32
#define GX_PARTIAL 1u
#define GX_ID_MISMATCH 2u
#define GX_TRAILER_BAD 4u
#define GX_UNKNOWN_TYPE 8u
#define GX_UNKNOWN_ID 16u
#define GX_PHASE_CONFLICT 32u
#define GX_LOW_CONFIDENCE 64u
#define GX_CHANNEL_UNCERTAIN 128u

typedef struct {
    uint64_t sample;
    uint32_t sequence;
    uint16_t bits, id_word, id_repeat;
    int16_t wireless_id;
    uint16_t quality;
    int32_t cfo_hz;
    uint32_t power;
    uint8_t type, flags, bytes, raw[GX_RAW_MAX];
    uint8_t phase_votes,phase_candidates,phase_variants;
    uint8_t channel,variant; /* frequency-derived metadata, not wireless ID */
    uint8_t origin; /* 0 real RF, 1 explicit diagnostic IQ replay */
} gx_packet_t;
typedef void (*gx_emit_fn)(void *, const gx_packet_t *);
/* Input rate fixed at 4 MS/s, IQ8 interleaved, raw I+jQ (unconjugated). */
void gx_init(gx_emit_fn emit, void *context);
void gx_feed(const int8_t *iq, size_t pairs, uint64_t first_sample);
void gx_gap(uint64_t next_sample);
void gx_flush(void);
uint32_t gx_rejected(void);

/* Nonempty blocks up to 4096 IQ8 pairs; variance is unsigned Q8 IQ8-counts squared, independent of DC offset. */
uint32_t gx_variance(const int8_t *iq,size_t pairs);
/* Coherent power in the same unsigned Q8 units near raw +/-500 kHz, for an optional CH8 narrowband gate. */
uint32_t gx_band_power(const int8_t *iq,size_t pairs);
