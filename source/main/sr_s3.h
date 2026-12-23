#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
typedef struct { double mean_i, mean_q, rms_i, rms_q; unsigned nonzero, sentinel; uint32_t us; } sr_stats_t;
esp_err_t sr_rx_wifi_init(void);
void sr_rx_prepare(unsigned mhz);
int sr_rx_capture(unsigned n, sr_stats_t *s);
void sr_tx_idle_enter(uint32_t *owner_rf, uint32_t *owner_cpu, uint32_t *play);
int sr_rx_raw_fast(unsigned n, bool rate16, uint32_t *us);
int sr_rx_raw(unsigned n, bool rate16, uint32_t *us);
const uint32_t *sr_rx_buffer(void);
esp_err_t sr_tx_init_no_play(void);
