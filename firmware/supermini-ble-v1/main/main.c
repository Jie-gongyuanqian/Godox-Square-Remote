// SPDX-License-Identifier: GPL-3.0-or-later
#include <stdatomic.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_event.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "esp_random.h"
#include "esp_wifi.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "psa/crypto.h"

#include "sr_s3.h"
#include "tx_rf_s3.h"
#include "engine.h"

#if CONFIG_SPIRAM || !CONFIG_ESPTOOLPY_FLASHSIZE_4MB || !CONFIG_IDF_TARGET_ESP32S3
#error ESP32-S3, 4MB flash, no PSRAM required
#endif
#define NAME "SquareV1"
#define UUID(n)                                                                                    \
    BLE_UUID128_INIT(n, 0x2a, 0x07, 0x11, 0x51, 0x53, 0x1d, 0xba, 0xf8, 0x45, 0x84, 0x9a, 0x01,    \
                     0x24, 0x51, 0x53)
#define NONE BLE_HS_CONN_HANDLE_NONE
static const ble_uuid128_t svc = UUID(0x10), rx = UUID(0x11), tx = UUID(0x12), pair = UUID(0x13);
static uint16_t tx_handle;
static atomic_uint connection = NONE;
static atomic_bool notify_enabled, needs_advert, closing;
static SemaphoreHandle_t mutex, host_stopped;
static QueueHandle_t queue;
static nvs_handle_t storage;
static Stored on_disk;
static uint8_t address[6];
static uint32_t wave[TX_MAX_SAMPLES] __attribute__((aligned(16)));
static psa_key_id_t key_id;
#define ALG PSA_ALG_TRUNCATED_MAC(PSA_ALG_HMAC(PSA_ALG_SHA_256), 16)
static char nonce[25];
static uint32_t seq;
static Receipt receipt = {.phase = "boot", .error = ""};
typedef struct {
    char bytes[SNAP_SIZE];
    int size;
} Message;
static Message published, read_image;
static char line[MAX_LINE + 1];
static unsigned used;
static int64_t partial_time;
typedef struct {
    char body[MAX_LINE + 1];
    int64_t time;
} Input;

#include "pairing.h"
static void to_hex(char *out, const uint8_t *bytes, size_t count) {
    const char *h = "0123456789abcdef";
    for (size_t i = 0; i < count; i++) {
        out[i * 2] = h[bytes[i] >> 4];
        out[i * 2 + 1] = h[bytes[i] & 15];
    }
    out[count * 2] = 0;
}
static bool authenticated(const Request *r) {
    char text[120];
    uint8_t tag[16];
    int len = snprintf(text, sizeof text, "RX1|%s|%" PRIu32 "|%u|%u|%s", nonce, r->n, st.cfg.ch,
                       st.cfg.id, r->cmd);
    if (len <= 0 || len >= sizeof text)
        return false;
    for (int i = 0; i < 16; i++) {
        char b[] = {r->mac[i * 2], r->mac[i * 2 + 1], 0};
        tag[i] = (uint8_t)strtoul(b, NULL, 16);
    }
    return psa_mac_verify(key_id, ALG, (uint8_t *)text, len, tag, sizeof tag) == PSA_SUCCESS;
}
static void publish(void) {
    Message m = {0};
    m.size = snapshot(m.bytes, sizeof m.bytes, nonce, seq, &receipt);
    if (!m.size || m.size + 42 >= SNAP_SIZE)
        abort();
    // Sign the exact bytes of the unsigned JSON, excluding the LF.
    uint8_t tag[16];
    size_t count = 0;
    if (psa_mac_compute(key_id, ALG, (uint8_t *)m.bytes, m.size - 1, tag, 16, &count) !=
            PSA_SUCCESS ||
        count != 16)
        abort();
    char mac[33];
    to_hex(mac, tag, 16);
    int pos = m.size - 2;
    m.size = pos + snprintf(m.bytes + pos, SNAP_SIZE - pos, ",\"sig\":\"%s\"}\n", mac);
    xSemaphoreTake(mutex, portMAX_DELAY);
    published = m;
    xSemaphoreGive(mutex);
}
// Chunk a single LF-terminated snapshot; Read is the recovery path after a missed notify.
static void push(void) {
    unsigned h = connection;
    if (h == NONE || !notify_enabled)
        return;
    int room = (int)ble_att_mtu(h) - 3;
    if (room < 20)
        return;
    for (int i = 0; i < published.size;) {
        int n = published.size - i;
        if (n > room)
            n = room;
        bool sent = false;
        for (int tries = 0; tries < 5 && connection == h && notify_enabled; tries++) {
            struct os_mbuf *om = ble_hs_mbuf_from_flat(published.bytes + i, n);
            if (om && ble_gatts_notify_custom(h, tx_handle, om) == 0) {
                sent = true;
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(4));
        }
        if (!sent)
            return;
        i += n;
    }
}
static atomic_bool subscription;
static int access_chr(uint16_t h, uint16_t a, struct ble_gatt_access_ctxt *ctx, void *arg) {
    if (ctx->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        // NimBLE slices this buffer itself for Read Blob. Freeze it across all offsets.
        if (!ctx->offset) {
            xSemaphoreTake(mutex, portMAX_DELAY);
            read_image = published;
            xSemaphoreGive(mutex);
        }
        return os_mbuf_append(ctx->om, read_image.bytes, read_image.size)
                   ? BLE_ATT_ERR_INSUFFICIENT_RES
                   : 0;
    }
    if (ctx->op != BLE_GATT_ACCESS_OP_WRITE_CHR || held || window_end || pairing_link || closing ||
        h != connection)
        return BLE_ATT_ERR_UNLIKELY;
    int n = OS_MBUF_PKTLEN(ctx->om);
    int64_t now = esp_timer_get_time();
    if (now - partial_time > 1500000)
        used = 0;
    partial_time = now;
    if (n < 1 || used + n > MAX_LINE || os_mbuf_copydata(ctx->om, 0, n, line + used)) {
        used = 0;
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    }
    for (unsigned i = used; i < used + n; i++) {
        if ((unsigned char)line[i] < 32 && !(line[i] == '\n' && i == used + n - 1)) {
            used = 0;
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        }
    }
    used += n;
    if (line[used - 1] != '\n')
        return 0;
    Input msg = {.time = now};
    memcpy(msg.body, line, used - 1);
    used = 0;
    return xQueueSend(queue, &msg, 0) == pdTRUE ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}
static const struct ble_gatt_svc_def services[] = {
    {.type = BLE_GATT_SVC_TYPE_PRIMARY,
     .uuid = &svc.u,
     .characteristics =
         (struct ble_gatt_chr_def[]){{.uuid = &rx.u,
                                      .access_cb = access_chr,
                                      .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP},
                                     {.uuid = &tx.u,
                                      .access_cb = access_chr,
                                      .val_handle = &tx_handle,
                                      .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY},
                                     {.uuid = &pair.u,
                                      .access_cb = pair_access,
                                      .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE},
                                     {0}}},
    {0}};
static int gap(struct ble_gap_event *e, void *arg) {
    switch (e->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (e->connect.status)
            needs_advert = true;
        else {
            used = 0;
            connection = e->connect.conn_handle;
            if (held)
                ble_gap_terminate(connection, BLE_ERR_REM_USER_CONN_TERM);
            else if (window_open()) {
                key_read = false;
                pairing_link = true;
                prepared = false;
            }
        }
        break;
    case BLE_GAP_EVENT_SUBSCRIBE:
        if (e->subscribe.attr_handle == tx_handle) {
            notify_enabled = e->subscribe.cur_notify;
            subscription = notify_enabled;
        }
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        prepared = false;
        if (key_read)
            window_end = 0;
        pairing_link = false;
        key_read = false;
        notify_enabled = false;
        subscription = false;
        connection = NONE;
        if (!closing)
            needs_advert = true;
        break;
    default:
        break;
    }
    return 0;
}
static void advertise(void) {
    if (held || connection != NONE || closing || ble_gap_adv_active())
        return;
    xQueueReset(queue);
    uint8_t rnd[12];
    esp_fill_random(rnd, 12);
    to_hex(nonce, rnd, 12);
    seq = 0;
    publish();
    struct ble_hs_adv_fields f = {0};
    f.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    f.uuids128 = (ble_uuid128_t *)&svc;
    f.num_uuids128 = 1;
    f.uuids128_is_complete = 1;
    f.name = (uint8_t *)(window_open() ? PAIR_NAME : NAME);
    f.name_len = strlen(NAME);
    f.name_is_complete = 1;
    struct ble_gap_adv_params params = {.conn_mode = BLE_GAP_CONN_MODE_UND,
                                        .disc_mode = BLE_GAP_DISC_MODE_GEN};
    int rc = ble_gap_adv_set_fields(&f);
    if (!rc)
        rc = ble_gap_adv_start(BLE_OWN_ADDR_RANDOM, NULL, BLE_HS_FOREVER, &params, gap, NULL);
    if (rc) {
        printf("@ADV error=%d\n", rc);
        vTaskDelay(pdMS_TO_TICKS(100));
        needs_advert = true;
    } else
        printf("@ADV ready heap=%lu stack=%u\n", (unsigned long)esp_get_free_heap_size(),
               (unsigned)uxTaskGetStackHighWaterMark(NULL));
}
static void synced(void) {
    if (ble_hs_id_set_rnd(address))
        esp_restart();
    needs_advert = true;
}
static void host(void *unused) {
    nimble_port_run();
    xSemaphoreGive(host_stopped);
    nimble_port_freertos_deinit();
}
static void start(void) {
    closing = false;
    needs_advert = false;
    subscription = false;
    notify_enabled = false;
    ESP_ERROR_CHECK(nimble_port_init());
    ble_hs_cfg.sync_cb = synced;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_mitm = 0;
    ble_hs_cfg.sm_bonding = 0;
    ble_hs_cfg.sm_io_cap = BLE_HS_IO_NO_INPUT_OUTPUT;
    ble_svc_gap_init();
    ble_svc_gatt_init();
    if (ble_svc_gap_device_name_set(NAME) || ble_gatts_count_cfg(services) ||
        ble_gatts_add_svcs(services))
        abort();
    nimble_port_freertos_init(host);
}
static bool pause_host(void) {
    closing = true;
    // Let ATT deliver the final queued ACK before yielding the shared transmitter.
    vTaskDelay(pdMS_TO_TICKS(130));
    if (connection != NONE)
        ble_gap_terminate(connection, BLE_ERR_REM_USER_CONN_TERM);
    for (int i = 0; connection != NONE && i < 250; i++)
        vTaskDelay(pdMS_TO_TICKS(10));
    if (connection != NONE || nimble_port_stop() ||
        !xSemaphoreTake(host_stopped, pdMS_TO_TICKS(2500)))
        return false;
    vTaskDelay(pdMS_TO_TICKS(50));
    return nimble_port_deinit() == ESP_OK;
}
static bool play(void) {
    tx_rf_t rf;
    if (tx_rf(st.cfg.ch, 0, &rf))
        return false;
    ESP_ERROR_CHECK(sr_rx_wifi_init());
    sr_rx_prepare(2424);
    bool ok = true;
    for (int i = 0; i < plan.count; i++) {
        Pulse p = plan.pulses[i];
        if (p.wait)
            vTaskDelay(pdMS_TO_TICKS(p.wait));
        int n = tx_wave(st.cfg.id, p.frame, rf.offset_hz, wave, TX_MAX_SAMPLES);
        sr_tx_report_t report = {0};
        int rc = n <= 0 ? -1 : sr_tx_fire(wave, n, rf.phy, 60, &report);
        printf("@FRAME %02x %06lx rc=%d stop=%d\n", p.frame.kind, (unsigned long)p.frame.payload,
               rc, report.rf_stop);
        // Stop on the first fault. A trigger is never retried.
        if (rc || !report.rf_stop) {
            ok = false;
            break;
        }
        receipt.frames++;
        uint32_t a, b, c;
        sr_tx_idle_enter(&a, &b, &c);
        sr_rx_prepare(2424);
    }
    ESP_ERROR_CHECK(esp_wifi_set_promiscuous(false));
    ESP_ERROR_CHECK(esp_wifi_stop());
    ESP_ERROR_CHECK(esp_wifi_deinit());
    return ok;
}
static bool save(Stored s) {
    if (!valid_record(&s))
        return false;
    if (!memcmp(&s, &on_disk, sizeof s))
        return true;
    if (nvs_set_blob(storage, "cfg", &s, sizeof s) != ESP_OK || nvs_commit(storage) != ESP_OK)
        return false;
    on_disk = s;
    return true;
}
static void complete(const char *err) {
    bool rf = !err && plan.count > 0;
    if (rf) {
        receipt.error = "";
        receipt.phase = "rf";
        publish();
        push();
        if (!pause_host())
            esp_restart();
        if (!play())
            err = "TX_FAILED";
    }
    if (!err && !save(record()))
        err = "NVS";
    finish(!err);
    receipt.phase = err ? "error" : "ok";
    receipt.error = err ? err : "";
    if (!err)
        receipt.rev++;
    printf("@RESULT %s %s rev=%lu frames=%d\n", receipt.phase, receipt.error,
           (unsigned long)receipt.rev, receipt.frames);
    if (rf)
        start();
    else {
        publish();
        push();
    }
}
static void load(void) {
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(nvs_open("sqble1", NVS_READWRITE, &storage));
    Stored s = {0};
    size_t bytes = sizeof s;
    esp_err_t rc = nvs_get_blob(storage, "cfg", &s, &bytes);
    if (rc == ESP_ERR_NVS_NOT_FOUND) {
        s = (Stored){.cfg = factory, .version = 1};
        s.cfg.ch = 11;
        s.cfg.id = 7;
        s.cfg.step = 10;
        if (!save(s))
            abort();
    } else {
        ESP_ERROR_CHECK(rc);
        if (bytes != sizeof s || !valid_record(&s))
            abort();
        on_disk = s;
    }
    load_record(s);
}
static void process(Input *in) {
    Request r = {0};
    if (!parse_request(in->body, &r) || r.n <= seq || !authenticated(&r)) {
        // Do not replace a genuine receipt with an unauthenticated one.
        printf("@REJECT format/auth/sequence\n");
        push();
        return;
    }
    // Commands other than power are barriers. Each client waits for the
    // preceding final receipt; rejecting a barrier cannot cancel that burst.
    if (changed && !power_cmd(r.cmd)) {
        push();
        return;
    }
    seq = r.n;
    const char *err = NULL;
    if (esp_timer_get_time() - in->time > 1500000)
        err = "EXPIRED";
    else if (power_cmd(r.cmd))
        err = project(r.cmd, in->time);
    else
        err = execute(r.cmd);
    if (err && changed) {
        // Keep the already validated burst and its correlation id.
        receipt.error = err;
        publish();
        push();
        return;
    }
    memcpy(receipt.ack, r.mac, 16);
    receipt.ack[16] = 0;
    receipt.frames = 0;
    receipt.error = "";
    if (changed) {
        receipt.phase = "preview";
        publish();
        push();
        return;
    }
    complete(err);
}
void app_main(void) {
    load();
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    init_button();
    load_key();
    host_stopped = xSemaphoreCreateBinary();
    mutex = xSemaphoreCreateMutex();
    queue = xQueueCreate(16, sizeof(Input));
    if (!host_stopped || !mutex || !queue)
        abort();
    start();
    for (;;) {
        poll_button();
        if (atomic_exchange(&needs_advert, false)) {
            if (changed) {
                finish(false);
                receipt.phase = "error";
                receipt.error = "DISCONNECTED";
            }
            advertise();
        }
        if (atomic_exchange(&subscription, false))
            push();
        Input msg;
        if (xQueueReceive(queue, &msg, pdMS_TO_TICKS(5)) == pdTRUE && connection != NONE && !held &&
            !window_end && !pairing_link)
            process(&msg);
        if (changed && esp_timer_get_time() >= deadline && !uxQueueMessagesWaiting(queue)) {
            complete(connection == NONE ? "DISCONNECTED" : flush_plan());
        }
    }
}
