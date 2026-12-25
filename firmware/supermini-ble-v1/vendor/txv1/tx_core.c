/* SPDX-License-Identifier: GPL-3.0-or-later
 * Independent implementation of Godox 2.4G protocol facts (facts.h). */
#include "tx_core.h"
#include "facts.h"
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int tx_number(const char *s, int low, int high, int *out) {
  if (!s || !*s)
    return -1;
  char *end;
  errno = 0;
  long n = strtol(s, &end, 10);
  if (errno || *end || n < low || n > high)
    return -1;
  *out = (int)n;
  return 0;
}
void tx_defaults(tx_config_t *c) {
  memset(c, 0, sizeof(*c));
  c->channel = 8;
  c->backoff = 60;
  c->repeats = 1;
  c->gap_us = 2000;
  c->beep = -1;
  c->lamp = -1;
  for (int i = 0; i < 5; i++)
    c->groups[i] = (tx_group_t){.mode = 1,
                                .enabled = 0,
                                .power = 70,
                                .ttl = 0,
                                .multi_power = 40,
                                .count = 5,
                                .hz = 10,
                                .zoom = 0};
}
int tx_validate(const tx_config_t *c) {
  if (c->channel < 1 || c->channel > 32 || c->id < 0 || c->id > 99 ||
      c->table < 0 || c->table > 1 || c->backoff < 0 || c->backoff > 120 ||
      c->repeats < 1 || c->repeats > 20 || c->gap_us < 1000 ||
      c->gap_us > 100000 || c->beep < -1 || c->beep > 1 || c->lamp < -1 ||
      c->lamp > 1)
    return -1;
  for (int i = 0; i < 5; i++) {
    const tx_group_t *g = &c->groups[i];
    if (g->mode < 0 || g->mode > 2 || g->enabled < 0 || g->enabled > 1 ||
        g->power < 0 || g->power > 70 || g->multi_power < 0 ||
        g->multi_power > 70 || g->ttl < 0 || g->ttl > 255 || g->count < 1 ||
        g->count > 255 || g->hz < 1 || g->hz > 255 || g->zoom < 0 ||
        g->zoom > 255 || g->hss < 0 || g->hss > 1 || g->model < 0 ||
        g->model > 1 || g->intensity < 0 || g->intensity > 100 ||
        g->proportional < 0 || g->proportional > 1)
      return -1;
  }
  return 0;
}
int tx_rf(int channel, int table, tx_rf_t *r) {
  if (!r || channel < 1 || channel > 32 || table < 0 || table > 1)
    return -1;
  int k = channel - 1;
  r->target_khz = (table ? sekonic : xpro)[k];
  r->alternate_khz = (table ? xpro : sekonic)[k];
  r->conflict = xpro[k] != sekonic[k];
  /* Keep measured CH8 PHY3/+2.513MHz; nearest PHY elsewhere. +13kHz is
     the measured baseline correction, not a calibrated all-channel claim. */
  r->phy = channel == 8 ? 3 : (r->target_khz - 2412000 + 2500) / 5000 + 1;
  if (r->phy < 1)
    r->phy = 1;
  if (r->phy > 13)
    r->phy = 13;
  r->base_khz = 2412000 + 5000 * (r->phy - 1);
  r->offset_hz = (r->target_khz - r->base_khz) * 1000 + 13000;
  return 0;
}
int tx_encode(int id, tx_frame_t f, uint8_t b[97]) {
  if (!b || id < 0 || id > 99 || (f.kind != 0xd5 && f.kind != 0xa9) ||
      f.payload > (f.kind == 0xd5 ? 255u : 0xffffffu))
    return -1;
  uint16_t word = 50024 / (id + 1);
  int n = 0;
  for (int i = 0; i < 32; i++)
    b[n++] = !(i & 1);
  for (int copy = 0; copy < 2; copy++)
    for (int i = 15; i >= 0; i--)
      b[n++] = (word >> i) & 1;
  for (int i = 7; i >= 0; i--)
    b[n++] = (f.kind >> i) & 1;
  for (int i = f.kind == 0xd5 ? 7 : 23; i >= 0; i--)
    b[n++] = (f.payload >> i) & 1;
  b[n] = b[n - 1];
  return n + 1;
}
int tx_hex(int id, tx_frame_t f, char *hex, size_t cap) {
  uint8_t b[97];
  int n = tx_encode(id, f, b);
  if (n < 0 || cap < 25)
    return -1;
  unsigned w = 50024 / (id + 1);
  return snprintf(hex, cap, "AAAAAAAA%04X%04X%02X%0*X", w, w, f.kind,
                  f.kind == 0xd5 ? 2 : 6, (unsigned)f.payload);
}
int tx_wave(int id, tx_frame_t f, int offset, uint32_t *out, size_t cap) {
  uint8_t b[97];
  int n = tx_encode(id, f, b);
  if (n < 0 || !out || (offset < -3000000 || offset > 3000000))
    return -1;
  int active = n * 160, loaded = (active + 255) & ~255;
  if ((size_t)loaded > cap)
    return -1;
  /* 32-bit wrapping DDS phase at a 40MHz clock and a 4096-point sine LUT; no
     cumulative floating phase drift. Padding is zero IQ, never additional RF
     bits. */
  static int16_t sine[4096];
  static bool ready;
  if (!ready) {
    for (int i = 0; i < 4096; i++)
      sine[i] = (int16_t)lround(192 * sin(6.283185307179586 * i / 4096));
    ready = true;
  }
  uint32_t phase = 0;
  uint32_t steps[3];
  for (int k = 0; k < 3; k++) {
    int hz = offset + (k == 0 ? -200000 : k == 2 ? 200000 : 0);
    steps[k] = (uint32_t)(((int64_t)hz * INT64_C(4294967296)) / TX_RATE);
  }
  for (int bit = 0; bit < n; bit++) {
    for (int sample = 0; sample < 160; sample++) {
      phase += steps[sample < 80 ? (b[bit] ? 0 : 2) : 1];
      unsigned idx = ((phase >> 19) + 1) >> 1;
      idx &= 4095;
      out[bit * 160 + sample] = ((uint32_t)sine[(idx + 1024) & 4095] & 1023) |
                                (((uint32_t)sine[idx] & 1023) << 10);
    }
  }
  for (int i = active; i < loaded; i++)
    out[i] = 0;
  return loaded;
}
const tx_rule_t *tx_rule(tx_frame_t f) {
  unsigned key = f.kind == 0xa9 ? (f.payload >> 8) & 255 : f.payload;
  for (size_t i = 0; i < sizeof(rules) / sizeof(*rules); i++)
    if (rules[i].kind == f.kind && rules[i].key == key)
      return &rules[i];
  return NULL;
}
static int add(tx_plan_t *p, int kind, unsigned payload) {
  if (p->count >= TX_MAX_FRAMES)
    return -1;
  p->frames[p->count++] = (tx_frame_t){kind, payload};
  return 0;
}
static int prop(tx_plan_t *p, int group, int key, int value) {
  return add(p, 0xa9, ((10 + group) << 16) | (key << 8) | value);
}
int tx_plan(const tx_config_t *c, const tx_config_t *sent, bool inc,
            tx_plan_t *p) {
  if (!p || tx_validate(c))
    return -1;
  p->count = 0;
  bool full = !inc || !sent || c->channel != sent->channel ||
              c->id != sent->id || c->table != sent->table;
  /* No speculative C0 reset: public values conflict; available through raw. */
  for (int i = 0; i < 5; i++) {
    const tx_group_t *g = &c->groups[i], *o = sent ? &sent->groups[i] : g;
    bool mode = full || g->mode != o->mode || g->enabled != o->enabled;
    int wiremode = g->enabled ? g->mode : 1;
    if (mode && prop(p, i, 0xb1, wiremode))
      return -1;
    if (wiremode == 1) {
      if ((mode || g->power != o->power) &&
          prop(p, i, 0xbc, g->enabled ? g->power : 255))
        return -1;
    }
    if (g->enabled && g->mode == 0) {
      if (mode && prop(p, i, 0xbc, 255))
        return -1;
      if ((mode || g->ttl != o->ttl) && prop(p, i, 0xb9, g->ttl))
        return -1;
    }
    if (g->enabled && g->mode == 2) {
      if ((mode || g->multi_power != o->multi_power) &&
          prop(p, i, 0xbd, g->multi_power))
        return -1;
      if ((mode || g->count != o->count) && prop(p, i, 0xbe, g->count))
        return -1;
      if ((mode || g->hz != o->hz) && prop(p, i, 0xbf, g->hz))
        return -1;
    }
    if ((full || g->zoom != o->zoom) && prop(p, i, 0xb2, g->zoom))
      return -1;
    if ((full || g->hss != o->hss) && prop(p, i, 0xb3, g->hss))
      return -1;
    if ((full || g->intensity != o->intensity) &&
        prop(p, i, 0xd1, g->intensity))
      return -1;
    if ((full || g->proportional != o->proportional) &&
        prop(p, i, 0xd6, g->proportional))
      return -1;
    if ((full || g->model != o->model) && prop(p, i, 0xd3, g->model))
      return -1;
  }
  if (c->beep >= 0 && (full || c->beep != sent->beep) &&
      add(p, 0xd5, 0x80 + c->beep))
    return -1;
  if (c->lamp >= 0 && (full || c->lamp != sent->lamp) &&
      add(p, 0xd5, 0x88 + c->lamp))
    return -1;
  return 0;
}
int tx_event(tx_plan_t *p, const char *name) {
  static const struct {
    const char *name;
    int v;
  } events[] = {{"test", 9},        {"prepare", 0x11},        {"release", 0x21},
                {"ttl-main", 0x19}, {"camera-prepare", 0x1a}, {"shutter", 0x0a},
                {"sleep", 0x30}};
  for (size_t i = 0; i < sizeof(events) / sizeof(*events); i++)
    if (!strcmp(name, events[i].name))
      return add(p, 0xd5, events[i].v);
  return -1;
}
int tx_power_parse(const char *s, int *v) {
  if (!strncmp(s, "raw:", 4))
    return tx_number(s + 4, 0, 70, v);
  if (strncmp(s, "1/", 2))
    return -1;
  char *end;
  long denom = strtol(s + 2, &end, 10);
  if (end == s + 2)
    return -1;
  int stops = -1;
  for (int i = 0; i <= 7; i++)
    if (denom == (1 << i))
      stops = i;
  if (stops < 0)
    return -1;
  int plus = 0;
  if (*end) {
    if (!strcmp(end, "+0.3"))
      plus = 3;
    else if (!strcmp(end, "+0.7"))
      plus = 7;
    else
      return -1;
  }
  *v = stops * 10 - plus;
  return *v < 0 ? -1 : 0;
}
int tx_set_group(tx_group_t *g, const char *f, const char *v) {
  tx_group_t next = *g;
  int n;
  if (!strcmp(f, "mode")) {
    if (!strcmp(v, "OFF"))
      next.enabled = 0;
    else {
      next.enabled = 1;
      if (!strcmp(v, "M"))
        next.mode = 1;
      else if (!strcmp(v, "TTL"))
        next.mode = 0;
      else if (!strcmp(v, "MULTI"))
        next.mode = 2;
      else
        return -1;
    }
  } else if (!strcmp(f, "power") || !strcmp(f, "multi-power")) {
    if (tx_power_parse(v, &n))
      return -1;
    if (!strcmp(f, "multi-power") || next.mode == 2)
      next.multi_power = n;
    else
      next.power = n;
  } else {
    int hi = !strcmp(f, "intensity") ? 100
             : (!strcmp(f, "on") || !strcmp(f, "hss") || !strcmp(f, "model") ||
                !strcmp(f, "proportional"))
                 ? 1
                 : 255;
    int lo = (!strcmp(f, "count") || !strcmp(f, "hz")) ? 1 : 0;
    if (tx_number(v, lo, hi, &n))
      return -1;
    if (!strcmp(f, "on"))
      next.enabled = n;
    else if (!strcmp(f, "ttl"))
      next.ttl = n;
    else if (!strcmp(f, "count"))
      next.count = n;
    else if (!strcmp(f, "hz"))
      next.hz = n;
    else if (!strcmp(f, "zoom"))
      next.zoom = n;
    else if (!strcmp(f, "hss"))
      next.hss = n;
    else if (!strcmp(f, "model"))
      next.model = n;
    else if (!strcmp(f, "intensity"))
      next.intensity = n;
    else if (!strcmp(f, "proportional"))
      next.proportional = n;
    else
      return -1;
  }
  *g = next;
  return 0;
}
