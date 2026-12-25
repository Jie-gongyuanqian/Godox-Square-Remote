// SPDX-License-Identifier: GPL-3.0-or-later
// Single writer: only the application task calls this engine. No RF from GATT.
#pragma once
#include "v24.h"
#include <inttypes.h>

enum { MAX_FRAMES = 32, DEBOUNCE_US = 100000, MAX_CMD = 42, MAX_LINE = 126, SNAP_SIZE = 512 };
typedef struct {
    Profile cfg;
    uint8_t selected, version;
} Stored;
_Static_assert(sizeof(Stored) == 52, "v1 record");
typedef struct {
    tx_frame_t frame;
    uint16_t wait;
} Pulse;
typedef struct {
    Pulse pulses[MAX_FRAMES];
    int count, delay;
} Plan;
typedef struct {
    uint32_t n;
    char cmd[MAX_CMD + 1], mac[33];
} Request;

static View st, saved;
static Plan plan;
static uint8_t selected, saved_selected;
static bool dirty, remote_cmd = true;
static int64_t last_test = -5000000;
static unsigned changed;
static int64_t deadline;
static bool scanning(void) { return false; }
static bool scan_start(void) { return false; }
static void save_lock(bool b) { st.locked = b; }
static const char *persist(Profile c) {
    if (!valid_profile(&c))
        return "INVALID_CONFIG";
    st.cfg = c;
    return NULL;
}
static void pause_ms(int ms) { plan.delay += ms; }
static bool emit_frame(tx_frame_t f) {
    if (plan.count >= MAX_FRAMES || plan.delay > 1000)
        return false;
    if (f.kind != 0xa9 && !(f.kind == 0xd5 && f.payload == 9))
        return false;
    plan.pulses[plan.count++] = (Pulse){f, plan.delay};
    plan.delay = 0;
    return true;
}
// V24.1 dispatcher generates a plan here; playback occurs only after validation.
#include "dispatch.inc"

static bool valid_record(const Stored *s) {
    return s->version == 1 && valid_profile(&s->cfg) && s->selected < 4 &&
           (s->cfg.active & (1 << s->selected)) && s->cfg.usb == 1;
}
static void load_record(Stored s) {
    st = (View){.cfg = s.cfg};
    selected = s.selected;
    saved = st;
    saved_selected = selected;
    changed = deadline = 0;
}
static Stored record(void) { return (Stored){st.cfg, selected, 1}; }
static void finish(bool ok) {
    if (ok) {
        saved = st;
        saved_selected = selected;
    } else {
        st = saved;
        selected = saved_selected;
    }
    changed = 0;
    deadline = 0;
}
static bool parse_request(const char *line, Request *r) {
    const char *s = line;
    if (!take(&s, "{\"n\":") || *s < '1' || *s > '9')
        return false;
    uint64_t n = 0;
    while (*s >= '0' && *s <= '9') {
        n = 10 * n + (*s++ - '0');
        if (n > 2147483647)
            return false;
    }
    r->n = (uint32_t)n;
    if (!take(&s, ",\"cmd\":\""))
        return false;
    size_t k = 0;
    while (*s != '"') {
        if (*s < 32 || *s > 126 || *s == '\\' || k == MAX_CMD)
            return false;
        r->cmd[k++] = *s++;
    }
    if (!k)
        return false;
    r->cmd[k] = 0;
    if (!take(&s, "\",\"mac\":\"") || strlen(s) != 34 || strcmp(s + 32, "\"}"))
        return false;
    if (strspn(s, "0123456789abcdef") != 32)
        return false;
    memcpy(r->mac, s, 32);
    r->mac[32] = 0;
    return true;
}
static bool power_cmd(const char *cmd) {
    return (!strncmp(cmd, "set ", 4) && strlen(cmd) >= 9 && cmd[4] >= 'A' && cmd[4] <= 'D' &&
            !strncmp(cmd + 5, " - ", 3) &&
            (cmd[8] == '1' || !strcmp(cmd + 8, "+") || !strcmp(cmd + 8, "-"))) ||
           !strcmp(cmd, "set link +") || !strcmp(cmd, "set link -");
}
static const char *project(const char *cmd, int64_t now) {
    if (!power_cmd(cmd))
        return "BAD_COMMAND";
    Profile c = operating(&st);
    bool all = cmd[4] == 'l';
    int g = all ? 0 : cmd[4] - 'A';
    if (st.solo && (all || st.solo != (1 << g)))
        return "SOLO_ACTIVE";
    unsigned mask = all ? (visible(&c) & c.live.on) : (1u << g);
    const char *err =
        all ? adjust(&c, mask, cmd[9] == '+' ? 1 : -1, false) : update(&c, g, '-', cmd + 8);
    if (err)
        return err;
    if (st.solo)
        st.audition = c.live;
    else
        st.cfg = c;
    changed |= mask;
    deadline = now + DEBOUNCE_US;
    return NULL;
}
static const char *flush_plan(void) {
    plan = (Plan){0};
    Profile c = operating(&st);
    if (!changed || !broadcast(&c, changed, false, false, emit_frame, pause_ms))
        return "PLAN";
    st.sent |= changed;
    return NULL;
}
static const char *execute(const char *cmd) {
    plan = (Plan){0};
    if (changed)
        return "BUSY";
    if (!strncmp(cmd, "select ", 7) && strlen(cmd) == 8) {
        int g = cmd[7] - 'A';
        if (g < 0 || g > 3 || !(visible(&st.cfg) & (1 << g)))
            return "GROUP";
        if (st.solo && st.solo != (1 << g))
            return "SOLO_ACTIVE";
        selected = g;
        return NULL;
    }
    if (!strncmp(cmd, "addr ", 5)) {
        unsigned ch, id;
        const char *s = cmd + 5;
        if (!take_num(&s, "", &ch) || !take_num(&s, " ", &id) || *s || !ch || ch > 32 || id > 99)
            return "ADDRESS";
        if (st.solo || st.cfg.hss)
            return "BUSY_MODE";
        st.cfg.ch = ch;
        st.cfg.id = id;
        st.sent = 0;
        return NULL;
    }
    // Never expose USB import, factory reset, arbitrary frames or test-all over BLE.
    bool test = !strncmp(cmd, "test ", 5) && strlen(cmd) == 6 && cmd[5] >= 'A' && cmd[5] <= 'D';
    if (!strcmp(cmd, "state"))
        return NULL;
    if (!test && strcmp(cmd, "sync") && strncmp(cmd, "mode ", 5) && strncmp(cmd, "solo ", 5) &&
        strncmp(cmd, "config save ", 12) && strncmp(cmd, "set preset ", 11) &&
        strncmp(cmd, "hss ", 4) && strncmp(cmd, "group ", 6) && strncmp(cmd, "step ", 5))
        return "BAD_COMMAND";
    const char *err = dispatch(cmd);
    if (err)
        return err;
    if (st.solo)
        selected = __builtin_ctz(st.solo);
    if (!(visible(&st.cfg) & (1 << selected)))
        selected = __builtin_ctz(st.cfg.active);
    int triggers = 0;
    for (int i = 0; i < plan.count; i++)
        triggers += plan.pulses[i].frame.kind == 0xd5;
    return triggers != (int)test ? "TRIGGER_GUARD" : NULL;
}

typedef struct {
    char ack[17];
    uint32_t rev;
    int frames;
    const char *phase, *error;
} Receipt;
#define SLOT_FMT "[%u,%u,%u,%u,%u,%u,%u]"
#define SLOT(c, k) (c)->slot_active[k], LVARGS((c)->slot[k]), (((c)->slot_hss >> (k)) & 1)
static int snapshot(char *buf, size_t cap, const char *nonce, uint32_t seq, const Receipt *r) {
    const Profile *c = &st.cfg;
    Profile out = operating(&st);
    int n = snprintf(
        buf, cap,
        "{\"v\":1,\"nonce\":\"%s\",\"n\":%" PRIu32 ",\"rev\":%" PRIu32
        ",\"ack\":\"%s\",\"status\":\"%s\",\"err\":\"%s\",\"frames\":%d,"
        "\"ch\":%u,\"id\":%u,\"sel\":\"%c\",\"step\":%u,\"type\":\"%c%c%c%c\",\"active\":%u,"
        "\"live\":" LEVEL_FMT ",\"out\":" LEVEL_FMT ",\"solo\":%u,\"hss\":%u,\"pre\":[%u,%u,%u,%u],"
        "\"roles\":[%u,%u,%u,%u],\"p\":[" SLOT_FMT "," SLOT_FMT "," SLOT_FMT "," SLOT_FMT "]}\n",
        nonce, seq, r->rev, r->ack, r->phase, r->error, r->frames, c->ch, c->id, 'A' + selected,
        c->step, profile_code(c, 0), profile_code(c, 1), profile_code(c, 2), profile_code(c, 3),
        c->active, LVARGS(c->live), LVARGS(out.live), st.solo, c->hss, c->pre_hss_power[0],
        c->pre_hss_power[1], c->pre_hss_power[2], c->pre_hss_power[3], c->role[0], c->role[1],
        c->role[2], c->role[3], SLOT(c, 0), SLOT(c, 1), SLOT(c, 2), SLOT(c, 3));
    return n > 0 && (size_t)n < cap ? n : 0;
}
