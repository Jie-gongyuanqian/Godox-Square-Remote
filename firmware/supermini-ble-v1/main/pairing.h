// SPDX-License-Identifier: GPL-3.0-or-later
// Called on the app task except for pair_access and GAP events. Key changes
// only with advertising stopped, gate closed and previous central detached.
#pragma once
#include "bootloader_random.h"
#include "driver/gpio.h"
#include "driver/rmt_tx.h"
#include "driver/rmt_encoder.h"
#define PAIR_NAME "SquareP1"
#define BOOT_PIN GPIO_NUM_0
#ifndef PIXEL_PIN
#define PIXEL_PIN GPIO_NUM_48
#endif
static rmt_channel_handle_t pixel;
static rmt_encoder_handle_t encoder;
static void light(bool enabled) {
    // 10 MHz, 24 WS2812 GRB bits, amber; leave low between transmissions.
    uint32_t grb = enabled ? 0x071800 : 0;
    rmt_symbol_word_t symbols[24];
    for (int i = 0; i < 24; i++) {
        bool bit = grb & (1u << (23 - i));
        symbols[i] = (rmt_symbol_word_t){
            .level0 = 1, .duration0 = bit ? 8 : 4, .level1 = 0, .duration1 = bit ? 5 : 9};
    }
    rmt_transmit_config_t cfg = {0};
    ESP_ERROR_CHECK(rmt_transmit(pixel, encoder, symbols, sizeof symbols, &cfg));
    ESP_ERROR_CHECK(rmt_tx_wait_all_done(pixel, 100));
}
static void init_button(void) {
    gpio_config_t in = {.pin_bit_mask = 1ULL << BOOT_PIN,
                        .mode = GPIO_MODE_INPUT,
                        .pull_up_en = GPIO_PULLUP_ENABLE};
    ESP_ERROR_CHECK(gpio_config(&in));
    rmt_tx_channel_config_t led = {.gpio_num = PIXEL_PIN,
                                   .clk_src = RMT_CLK_SRC_DEFAULT,
                                   .resolution_hz = 10000000,
                                   .mem_block_symbols = 64,
                                   .trans_queue_depth = 1};
    rmt_copy_encoder_config_t copy = {};
    ESP_ERROR_CHECK(rmt_new_tx_channel(&led, &pixel));
    ESP_ERROR_CHECK(rmt_new_copy_encoder(&copy, &encoder));
    ESP_ERROR_CHECK(rmt_enable(pixel));
    light(false);
}
static uint8_t device_key[32];
static void import_key(void) {
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attr, PSA_KEY_TYPE_HMAC);
    psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_SIGN_MESSAGE | PSA_KEY_USAGE_VERIFY_MESSAGE);
    psa_set_key_algorithm(&attr, ALG);
    if (psa_import_key(&attr, device_key, sizeof device_key, &key_id) != PSA_SUCCESS)
        abort();
}
static void replace_key(void) {
    esp_fill_random(device_key, sizeof device_key);
    ESP_ERROR_CHECK(nvs_set_blob(storage, "key1", device_key, sizeof device_key));
    ESP_ERROR_CHECK(nvs_commit(storage));
}
static void load_key(void) {
    if (psa_crypto_init() != PSA_SUCCESS)
        abort();
    size_t count = sizeof device_key;
    esp_err_t err = nvs_get_blob(storage, "key1", device_key, &count);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        bootloader_random_enable();
        replace_key();
        bootloader_random_disable();
    } else if (err != ESP_OK || count != sizeof device_key)
        abort();
    import_key();
    // BLE identity stays fixed across power cycles and changes on revocation.
    uint8_t bytes[16];
    size_t len = 0;
    const uint8_t label[] = "SquareV1/ble-address";
    if (psa_mac_compute(key_id, ALG, label, sizeof label - 1, bytes, sizeof bytes, &len) !=
            PSA_SUCCESS ||
        len != 16)
        abort();
    memcpy(address, bytes, 6);
    address[5] |= 0xc0;
}
#include "envelope.h"
static atomic_uint window_end;
static atomic_bool key_read, held, pairing_link;
static uint32_t uptime_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }
static bool window_open(void) {
    uint32_t end = window_end;
    return end && (int32_t)(end - uptime_ms()) > 0;
}
static int pair_access(uint16_t h, uint16_t a, struct ble_gatt_access_ctxt *ctx, void *arg) {
    // macOS may turn ATT 0x08 reads into an OS security negotiation. Return
    // zero bytes outside the gate. A write is always explicitly refused.
    if (!pairing_link || held || !window_open() || h != connection || closing)
        return ctx->op == BLE_GATT_ACCESS_OP_READ_CHR ? 0 : BLE_ATT_ERR_INSUFFICIENT_AUTHOR;
    if (ctx->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        if (!prepared || (ctx->offset == 0 && key_read) || (ctx->offset && !key_read))
            return 0;
        if (os_mbuf_append(ctx->om, envelope, sizeof envelope))
            return BLE_ATT_ERR_INSUFFICIENT_RES;
        key_read = true;
        return 0;
    }
    if (ctx->op == BLE_GATT_ACCESS_OP_WRITE_CHR && !key_read && !prepared &&
        OS_MBUF_PKTLEN(ctx->om) == PUBLIC_BYTES) {
        uint8_t peer[PUBLIC_BYTES];
        if (os_mbuf_copydata(ctx->om, 0, sizeof peer, peer) || !wrap_key(peer) || !window_open())
            return BLE_ATT_ERR_UNLIKELY;
        prepared = true;
        printf("@PAIR sealed stack=%u\n", (unsigned)uxTaskGetStackHighWaterMark(NULL));
        return 0;
    }
    if (ctx->op != BLE_GATT_ACCESS_OP_WRITE_CHR || !key_read)
        return BLE_ATT_ERR_INSUFFICIENT_AUTHOR;
    uint8_t proof[16];
    char text[40];
    int len = snprintf(text, sizeof text, "PAIR1|%s", nonce);
    if (OS_MBUF_PKTLEN(ctx->om) != 16 || os_mbuf_copydata(ctx->om, 0, 16, proof) ||
        psa_mac_verify(key_id, ALG, (uint8_t *)text, len, proof, sizeof proof) != PSA_SUCCESS ||
        !window_open())
        return BLE_ATT_ERR_INSUFFICIENT_AUTHOR;
    window_end = 0;
    pairing_link = false;
    key_read = false;
    prepared = false;
    printf("@PAIR accepted\n");
    return 0;
}
static void stop_link(void) {
    if (ble_gap_adv_active())
        ble_gap_adv_stop();
    if (connection != NONE)
        ble_gap_terminate(connection, BLE_ERR_REM_USER_CONN_TERM);
}
// Poll from the single writer. Require a released BOOT after startup. During
// long hold the old central cannot read, and no pending preview is committed.
static void poll_button(void) {
    static bool released, pressed, opened, rotated, lit;
    static uint32_t since, edge;
    uint32_t now = uptime_ms();
    bool down = gpio_get_level(BOOT_PIN) == 0;
    if (!released) {
        released = !down;
        return;
    }
    if (down != pressed && now - edge >= 30) {
        pressed = down;
        edge = now;
        if (pressed) {
            since = now;
            opened = rotated = false;
        } else if (opened) {
            held = false;
            needs_advert = true;
        }
    }
    if (pressed && !opened && now - since >= 2000) {
        opened = true;
        held = true;
        window_end = 0;
        pairing_link = false;
        key_read = false;
        stop_link();
        if (changed) {
            finish(false);
            receipt.phase = "error";
            receipt.error = "DISCONNECTED";
        }
        xQueueReset(queue);
        window_end = now + 30000;
        printf("@PAIR open\n");
    }
    if (pressed && opened && !rotated && now - since >= 8000 && connection == NONE &&
        window_open()) {
        // Bluetooth is running and provides the hardware RNG with entropy.
        rotated = true;
        replace_key();
        printf("@PAIR rotate\n");
        ESP_ERROR_CHECK(psa_destroy_key(key_id) == PSA_SUCCESS ? ESP_OK : ESP_FAIL);
        load_key();
        if (ble_hs_id_set_rnd(address))
            abort();
        window_end = now + 30000;
    }
    if (window_end && !window_open()) {
        window_end = 0;
        pairing_link = false;
        key_read = false;
        stop_link();
        needs_advert = true;
        printf("@PAIR expired\n");
    }
    bool next = window_open() && (now / (rotated ? 65 : 125)) % 2;
    if (next != lit) {
        lit = next;
        light(lit);
    }
}
