/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define TX_MAX_FRAMES 100
#define TX_MAX_SAMPLES 16128
#define TX_RATE 40000000
#define TX_AMPLITUDE 192
/* Power is always wire tenths of EV reduction: 0=full,70=1/128,255=disabled. */
typedef struct {
  int mode, enabled, power, ttl, multi_power, count, hz, zoom, hss, model,
      intensity, proportional;
} tx_group_t;
typedef struct {
  int channel, id, table, backoff, repeats, gap_us, beep, lamp;
  tx_group_t groups[5];
} tx_config_t;
typedef struct {
  int target_khz, phy, base_khz, offset_hz, alternate_khz;
  bool conflict;
} tx_rf_t;
typedef struct {
  uint8_t kind;
  uint32_t payload;
} tx_frame_t;
typedef struct {
  uint8_t kind, key;
  const char *status, *label, *sources;
} tx_rule_t;
typedef struct {
  tx_frame_t frames[TX_MAX_FRAMES];
  int count;
} tx_plan_t;
void tx_defaults(tx_config_t *c);
int tx_validate(const tx_config_t *c);
int tx_rf(int channel, int table, tx_rf_t *rf);
int tx_encode(int id, tx_frame_t f, uint8_t bits[97]);
int tx_hex(int id, tx_frame_t f, char *hex, size_t capacity);
int tx_wave(int id, tx_frame_t f, int offset_hz, uint32_t *out, size_t cap);
int tx_plan(const tx_config_t *c, const tx_config_t *sent, bool incremental,
            tx_plan_t *plan);
int tx_event(tx_plan_t *p, const char *name);
const tx_rule_t *tx_rule(tx_frame_t f);
int tx_power_parse(const char *text, int *value);
int tx_set_group(tx_group_t *g, const char *field, const char *value);
int tx_number(const char *s, int low, int high, int *out);
