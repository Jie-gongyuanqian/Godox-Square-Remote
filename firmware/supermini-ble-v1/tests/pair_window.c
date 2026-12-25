// SPDX-License-Identifier: GPL-3.0-or-later
// Host test compiled with the real window, gate and GPIO polling functions.
// The simulated clock, GPIO, NVS, BLE stack and crypto results never touch hardware.
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>

enum {
    BOOT_PIN = 0,
    NONE = 65535,
    BLE_ERR_REM_USER_CONN_TERM = 19,
    PSA_SUCCESS = 0,
    ESP_OK = 0,
    ESP_FAIL = 1,
    BLE_GATT_ACCESS_OP_READ_CHR = 1,
    BLE_GATT_ACCESS_OP_WRITE_CHR = 2,
    BLE_ATT_ERR_INSUFFICIENT_AUTHOR = 8,
    BLE_ATT_ERR_INSUFFICIENT_RES = 17,
    BLE_ATT_ERR_UNLIKELY = 14,
    PUBLIC_BYTES = 65,
    ALG = 1
};
static int connection = NONE, key_id, queue, resets, rotations, loads, terminations, flashes,
           changed;
static bool closing, needs_advert, prepared, proof_valid, pressed_now, on, broadcasting;
static uint8_t address[6], envelope[125];
static uint64_t millis;
static char nonce[25];
static struct {
    const char *phase, *error;
} receipt;
typedef struct {
    uint8_t data[125];
    size_t len;
} Block;
struct ble_gatt_access_ctxt {
    int op;
    unsigned offset;
    Block *om;
};
#define OS_MBUF_PKTLEN(b) ((b)->len)
#define ESP_ERROR_CHECK(x) assert((x) == ESP_OK)
static int64_t esp_timer_get_time(void) { return (int64_t)(millis * 1000); }
static int gpio_get_level(int pin) {
    assert(pin == BOOT_PIN);
    return !pressed_now;
}
static int ble_gap_adv_active(void) { return broadcasting; }
static void ble_gap_adv_stop(void) { broadcasting = false; }
static void ble_gap_terminate(int h, int reason) {
    assert(connection == h && reason == BLE_ERR_REM_USER_CONN_TERM);
    connection = NONE;
    terminations++;
}
static void finish(bool ok) {
    assert(!ok);
    changed = 0;
}
static void xQueueReset(int q) {
    assert(q == queue);
    resets++;
}
static void replace_key(void) { rotations++; }
static int psa_destroy_key(int k) { return k == key_id ? PSA_SUCCESS : ESP_FAIL; }
static void load_key(void) { loads++; }
static int ble_hs_id_set_rnd(uint8_t *p) { return p != address; }
static void light(bool v) {
    on = v;
    if (on)
        flashes++;
}
static int os_mbuf_append(Block *b, const uint8_t *p, size_t len) {
    assert(len <= sizeof b->data);
    memcpy(b->data, p, len);
    b->len = len;
    return 0;
}
static int os_mbuf_copydata(Block *b, int start, int len, uint8_t *dest) {
    assert(start == 0 && len == (int)b->len);
    memcpy(dest, b->data, len);
    return 0;
}
static bool wrap_key(const uint8_t *peer) { return peer[0] == 4; }
static int uxTaskGetStackHighWaterMark(void *arg) { return 0; }
static int psa_mac_verify(int k, int alg, uint8_t *text, int n, uint8_t *bytes, int len) {
    assert(len == 16 && k == key_id && alg == ALG && !memcmp(text, "PAIR1|", 6));
    return proof_valid ? PSA_SUCCESS : ESP_FAIL;
}

#include "gate_under_test.h"
static void sample(uint64_t ms, bool low) {
    millis = ms;
    pressed_now = low;
    poll_button();
}
static void link(void) {
    connection = 7;
    pairing_link = window_open() && !held;
    key_read = false;
    prepared = false;
}
static int access_pair(int op, Block *b) {
    struct ble_gatt_access_ctxt ctx = {.op = op, .om = b};
    return pair_access(7, 0, &ctx, NULL);
}
static void check_closed(void) {
    Block empty = {0};
    assert(access_pair(BLE_GATT_ACCESS_OP_READ_CHR, &empty) == 0 && empty.len == 0);
    assert(access_pair(BLE_GATT_ACCESS_OP_WRITE_CHR, &empty) == BLE_ATT_ERR_INSUFFICIENT_AUTHOR);
}
int main(void) {
    link();
    check_closed();
    sample(0, true);
    sample(9000, true);
    sample(9010, false);
    assert(!window_open() && !rotations);
    sample(9100, true);
    sample(11099, false);
    assert(!window_open() && !terminations);
    changed = 1;
    sample(12000, true);
    sample(13999, true);
    assert(!window_open());
    sample(14000, true);
    assert(held && window_open() && terminations == 1 && !changed && resets == 1);
    sample(14060, false);
    assert(!held && needs_advert);
    for (unsigned i = 14100; i < 15000; i += 25)
        sample(i, false);
    assert(flashes >= 3);
    link();
    sample(43999, false);
    assert(window_open());
    sample(44000, false);
    assert(!window_open() && !on && terminations == 2);
    check_closed();
    sample(45000, true);
    sample(47000, true);
    sample(47030, false);
    link();
    Block hello = {.data = {4}, .len = 65}, reply = {0}, proof = {.len = 16};
    assert(!access_pair(BLE_GATT_ACCESS_OP_READ_CHR, &reply) && !reply.len);
    assert(!access_pair(BLE_GATT_ACCESS_OP_WRITE_CHR, &hello));
    assert(!access_pair(BLE_GATT_ACCESS_OP_READ_CHR, &reply) && reply.len == 125);
    check_closed(); // no second read; invalid confirmation cannot close a valid window
    assert(window_open());
    assert(access_pair(BLE_GATT_ACCESS_OP_WRITE_CHR, &proof) == BLE_ATT_ERR_INSUFFICIENT_AUTHOR);
    proof_valid = true;
    assert(!access_pair(BLE_GATT_ACCESS_OP_WRITE_CHR, &proof));
    assert(!window_open());
    check_closed();
    sample(50000, true);
    sample(52000, true);
    sample(57999, true);
    assert(rotations == 0);
    sample(58000, true);
    sample(59100, true);
    assert(rotations == 1 && loads == 1);
    sample(59200, false);
    sample(87999, false);
    assert(window_open());
    sample(88000, false);
    assert(!window_open());
    uint64_t base = UINT32_MAX - 9000u;
    sample(base, true);
    sample(base + 2000, true);
    sample(base + 2050, false);
    sample(base + 31999, false);
    assert(window_open());
    sample(base + 32000, false);
    assert(!window_open());
    puts("PASS: host BOOT timing, old connection, pairing gate, proof, timeout, rotation, timer "
         "rollover.");
}
