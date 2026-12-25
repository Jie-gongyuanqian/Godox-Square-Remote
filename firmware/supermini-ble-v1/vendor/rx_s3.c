/* SPDX-License-Identifier: GPL-3.0-or-later
 * RX path: single-shot dump-engine capture, adapted from the
 * esp-sdr ESP32-S3 receiver (prepare_rx,
 * capture). Receive-only. IQ_BUFFER window shares the reserved 0x3fcd0000
 * region declared in tx_init_s3.c. */
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include "esp_check.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "soc/soc.h"
#include "sr_s3.h"

#define IQ_BUFFER ((volatile uint32_t *)0x3fcd0000)
#define OWNER 0x600c101cu
#define ADC 0x60033d5cu
#define SENT 0xa5a0055au
extern void stop_tx_tone(unsigned), rom_pbus_workmode(void), rom_pbus_xpd_tx_off(void);
extern void rom_pbus_xpd_rx_on(unsigned), rom_set_rxclk_en(unsigned), set_chanfreq(unsigned, unsigned);
extern void set_rf_freq_offset(unsigned, unsigned, int);
static const char *TAG = "sr_rx";

esp_err_t sr_rx_wifi_init(void)
{
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    cfg.nvs_enable = false;
    cfg.static_rx_buf_num = 4;
    cfg.dynamic_rx_buf_num = 8;
    cfg.dynamic_tx_buf_num = 8;
    ESP_RETURN_ON_ERROR(esp_wifi_init(&cfg), TAG, "init");
    ESP_RETURN_ON_ERROR(esp_wifi_set_storage(WIFI_STORAGE_RAM), TAG, "storage");
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_NULL), TAG, "mode");
    ESP_RETURN_ON_ERROR(esp_wifi_start(), TAG, "start");
    ESP_RETURN_ON_ERROR(esp_wifi_set_ps(WIFI_PS_NONE), TAG, "ps");
    ESP_RETURN_ON_ERROR(esp_wifi_set_promiscuous(true), TAG, "promisc");
    ESP_RETURN_ON_ERROR(esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE), TAG, "chan");
    return ESP_OK;
}

void sr_rx_prepare(unsigned mhz)
{
    /* esp-sdr s3_tune (no per-LO recalibration, no alternate LO): Wi-Fi
     * channel frequencies tune directly, others via 2412 + PLL offset. */
    bool channel = (mhz >= 2412 && mhz <= 2472 && (mhz - 2412) % 5 == 0) || mhz == 2484;
    set_chanfreq(channel ? mhz : 2412, 0);
    if (!channel) set_rf_freq_offset(0, mhz, 0);
    stop_tx_tone(1);
    rom_pbus_workmode();
    rom_pbus_xpd_tx_off();
    rom_pbus_xpd_rx_on(1);
    rom_set_rxclk_en(1);
    esp_rom_delay_us(3000);
}

/* Raw dump-engine window. rate16=true selects native 16 MS/s (bit16), else 80 MS/s.
 * Returns 0 ok, 1 timeout, 2 sentinel left; *us = engine call duration. */
int sr_rx_raw(unsigned n, bool rate16, uint32_t *us)
{
    for (unsigned j = 0; j < n; j++) IQ_BUFFER[j] = SENT;
    uint32_t owner = REG_READ(OWNER);
    int64_t t0 = esp_timer_get_time();
    REG_WRITE(ADC, 0);
    REG_WRITE(0x60033d90, 0 | (1u << 6) | (2u << 12) | (3u << 18));
    REG_WRITE(OWNER, (owner & ~15u) | 4u);
    uint32_t ctrl = 0x80000000u | (rate16 ? (1u << 16) : 0) | n;
    REG_WRITE(ADC, ctrl);
    REG_WRITE(ADC, ctrl | (1u << 19));
    REG_WRITE(ADC, ctrl);
    while (!(REG_READ(ADC) & (1u << 18)) && esp_timer_get_time() - t0 < 20000) {}
    bool done = (REG_READ(ADC) & (1u << 18)) != 0;
    *us = (uint32_t)(esp_timer_get_time() - t0);
    REG_WRITE(ADC, 0);
    REG_WRITE(OWNER, owner);
    if (!done) return 1;
    for (unsigned j = 0; j < n; j++) if (IQ_BUFFER[j] == SENT) return 2;
    return 0;
}
/* same engine sequence as sr_rx_raw but only a 16-word tail sentinel
 * (engine fills sequentially; done bit + overwritten tail => full window). */
int sr_rx_raw_fast(unsigned n, bool rate16, uint32_t *us)
{
    unsigned t = n < 16 ? n : 16;
    for (unsigned j = n - t; j < n; j++) IQ_BUFFER[j] = SENT;
    uint32_t owner = REG_READ(OWNER);
    int64_t t0 = esp_timer_get_time();
    REG_WRITE(ADC, 0);
    REG_WRITE(0x60033d90, 0 | (1u << 6) | (2u << 12) | (3u << 18));
    REG_WRITE(OWNER, (owner & ~15u) | 4u);
    uint32_t ctrl = 0x80000000u | (rate16 ? (1u << 16) : 0) | n;
    REG_WRITE(ADC, ctrl);
    REG_WRITE(ADC, ctrl | (1u << 19));
    REG_WRITE(ADC, ctrl);
    while (!(REG_READ(ADC) & (1u << 18)) && esp_timer_get_time() - t0 < 20000) {}
    bool done = (REG_READ(ADC) & (1u << 18)) != 0;
    *us = (uint32_t)(esp_timer_get_time() - t0);
    REG_WRITE(ADC, 0);
    REG_WRITE(OWNER, owner);
    if (!done) return 1;
    for (unsigned j = n - t; j < n; j++) if (IQ_BUFFER[j] == SENT) return 2;
    return 0;
}
const uint32_t *sr_rx_buffer(void) { return (const uint32_t *)IQ_BUFFER; }

/* Returns 0 ok, 1 timeout, 2 sentinel left. 80 MS/s native, n <= 16380. */
int sr_rx_capture(unsigned n, sr_stats_t *s)
{
    for (unsigned j = 0; j < n; j++) IQ_BUFFER[j] = SENT;
    uint32_t owner = REG_READ(OWNER);
    int64_t t0 = esp_timer_get_time();
    REG_WRITE(ADC, 0);
    REG_WRITE(0x60033d90, 0 | (1u << 6) | (2u << 12) | (3u << 18));
    REG_WRITE(OWNER, (owner & ~15u) | 4u);
    uint32_t ctrl = 0x80000000u | n;
    REG_WRITE(ADC, ctrl);
    REG_WRITE(ADC, ctrl | (1u << 19));
    REG_WRITE(ADC, ctrl);
    while (!(REG_READ(ADC) & (1u << 18)) && esp_timer_get_time() - t0 < 20000) {}
    bool done = (REG_READ(ADC) & (1u << 18)) != 0;
    s->us = (uint32_t)(esp_timer_get_time() - t0);
    REG_WRITE(ADC, 0);
    REG_WRITE(OWNER, owner);
    if (!done) return 1;
    double si = 0, sq = 0, pi = 0, pq = 0;
    unsigned nz = 0, left = 0;
    for (unsigned j = 0; j < n; j++) {
        uint32_t w = IQ_BUFFER[j];
        if (w == SENT) left++;
        int i = (int)((w & 0x3ffu) ^ 0x200u) - 0x200;
        int q = (int)(((w >> 10) & 0x3ffu) ^ 0x200u) - 0x200;
        if (i || q) nz++;
        si += i; sq += q; pi += (double)i * i; pq += (double)q * q;
    }
    s->mean_i = si / n; s->mean_q = sq / n;
    s->rms_i = sqrt(pi / n); s->rms_q = sqrt(pq / n);
    s->nonzero = nz; s->sentinel = left;
    return left ? 2 : 0;
}
