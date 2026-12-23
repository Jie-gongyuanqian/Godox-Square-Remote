/* SPDX-License-Identifier: GPL-3.0-or-later
 * TX-side RF init path for the ESP32-S3 (adapted from the ESP32-S3 IQ-TX
 * RF bring-up for IDF 5.3.5),
 * rebuilt against IDF 6.2 dev. NO TRANSMISSION: everything that radiates
 * (force_txon_mode(1..), esp_phy_wifi_tx_tone, PLAY BIT31) is compiled only
 * when SR_ENABLE_TX_PLAY=1, which defaults to 0 and must not be enabled here.
 */
#include <stdint.h>
#include "esp_check.h"
#include "esp_log.h"
#include "esp_phy_cert_test.h"
#include "esp_phy_init.h"
#include "esp_private/periph_ctrl.h"
#include "esp_private/wifi.h"
#include "esp_rom_sys.h"
#include "esp_wifi.h"
#include "heap_memory_layout.h"
#include "soc/periph_defs.h"
#include "soc/soc.h"

#ifndef SR_ENABLE_TX_PLAY
#define SR_ENABLE_TX_PLAY 0
#endif
#ifndef SR_STEP6O
#define SR_STEP6O 0
#endif
#if SR_ENABLE_TX_PLAY && !SR_STEP6O
#error "TX play is only allowed in the step6o build (SR_STEP6O=1)."
#endif

#define SRAM_BASE 0x3fcd0000u
#define SRAM_END 0x3fce0000u
#define OWNER 0x600c101cu
#define ADC 0x60033d5cu
#define PLAY 0x60033d64u
SOC_RESERVE_MEMORY_REGION(SRAM_BASE, SRAM_END, sr_s3_rf_sram);

extern void rom_pbus_debugmode(void), rom_pbus_workmode(void);
extern void rom_pbus_xpd_tx_on(unsigned, unsigned), rom_pbus_xpd_tx_off(void);
extern void rom_pbus_xpd_rx_off(void);
extern void rom_set_txclk_en(unsigned), rom_set_rxclk_en(unsigned), rom_dac_rate_set(unsigned);
extern void rom_loopback_mode_en(unsigned), rom_set_loopback_gain(unsigned, unsigned, unsigned);
extern void force_txon_mode(unsigned, unsigned, unsigned), stop_tx_tone(unsigned);
extern void set_chanfreq(unsigned, unsigned);

static uint32_t owner_idle;
static int owner_idle_set;
static const char *TAG = "sr_txinit";

/* Function-pointer table forces the linker to resolve every closed symbol the
 * full TX path uses, including ones only called inside the disabled play path. */
typedef void (*fp_t)(void);
volatile fp_t sr_tx_symbol_table[] = {
    (fp_t)rom_pbus_debugmode, (fp_t)rom_pbus_workmode, (fp_t)rom_pbus_xpd_tx_on,
    (fp_t)rom_pbus_xpd_tx_off, (fp_t)rom_pbus_xpd_rx_off, (fp_t)rom_set_txclk_en,
    (fp_t)rom_set_rxclk_en, (fp_t)rom_dac_rate_set, (fp_t)rom_loopback_mode_en,
    (fp_t)rom_set_loopback_gain, (fp_t)force_txon_mode, (fp_t)stop_tx_tone,
    (fp_t)set_chanfreq, (fp_t)esp_phy_wifi_tx_tone, (fp_t)esp_phy_rftest_config,
    (fp_t)esp_phy_rftest_init, (fp_t)esp_phy_tx_contin_en, (fp_t)esp_phy_cbw40m_en,
    (fp_t)esp_phy_enable, (fp_t)esp_wifi_power_domain_on,
};

static void sr_rf_idle(void)
{
    REG_WRITE(PLAY, 0);
    REG_WRITE(ADC, 0);
    stop_tx_tone(0);
    force_txon_mode(0, 0, 0); /* 0 = TX forced OFF */
    rom_loopback_mode_en(0);
    rom_pbus_xpd_tx_off();
    rom_pbus_xpd_rx_off();
    rom_set_txclk_en(0);
    rom_set_rxclk_en(0);
    rom_pbus_workmode();
    REG_WRITE(OWNER, owner_idle);
}

esp_err_t sr_tx_init_no_play(void)
{
    wifi_init_config_t wifi = WIFI_INIT_CONFIG_DEFAULT();
    wifi.nvs_enable = false;
    wifi.static_rx_buf_num = 4;
    wifi.dynamic_rx_buf_num = 8;
    wifi.dynamic_tx_buf_num = 8;
    ESP_RETURN_ON_ERROR(esp_wifi_init(&wifi), TAG, "init");
    ESP_RETURN_ON_ERROR(esp_wifi_set_storage(WIFI_STORAGE_RAM), TAG, "storage");
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA), TAG, "mode");
    ESP_RETURN_ON_ERROR(esp_wifi_start(), TAG, "start"); /* calibration */
    ESP_RETURN_ON_ERROR(esp_wifi_set_ps(WIFI_PS_NONE), TAG, "ps");
    ESP_RETURN_ON_ERROR(esp_wifi_stop(), TAG, "stop");
    ESP_RETURN_ON_ERROR(esp_wifi_deinit(), TAG, "deinit"); /* unload */
    esp_wifi_power_domain_on();
    periph_module_enable(PERIPH_WIFI_MODULE);
    esp_phy_enable(PHY_MODEM_WIFI);
    esp_phy_rftest_config(1);
    esp_phy_rftest_init();
    esp_phy_tx_contin_en(false);
    esp_phy_cbw40m_en(false);
    owner_idle = REG_READ(OWNER) & ~15u;
    sr_rf_idle();
#define DUMPREGS(tag) ESP_LOGI(TAG, "REG %s owner=0x%08lx play=0x%08lx nco40=0x%08lx nco44=0x%08lx nco4c=0x%08lx", tag, \
        (unsigned long)REG_READ(OWNER), (unsigned long)REG_READ(PLAY), (unsigned long)REG_READ(0x60006040), \
        (unsigned long)REG_READ(0x60006044), (unsigned long)REG_READ(0x6000604c))
    DUMPREGS("before_nco");
    /* NCO-disable register setup (bit18 clear) - register write only, no TX. */
    REG_CLR_BIT(0x60006040, BIT(18));
    REG_CLR_BIT(0x60006044, BIT(18));
    REG_CLR_BIT(0x6000604c, BIT(18));
    /* SRAM ownership handoff to RF engine and back; PLAY stays 0 (no BIT31). */
    DUMPREGS("after_nco");
    REG_WRITE(PLAY, 0);
    REG_WRITE(OWNER, owner_idle | 4u);
    DUMPREGS("owner_rf");
    esp_rom_delay_us(10);
    REG_WRITE(OWNER, owner_idle);
    DUMPREGS("owner_cpu");
    ESP_LOGI(TAG, "init done, owner=0x%08lx play=0x%08lx (no TX)",
             (unsigned long)REG_READ(OWNER), (unsigned long)REG_READ(PLAY));
    return ESP_OK;
}

/* Enter the TX-init idle state while Wi-Fi stays in NULL/promiscuous
 * RX mode. No esp_wifi_deinit, no rftest re-init, no PLAY BIT31: radio TX
 * forced off, NCO bit18 cleared, SRAM owner handed to RF and back. */
void sr_tx_idle_enter(uint32_t *owner_rf, uint32_t *owner_cpu, uint32_t *play)
{
    if (!owner_idle_set) { owner_idle = REG_READ(OWNER) & ~15u; owner_idle_set = 1; }
    sr_rf_idle();
    REG_CLR_BIT(0x60006040, BIT(18));
    REG_CLR_BIT(0x60006044, BIT(18));
    REG_CLR_BIT(0x6000604c, BIT(18));
    REG_WRITE(PLAY, 0);
    REG_WRITE(OWNER, owner_idle | 4u);
    *owner_rf = REG_READ(OWNER);
    esp_rom_delay_us(10);
    REG_WRITE(OWNER, owner_idle);
    *owner_cpu = REG_READ(OWNER);
    *play = REG_READ(PLAY);
}

#if SR_STEP6O
/* TX RF backend (iq_backend_load/start/stop
 * + executor send()), single one-shot playback (m2_loop=false, 40 MHz DAC clock).
 * Note: no esp_wifi_deinit / rftest re-init here - the Wi-Fi driver stays in
 * NULL/promiscuous RX state (rftest-mode RX does not work). Caller restores RX with sr_tx_idle_enter +
 * sr_rx_prepare afterwards. Must be called from the capture task (RX dump engine idle). */
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "tx_rf_s3.h"
static inline void fence(void) { __asm__ __volatile__("memw" ::: "memory"); }
int sr_tx_fire(const uint32_t *wave, int n, int phy, int backoff_qdb, sr_tx_report_t *t)
{
    if (!wave || n <= 0 || n > 16128 || (n % 256) || phy < 1 || phy > 13) return -1;
    if (!owner_idle_set) { owner_idle = REG_READ(OWNER) & ~15u; owner_idle_set = 1; }
    sr_rf_idle();                                  /* == iq_tx_stop() before load */
    REG_WRITE(OWNER, owner_idle);                  /* iq_backend_load */
    volatile uint32_t *dest = (volatile uint32_t *)SRAM_BASE;
    for (int i = 0; i < n; i++) dest[i] = wave[i];
    fence();
    t->entered_us = esp_timer_get_time();          /* iq_backend_start, dac_clock=1 (40 MHz) */
    set_chanfreq(2412 + 5 * (phy - 1), 0);
    stop_tx_tone(0);
    rom_pbus_debugmode();
    rom_set_txclk_en(1);
    rom_dac_rate_set(1);
    rom_pbus_xpd_tx_on(0, 128);
    rom_set_rxclk_en(1);
    rom_set_loopback_gain(0, 0x104, 128);
    rom_loopback_mode_en(1);
    force_txon_mode(1, 0, 10);
    esp_rom_delay_us(20);
    rom_loopback_mode_en(0);
    t->tone_enter_us = esp_timer_get_time();
    esp_phy_wifi_tx_tone(1, phy, backoff_qdb);
    t->tone_return_us = esp_timer_get_time();
    rom_set_txclk_en(1);
    rom_set_rxclk_en(0);
    rom_dac_rate_set(1);
    REG_CLR_BIT(0x60006040, BIT(18));
    REG_CLR_BIT(0x60006044, BIT(18));
    REG_CLR_BIT(0x6000604c, BIT(18));
    REG_WRITE(ADC, 0);
    REG_WRITE(PLAY, 0);
    REG_WRITE(OWNER, owner_idle | 4u);
    uint32_t control = (uint32_t)n | (((uint32_t)n & 255u) << 20);   /* no BIT19: m2_loop=false */
    REG_WRITE(PLAY, control);
    fence();
    REG_WRITE(PLAY, control | BIT(31));
    fence();
    t->play_us = esp_timer_get_time();
    t->control = control;
    unsigned mask = portSET_INTERRUPT_MASK_FROM_ISR();  /* tx_executor.c send() */
    t->before = REG_READ(PLAY);
    esp_rom_delay_us((n + 39) / 40 + 100);
    t->after = REG_READ(PLAY);
    t->stop_enter_us = esp_timer_get_time();
    sr_rf_idle();                                  /* iq_backend_stop */
    t->stopped_us = esp_timer_get_time();
    t->play_end = REG_READ(PLAY);
    t->owner_end = REG_READ(OWNER);
    portCLEAR_INTERRUPT_MASK_FROM_ISR(mask);
    t->rf_stop = (t->play_end == 0);
    return t->rf_stop ? 0 : -2;
}
#endif
