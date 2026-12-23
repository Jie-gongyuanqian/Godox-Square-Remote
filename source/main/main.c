/* Single-S3 Godox X2T-N live decode. RX by default (SR_ENABLE_TX_PLAY=0); TX only in the SR_STEP6O build.
 * Capture: dump engine 16380 IQ32 words @ native 16 MS/s, LO 2424 MHz.
 * Gate: wide32 detector (detect_w32.c): 3x512 FFT max-hold, w32_score_channels span 6000 kHz,
 * score>=8, top-2 candidates -> coarse screen -> w32_ddc + gx decoder.
 * Simple block gate (>=8 blocks >= SR_THRESHOLD) kept only as peak_max diagnostic.
 * Decode: fast_ddc (exact w32_ddc, -500 kHz, /4 -> 4 MS/s IQ8) + gx decoder,
 * segment/gx_gap flow as in the fast decoder (m8d_fast). */
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"
#include "esp_event.h"
#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_attr.h"
#include "soc/soc.h"
#include "sr_s3.h"
#include "fast_ddc.h"
#include "godox_rx.h"
#include "detect_w32.h"
#ifndef SR_STEP6M
#define SR_STEP6M 0      /* mirror @FRAME/@STATS/@PERF/@PACE to UART1 (GPIO17) for the ESP8266-01S display */
#endif
#if SR_STEP6M
#include "uart_mirror.h"
#include "tx_cmd.h"
#include "v24.h"
#include "perf.h"
#if !HEADLESS_USB_ONLY
#include "panel.h"
#endif
#include "remote.h"
#if SR_STEP6O
#include "tx_rf_s3.h"
#endif
#define printf um_printf
#endif

#define LO_MHZ 2424
#define IQ_WORDS 16380u
#ifndef SR_RX_RFTEST
#define SR_RX_RFTEST 0 /* FAIL (all-zero IQ), kept for experiments: wifi cal -> deinit -> rftest_init, no Wi-Fi driver during RX */
#endif
#ifndef SR_PEAK_LOG
#define SR_PEAK_LOG 0
#endif
#ifndef SR_THRESHOLD
#define SR_THRESHOLD 130000u
#endif
#define GAP_BLOCKS 8
#define MARGIN 1024
#define MAXSEG 16
#define IDLE_EVERY 500u      /* windows between RX -> TX-init idle -> RX switches */
#define STATS_MS 5000
#ifndef SR_DOUBLE_BUF
#define SR_DOUBLE_BUF 0  /* 1: capture on core0, copy to 2nd buffer, detect/decode on core1 task */
#endif
#ifndef SR_PREGATE
#define SR_PREGATE 0     /* 1: skip FFT scoring unless wideband chunk energy max/median >= SR_PREGATE_RATIO */
#endif
#ifndef SR_PREGATE_RATIO
#define SR_PREGATE_RATIO 2.0f
#endif
#ifndef SR_YIELD_EVERY
#define SR_YIELD_EVERY ((SR_DOUBLE_BUF || SR_STEP6E) ? 4u : 1u)
#endif
#ifndef SR_STEP6L
#define SR_STEP6L 0      /* implies 6K; adaptive pacing (core0 waits for a free slot BEFORE capture) + mixed-radix FFT */
#endif
#if SR_STEP6L
#undef SR_STEP6K
#define SR_STEP6K 1
#endif
#ifndef SR_STEP6K
#define SR_STEP6K 0      /* implies 6J; time-based yield (core0+core1), DMA burst 64, hot DSP in IRAM */
#endif
#if SR_STEP6K
#undef SR_STEP6J
#define SR_STEP6J 1
#define SR_YIELD_US 50000  /* one vTaskDelay(1) per 50 ms keeps IDLE0/IDLE1 task-WDT fed (5 s) */
#endif
#ifndef SR_STEP6J
#define SR_STEP6J 0      /* implies 6I; fused prep, table bitrev, shared-unpack coarse for all candidates (bit-exact) */
#endif
#if SR_STEP6J
#undef SR_STEP6I
#define SR_STEP6I 1
#endif
#ifndef SR_STEP6I
#define SR_STEP6I 0      /* implies 6H; PSRAM queue sized to all PSRAM minus SR_PSRAM_MARGIN */
#endif
#if SR_STEP6I
#undef SR_STEP6H
#define SR_STEP6H 0
#define SR_STEP6G 1
#define SR_PSRAM_QDEPTH 24  /* upper bound; actual depth = allocations until free < margin */
#define SR_PSRAM_MARGIN (256u * 1024u)
#endif
#ifndef SR_STEP6H
#define SR_STEP6H 0      /* implies 6G; GDMA internal->PSRAM overlapped with next capture, tail-only sentinel */
#endif
#if SR_STEP6H
#undef SR_STEP6G
#define SR_STEP6G 1
#include "esp_async_memcpy.h"
#include "freertos/semphr.h"
#define QB_BYTES 65536u   /* DMA size: multiple of 64 (PSRAM cache line) >= IQ_WORDS*4 */
#else
#define QB_BYTES (IQ_WORDS * 4)
#endif
#ifndef SR_STEP6G
#define SR_STEP6G 0      /* set from main/CMakeLists.txt; implies 6F; deep IQ queue in PSRAM */
#endif
#if SR_STEP6G
#undef SR_STEP6F
#define SR_STEP6F 1
#ifndef SR_PSRAM_QDEPTH
#define SR_PSRAM_QDEPTH 96   /* 96 x 64 KB = 6.1 MB of the 8 MB PSRAM */
#endif
#endif
#ifndef SR_STEP6F
#define SR_STEP6F 0      /* set from main/CMakeLists.txt (implies DB queue, no pregate, -O2 for main+esp-dsp, no m8f diag) */
#endif
#if SR_STEP6F
#undef SR_STEP6E
#define SR_STEP6E 1
#undef SR_PREGATE_SHADOW
#define SR_PREGATE_SHADOW 1
#endif
#ifndef SR_STEP6E
#define SR_STEP6E 0      /* 1: core0 pregate (vs noise floor) + N-buffer queue to core1 w32proc */
#endif
#ifndef SR_QDEPTH
#define SR_QDEPTH 3      /* requested queue buffers (64 KB internal each; allocated while heap allows) */
#endif
#ifndef SR_PREGATE_SHADOW
#define SR_PREGATE_SHADOW 0  /* 1: compute ratio + @RATIO histogram, but never gate (calibration) */
#endif
#ifndef SR_FLOOR_RATIO
#define SR_FLOOR_RATIO 1.3f  /* gate: max chunk energy / noise-floor EMA < this -> skip */
#endif
#define WINDOW_US 1023.75

#if !HEADLESS_USB_ONLY
static m8f_coef_t coef; static m8f_work_t *fw; static int8_t *iq;
#endif
static uint32_t win_seq, frames_total; static w32d_counters_t wctr;
static int64_t win_call_us;
static uint64_t gate_time;
static unsigned gate_count;
static volatile uint32_t proc_seq; static volatile int64_t proc_call_us;
static volatile uint32_t windows, triggers, dropped, paced, paced_us_mx; static volatile uint64_t paced_us;
static volatile unsigned peak_max, dec_max, cand_p, det_max; static volatile uint64_t det_sum, proc_sum; static volatile uint32_t proc_n; static volatile unsigned proc_max; static volatile float score_max, ratio_max; static volatile uint32_t gated;
#if SR_STEP6E
#define RB 10
static const float rb_edge[RB - 1] = {1.1f, 1.2f, 1.3f, 1.5f, 2.0f, 3.0f, 5.0f, 10.0f, 30.0f};
static volatile uint32_t h_all[RB], h_hit[RB], qfull; static volatile float hit_min = 1e9f;
static unsigned rbin(float r) { unsigned b = 0; while (b < RB - 1 && r >= rb_edge[b]) b++; return b; }
#endif
static void emit(void *ctx, const gx_packet_t *p)
{
    if (p->channel != 10 || p->wireless_id != 7) return; /* Studio CH10 ID07. */
    (void)ctx; frames_total++;
    char hex[2 * GX_RAW_MAX + 1]; unsigned n = p->bytes < GX_RAW_MAX ? p->bytes : GX_RAW_MAX;
    for (unsigned j = 0; j < n; j++) sprintf(hex + 2 * j, "%02X", p->raw[j]);
    hex[2 * n] = 0;
    printf("@FRAME {\"t_us\":%" PRId64 ",\"win\":%" PRIu32 ",\"win_call_us\":%" PRId64 ",\"sample\":%" PRIu64
           ",\"id\":%d,\"flags\":%u,\"bits\":%u,\"quality\":%u,\"votes\":%u,\"variants\":%u,\"type\":%u,\"ch\":%u,\"hex\":\"%s\"}\n",
           esp_timer_get_time(), proc_seq, proc_call_us, p->sample, p->wireless_id, p->flags, p->bits,
           p->quality, p->phase_votes, p->phase_variants, p->type, p->channel, hex);
}

static float process(const uint32_t *raw, uint32_t seq, int64_t call_us)
{
    proc_seq = seq; proc_call_us = call_us;
    int64_t p0 = esp_timer_get_time();
#if !SR_STEP6F
    unsigned peak = 0;
    { m8f_seg_t seg[MAXSEG];
    (void)m8f_segments(raw, IQ_WORDS, SR_THRESHOLD, GAP_BLOCKS, MARGIN, seg, MAXSEG, &peak); /* diagnostic only */
    if (peak > peak_max) peak_max = peak; }
#endif
    // Already screened at -Fs/4 before the PSRAM copy. Only one channel
    // is in use, so reuse the preallocated single-channel workspace.
    const w32d_cand_t ch10 = {.ch=10,.variant=0,.rf_khz=2428000,.offset_khz=-4000};
    ++triggers; ++cand_p;
    w32d_decode(raw, IQ_WORDS, 16000000, LO_MHZ, &ch10,
                (uint64_t)seq * IQ_WORDS / 4, emit, &wctr);
    unsigned d = esp_timer_get_time() - p0; if (d > dec_max) dec_max = d;
    { unsigned pt = esp_timer_get_time() - p0; proc_sum += pt; proc_n++; if (pt > proc_max) proc_max = pt; }
    return 0; /* no FFT score on this path */
}
#if SR_DOUBLE_BUF
static uint32_t *dbuf; static volatile uint32_t db_seq; static volatile int64_t db_call; static volatile int db_busy; static TaskHandle_t worker;
static void worker_task(void *arg)
{
    (void)arg;
    for (;;) { ulTaskNotifyTake(pdTRUE, portMAX_DELAY); process(dbuf, db_seq, db_call); __atomic_store_n(&db_busy, 0, __ATOMIC_RELEASE); }
}
#endif
#if SR_STEP6E
typedef struct { uint32_t seq; int64_t call; float ratio; uint8_t idx; } qitem_t;
#if SR_STEP6G
#undef SR_QDEPTH
#if HEADLESS_USB_ONLY
#define SR_QDEPTH 1
#else
#define SR_QDEPTH SR_PSRAM_QDEPTH
#endif
#endif
static uint32_t *qbuf[SR_QDEPTH]; static unsigned qn; static QueueHandle_t q_free, q_full;
static void q_worker(void *arg)
{
#if TRACE_ON
    perf_dsp=xTaskGetCurrentTaskHandle();
#endif
    (void)arg; qitem_t it;
    for (;;) {
        xQueueReceive(q_full, &it, portMAX_DELAY);
        float sc = process(qbuf[it.idx], it.seq, it.call);
#if SR_STEP6K
        { static int64_t ly; int64_t t = esp_timer_get_time(); if (t - ly >= SR_YIELD_US) { vTaskDelay(1); ly = esp_timer_get_time(); } }
#endif
        if (sc >= W32D_THRESHOLD) { h_hit[rbin(it.ratio)]++; if (it.ratio < hit_min) hit_min = it.ratio; }
        xQueueSend(q_free, &it.idx, portMAX_DELAY);
    }
}
#endif

#if SR_STEP6H
static async_memcpy_handle_t mcp; static SemaphoreHandle_t dma_done; static uint32_t *stage;
static qitem_t dma_item; static volatile int64_t dma_t0; static volatile uint64_t dma_sum; static volatile uint32_t dma_n; static volatile unsigned dma_mx;
static bool IRAM_ATTR dma_cb(async_memcpy_handle_t h, async_memcpy_event_t *e, void *arg)
{
    (void)h; (void)e; (void)arg; BaseType_t hp = pdFALSE;
    unsigned d = esp_timer_get_time() - dma_t0; dma_sum += d; dma_n++; if (d > dma_mx) dma_mx = d;
    xQueueSendFromISR(q_full, &dma_item, &hp); xSemaphoreGiveFromISR(dma_done, &hp);
    return hp == pdTRUE;
}
#endif
#include "survey.inc"
#include "ch10_gate.h"
#if LO_MHZ != 2424 || IQ_WORDS != 16380
#error CH10 filter requires the 2424 MHz, 16380-word configuration
#endif
void app_main(void)
{
    ESP_LOGI("sr", "esp32-send-receive step6 wide32-detect S3 X2T-N live decode (IDF 6.2, studio manual power only) lo=%u thr=%u", LO_MHZ, SR_THRESHOLD);
    ESP_ERROR_CHECK(esp_event_loop_create_default());
#if SR_STEP6M
    /* No external UART pins on the Waveshare board. */
#endif
#if SR_STEP6N
    /* Defer USB commands until the panel has been initialized. */
#endif
#if SR_RX_RFTEST
    ESP_ERROR_CHECK(sr_tx_init_no_play());
    printf("@MODE {\"rx\":\"rftest\",\"wifi_driver\":false}\n");
#else
    ESP_ERROR_CHECK(sr_rx_wifi_init());
    printf("@MODE {\"rx\":\"wifi\",\"wifi_driver\":true}\n");
#endif
#if HEADLESS_USB_ONLY
    // The step6F decoder owns its workspace. No legacy m8f diagnostic buffers.
    ESP_ERROR_CHECK(w32d_init(IQ_WORDS) ? ESP_ERR_NO_MEM : ESP_OK);
#else
    fw = heap_caps_malloc(sizeof(*fw), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    iq = heap_caps_malloc(2 * (IQ_WORDS / 4 + 4), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!fw || !iq || m8f_init(&coef, 16000000, -500) || w32d_init(IQ_WORDS)) { printf("@ERR {\"init\":\"dsp\"}\n"); for (;;) vTaskDelay(1000); }
#endif
    sr_rx_prepare(LO_MHZ);
    { sr_stats_t st; int rr = sr_rx_capture(16380, &st); printf("@RAW {\"rc\":%d,\"nonzero\":%u,\"rms_i\":%.2f,\"rms_q\":%.2f,\"mean_i\":%.2f,\"mean_q\":%.2f}\n", rr, st.nonzero, st.rms_i, st.rms_q, st.mean_i, st.mean_q); }
    printf("@START {\"lo_mhz\":%u,\"rate\":16000000,\"samples\":%u,\"threshold\":%u,\"w32_threshold\":%.1f,\"idle_every\":%u,\"heap\":%u,\"tx\":false}\n",
           LO_MHZ, IQ_WORDS, SR_THRESHOLD, (double)W32D_THRESHOLD, IDLE_EVERY, (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT));
    uint32_t errors = 0, idles = 0, frames_p = 0, win_p = 0;
    unsigned idle_rx_max = 0; uint64_t busy = 0;
#if SR_DOUBLE_BUF
    dbuf = heap_caps_malloc(IQ_WORDS * 4, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!dbuf || xTaskCreatePinnedToCore(worker_task, "w32proc", 16384, NULL, 5, &worker, 1) != pdPASS) { printf("@ERR {\"init\":\"dbuf\"}\n"); for (;;) vTaskDelay(1000); }
#endif
#if SR_STEP6E
#if HEADLESS_USB_ONLY
    // The hardware IQ window belongs to the decoder until it returns the token.
    qn = 1;
    qbuf[0] = (uint32_t *)sr_rx_buffer();
#else
    for (qn = 0; qn < SR_QDEPTH; qn++) {
#if SR_STEP6G
#if SR_STEP6I
        if (heap_caps_get_free_size(MALLOC_CAP_SPIRAM) < QB_BYTES + SR_PSRAM_MARGIN) break;
#endif
        if (!(qbuf[qn] = heap_caps_aligned_alloc(64, QB_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT))) break;
#else
        if (heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) < IQ_WORDS * 4 + 40000) break;
        if (!(qbuf[qn] = heap_caps_malloc(IQ_WORDS * 4, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT))) break;
#endif
    }
#endif
    q_free = xQueueCreate(SR_QDEPTH, 1); q_full = xQueueCreate(SR_QDEPTH, sizeof(qitem_t));
    for (uint8_t k = 0; k < qn; k++) xQueueSend(q_free, &k, 0);
    if (!qn || !q_free || !q_full || xTaskCreatePinnedToCore(q_worker, "w32proc", 16384, NULL, 5, NULL, 1) != pdPASS) { printf("@ERR {\"init\":\"queue\"}\n"); for (;;) vTaskDelay(1000); }
    printf("@MODE {\"step6e\":1,\"qdepth\":%u,\"qreq\":%u,\"shadow\":%d,\"floor_ratio\":%.2f,\"heap\":%u}\n", qn, SR_QDEPTH, SR_PREGATE_SHADOW, (double)SR_FLOOR_RATIO, (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT));
    float floor_e = 0; (void)floor_e;
#endif
    printf("@MODE {\"double_buf\":%d,\"yield_every\":%u}\n", SR_DOUBLE_BUF, SR_YIELD_EVERY);
#if SR_STEP6G
    printf("@MODE {\"step6g\":1,\"psram_qdepth\":%u,\"psram_free\":%u,\"internal_free\":%u}\n", qn,
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
#if SR_STEP6H
    { async_memcpy_config_t mc = ASYNC_MEMCPY_DEFAULT_CONFIG(); mc.backlog = 2; mc.dma_burst_size = SR_STEP6K ? 64 : 32;
      stage = heap_caps_aligned_alloc(64, QB_BYTES, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
      dma_done = xSemaphoreCreateBinary();
      esp_err_t me = stage && dma_done ? esp_async_memcpy_install(&mc, &mcp) : ESP_ERR_NO_MEM;
      if (me != ESP_OK) { printf("@ERR {\"init\":\"async_memcpy\",\"err\":%d}\n", me); for (;;) vTaskDelay(1000); }
      xSemaphoreGive(dma_done);
      printf("@MODE {\"step6h\":1,\"dma_bytes\":%u,\"internal_free\":%u}\n", QB_BYTES, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL)); }
    uint64_t wait_sum = 0; unsigned wait_mx = 0; uint32_t dma_err = 0;
#endif
    uint64_t cap_sum = 0, cpy_sum = 0, rst_sum = 0, rx_sum = 0, loop_sum = 0; uint32_t cap_n = 0, cpy_n = 0, rst_n = 0;
    unsigned cap_mx = 0, cpy_mx = 0, rst_mx = 0, loop_mx = 0, q_hw = 0, q_hw_all = 0;
#endif
    v24_start();
#if !HEADLESS_USB_ONLY
    panel_start();
#endif
    tx_cmd_start();
    int64_t t_start = esp_timer_get_time(), t_stat = t_start;
    for (;;) {
#if SR_STEP6O
        if (tx_cmd_poll_fire()) {   /* RX -> TX (one-shot playback) -> RX */
            uint32_t orf, ocpu, play; sr_tx_idle_enter(&orf, &ocpu, &play);
            int64_t i0 = esp_timer_get_time(); sr_rx_prepare(LO_MHZ);
            printf("@TXRX {\"win\":%" PRIu32 ",\"rx_restore_us\":%u,\"play\":\"%08" PRIx32 "\",\"owner_cpu\":\"%08" PRIx32 "\"}\n",
                   win_seq, (unsigned)(esp_timer_get_time() - i0), play, ocpu);
        }
#endif
#if SR_STEP6L
        /* adaptive pacing: never capture without a free slot -> windows are never discarded; core0 waits for core1 */
        if (uxQueueMessagesWaiting(q_free) == 0) { uint8_t pk; int64_t p0 = esp_timer_get_time(); paced++;
            // A busy display may temporarily starve the RX decoder on CPU1.
            // Poll the TX handoff again even if no RX buffer became available.
            BaseType_t avail = xQueuePeek(q_free, &pk, 1); unsigned pw = esp_timer_get_time() - p0; paced_us += pw; if (pw > paced_us_mx) paced_us_mx = pw;
            if (avail != pdTRUE) continue; }
#endif
        if(scanning()){scan_tick();vTaskDelay(1);continue;}
        uint32_t us; int64_t a = esp_timer_get_time();
        // Engine done flag plus sequential DMA tail check, as in survey mode.
        int r = sr_rx_raw_fast(IQ_WORDS, true, &us);
#if SR_STEP6G
        { unsigned c = esp_timer_get_time() - a; cap_sum += c; rx_sum += us; cap_n++; if (c > cap_mx) cap_mx = c; }
#endif
        win_call_us = a; win_seq++;
        if (r) { errors++; if (errors < 10) printf("@ERR {\"win\":%" PRIu32 ",\"capture\":%d,\"us\":%" PRIu32 "}\n", win_seq, r, us); }
        else {
            windows++;
            const int64_t tg = esp_timer_get_time();
            const bool candidate = ch10_candidate(sr_rx_buffer(), IQ_WORDS);
            gate_time += esp_timer_get_time() - tg; ++gate_count;
            if (!candidate) ++gated;
            else {
#if SR_STEP6E
#if SR_STEP6F
            { uint8_t idx; float ratio = 0;
              if (xQueueReceive(q_free, &idx, 0) != pdTRUE) { dropped++; qfull++; }
              else {
#if SR_STEP6G
                     int64_t m0 = esp_timer_get_time();
#endif
#if SR_STEP6H
                     /* previous DMA (stage->PSRAM) normally finished during this capture */
                     xSemaphoreTake(dma_done, portMAX_DELAY);
                     { unsigned w = esp_timer_get_time() - m0; wait_sum += w; if (w > wait_mx) wait_mx = w; m0 = esp_timer_get_time(); }
                     memcpy(stage, sr_rx_buffer(), IQ_WORDS * 4);          /* internal->internal, fast */
                     dma_item = (qitem_t){ win_seq, a, ratio, idx }; dma_t0 = esp_timer_get_time();
                     if (esp_async_memcpy(mcp, qbuf[idx], stage, QB_BYTES, dma_cb, NULL) != ESP_OK) {
                         dma_err++; memcpy(qbuf[idx], stage, IQ_WORDS * 4); xQueueSend(q_full, &dma_item, 0); xSemaphoreGive(dma_done); }
#else
#if !HEADLESS_USB_ONLY
                     memcpy(qbuf[idx], sr_rx_buffer(), IQ_WORDS * 4);
#endif
                     qitem_t it = { win_seq, a, ratio, idx }; xQueueSend(q_full, &it, 0);
#if HEADLESS_USB_ONLY
                     // Neither a new capture nor TX playback may overwrite an in-flight RX window.
                     xQueuePeek(q_free, &idx, portMAX_DELAY);
#endif
#endif
#if SR_STEP6G
                     { unsigned m = esp_timer_get_time() - m0; cpy_sum += m; cpy_n++; if (m > cpy_mx) cpy_mx = m;
                       unsigned w = uxQueueMessagesWaiting(q_full); if (w > q_hw) q_hw = w; if (w > q_hw_all) q_hw_all = w; }
#endif
              } }
#else
            { uint64_t med, mx = w32d_chunk_energy(sr_rx_buffer(), IQ_WORDS, &med);
              if (floor_e <= 0) floor_e = med ? med : 1;
              else if (med < 2 * floor_e) floor_e = floor_e * 0.99f + med * 0.01f;
              float ratio = mx / floor_e; if (ratio > ratio_max) ratio_max = ratio; h_all[rbin(ratio)]++;
              uint8_t idx;
              if (!SR_PREGATE_SHADOW && ratio < SR_FLOOR_RATIO) gated++;
              else if (xQueueReceive(q_free, &idx, 0) != pdTRUE) { dropped++; qfull++; }
              else { memcpy(qbuf[idx], sr_rx_buffer(), IQ_WORDS * 4);
                     qitem_t it = { win_seq, a, ratio, idx }; xQueueSend(q_full, &it, 0); } }
#endif
#elif SR_DOUBLE_BUF
            if (__atomic_load_n(&db_busy, __ATOMIC_ACQUIRE)) dropped++;
            else { memcpy(dbuf, sr_rx_buffer(), IQ_WORDS * 4); db_seq = win_seq; db_call = a;
                   __atomic_store_n(&db_busy, 1, __ATOMIC_RELEASE); xTaskNotifyGive(worker); }
#else
            process(sr_rx_buffer(), win_seq, a);
#endif
            }
        }
        if (win_seq % IDLE_EVERY == 0) {
            uint32_t orf, ocpu, play; sr_tx_idle_enter(&orf, &ocpu, &play);
            int64_t i0 = esp_timer_get_time(); sr_rx_prepare(LO_MHZ);
            unsigned ir = esp_timer_get_time() - i0; if (ir > idle_rx_max) idle_rx_max = ir;
#if SR_STEP6G
            rst_sum += ir; rst_n++; if (ir > rst_mx) rst_mx = ir;
#endif
            idles++;
            if (play || REG_READ(0x60033d64)) printf("@ERR {\"play_nonzero\":\"0x%08" PRIx32 "\"}\n", play);
        }
        busy += esp_timer_get_time() - a;
#if SR_STEP6G
        { static int64_t prev; int64_t n0 = esp_timer_get_time(); if (prev) { unsigned l = n0 - prev; loop_sum += l; if (l > loop_mx) loop_mx = l; } prev = n0; }
#endif
        int64_t now = esp_timer_get_time();
        if (now - t_stat >= STATS_MS * 1000) {
            double wall = now - t_stat;
            printf("@CH10 {\"t_us\":%" PRId64 ",\"watching\":%d,\"gate_avg_us\":%u,\"passed_total\":%" PRIu32 "}\n",
                   now, 0, gate_count ? (unsigned)(gate_time/gate_count) : 0, windows-gated);
            gate_count=0; gate_time=0;
            printf("@STATS {\"t_us\":%" PRId64 ",\"windows\":%" PRIu32 ",\"triggers\":%" PRIu32 ",\"frames\":%" PRIu32
                   ",\"period_windows\":%" PRIu32 ",\"period_frames\":%" PRIu32 ",\"duty\":%.4f,\"busy\":%.3f,\"capture_errors\":%" PRIu32
                   ",\"idle_switches\":%" PRIu32 ",\"idle_rx_max_us\":%u,\"peak_max\":%u,\"decode_max_us\":%u,\"score_max\":%.2f,\"candidates\":%u,\"detect_max_us\":%u,\"cw_reject\":%u,\"pre_reject\":%u,\"dropped\":%" PRIu32 ",\"pregate\":%d,\"gated\":%" PRIu32 ",\"ratio_max\":%.2f,\"play\":\"0x%08" PRIx32
                   "\",\"owner\":\"0x%08" PRIx32 "\",\"heap_min\":%u,\"tx\":false}\n",
                   now, windows, triggers, frames_total, windows - win_p, frames_total - frames_p,
                   (windows - win_p) * WINDOW_US / wall, busy / wall, errors, idles, idle_rx_max, peak_max, dec_max, (double)score_max, cand_p, det_max, wctr.cw_reject, wctr.pre_reject, dropped, 1, gated, (double)ratio_max,
                   REG_READ(0x60033d64), REG_READ(0x600c101c), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT));
#if SR_STEP6G
            printf("@PERF {\"proc_n\":%u,\"detect_avg_us\":%u,\"proc_avg_us\":%u,\"proc_max_us\":%u,\"qdepth\":%u,\"q_hw\":%u,\"q_hw_all\":%u,\"q_now\":%u,"
                   "\"cap_n\":%u,\"cap_avg_us\":%u,\"cap_max_us\":%u,\"rx_us_avg\":%u,\"copy_avg_us\":%u,\"copy_max_us\":%u,\"restart_n\":%u,\"restart_avg_us\":%u,\"restart_max_us\":%u,"
                   "\"loop_avg_us\":%u,\"loop_max_us\":%u,\"int_free\":%u,\"int_min\":%u,\"psram_free\":%u}\n",
                   (unsigned)proc_n, proc_n ? (unsigned)(det_sum / proc_n) : 0, proc_n ? (unsigned)(proc_sum / proc_n) : 0, proc_max, qn, q_hw, q_hw_all, (unsigned)uxQueueMessagesWaiting(q_full),
                   (unsigned)cap_n, cap_n ? (unsigned)(cap_sum / cap_n) : 0, cap_mx, cap_n ? (unsigned)(rx_sum / cap_n) : 0, cpy_n ? (unsigned)(cpy_sum / cpy_n) : 0, cpy_mx,
                   (unsigned)rst_n, rst_n ? (unsigned)(rst_sum / rst_n) : 0, rst_mx, cap_n ? (unsigned)(loop_sum / cap_n) : 0, loop_mx,
                   (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
#if SR_STEP6H
#if SR_STEP6I
            { uint32_t st[W32D_NST]; for (unsigned k = 0; k < W32D_NST; k++) { st[k] = w32d_st[k]; w32d_st[k] = 0; }
              unsigned dn = proc_n ? proc_n : 1, mhz = 240; /* us per processed window (avg) */
              printf("@STAGE {\"n\":%u,\"unpack\":%u,\"dchann\":%u,\"fft\":%u,\"maxhold\":%u,\"score32\":%u,\"coarse\":%u,\"preamble\":%u,\"ddc\":%u,\"gx\":%u}\n", dn,
                     (unsigned)(st[0]/mhz/dn),(unsigned)(st[1]/mhz/dn),(unsigned)(st[2]/mhz/dn),(unsigned)(st[3]/mhz/dn),(unsigned)(st[4]/mhz/dn),
                     (unsigned)(st[5]/mhz/dn),(unsigned)(st[6]/mhz/dn),(unsigned)(st[7]/mhz/dn),(unsigned)(st[8]/mhz/dn)); }
#endif
            printf("@DMA {\"n\":%u,\"dma_avg_us\":%u,\"dma_max_us\":%u,\"wait_avg_us\":%u,\"wait_max_us\":%u,\"stage_copy_avg_us\":%u,\"dma_err\":%u,\"sentinel\":\"tail16\"}\n",
                   (unsigned)dma_n, dma_n ? (unsigned)(dma_sum / dma_n) : 0, dma_mx, cpy_n ? (unsigned)(wait_sum / cpy_n) : 0, wait_mx, cpy_n ? (unsigned)(cpy_sum / cpy_n) : 0, (unsigned)dma_err);
            dma_sum = 0; dma_n = 0; dma_mx = 0; wait_sum = 0; wait_mx = 0;
#if SR_STEP6L
            printf("@PACE {\"paced\":%" PRIu32 ",\"paced_ms\":%u,\"paced_max_us\":%" PRIu32 ",\"dropped\":%" PRIu32 ",\"qfull\":%" PRIu32 ",\"fft\":\"2x4r256\"}\n",
                   paced, (unsigned)(paced_us / 1000), paced_us_mx, dropped, qfull);
            paced_us_mx = 0;
#endif
#endif
            det_sum = proc_sum = 0; proc_n = 0; proc_max = 0; q_hw = 0;
            cap_sum = cpy_sum = rst_sum = rx_sum = loop_sum = 0; cap_n = cpy_n = rst_n = 0; cap_mx = cpy_mx = rst_mx = loop_mx = 0;
#elif SR_STEP6F
            printf("@PERF {\"proc_n\":%u,\"detect_avg_us\":%u,\"proc_avg_us\":%u,\"proc_max_us\":%u,\"qdepth\":%u}\n", (unsigned)proc_n,
                   proc_n ? (unsigned)(det_sum / proc_n) : 0, proc_n ? (unsigned)(proc_sum / proc_n) : 0, proc_max, qn);
            det_sum = proc_sum = 0; proc_n = 0; proc_max = 0;
#elif SR_STEP6E
            printf("@RATIO {\"edges\":[1.1,1.2,1.3,1.5,2,3,5,10,30],\"all\":[%u,%u,%u,%u,%u,%u,%u,%u,%u,%u],\"hit\":[%u,%u,%u,%u,%u,%u,%u,%u,%u,%u],\"hit_min\":%.3f,\"floor\":%.0f}\n",
                   (unsigned)h_all[0],(unsigned)h_all[1],(unsigned)h_all[2],(unsigned)h_all[3],(unsigned)h_all[4],(unsigned)h_all[5],(unsigned)h_all[6],(unsigned)h_all[7],(unsigned)h_all[8],(unsigned)h_all[9],
                   (unsigned)h_hit[0],(unsigned)h_hit[1],(unsigned)h_hit[2],(unsigned)h_hit[3],(unsigned)h_hit[4],(unsigned)h_hit[5],(unsigned)h_hit[6],(unsigned)h_hit[7],(unsigned)h_hit[8],(unsigned)h_hit[9],
                   (double)(hit_min > 1e8f ? 0 : hit_min), (double)floor_e);
            memset((void *)h_all, 0, sizeof(h_all)); memset((void *)h_hit, 0, sizeof(h_hit)); hit_min = 1e9f;
#endif
            win_p = windows; frames_p = frames_total; peak_max = 0; dec_max = 0; score_max = 0; ratio_max = 0; cand_p = 0; det_max = 0; busy = 0; t_stat = now;
        }
#if SR_STEP6K
        { static int64_t ly; if (now - ly >= SR_YIELD_US) { vTaskDelay(1); ly = esp_timer_get_time(); } }
#else
        if (win_seq % SR_YIELD_EVERY == 0) vTaskDelay(1);
#endif
    }
}
