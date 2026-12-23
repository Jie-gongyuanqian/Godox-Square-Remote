#include "uart_mirror.h"
#include <stdio.h>
#include <string.h>
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#define UM_UART UART_NUM_1
#define UM_TX 17
#define UM_RX 18
#define UM_TXBUF 8192
static volatile int um_ok; static volatile uint32_t n_sent, n_drop;
void um_init(void) {
    uart_config_t c = { .baud_rate = 115200, .data_bits = UART_DATA_8_BITS, .parity = UART_PARITY_DISABLE,
                        .stop_bits = UART_STOP_BITS_1, .flow_ctrl = UART_HW_FLOWCTRL_DISABLE, .source_clk = UART_SCLK_DEFAULT };
    if (uart_driver_install(UM_UART, 1024, UM_TXBUF, 0, NULL, 0) != ESP_OK) return;
    uart_param_config(UM_UART, &c);
    uart_set_pin(UM_UART, UM_TX, UM_RX, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    um_ok = 1;
}
static int wanted(const char *s) {
    return !strncmp(s, "@FRAME ", 7) || !strncmp(s, "@STATS ", 7) || !strncmp(s, "@PERF ", 6) || !strncmp(s, "@PACE ", 6) ||
           !strncmp(s, "@TXACK ", 7) || !strncmp(s, "@TXDRY ", 7);
}
/* 01S keeps @STATS in char[400]; full line is ~431 chars -> truncated -> invalid JSON on its web page.
   Send a compact @STATS with only whitelisted keys (numeric/bool values copied unchanged). */
static int compact_stats(const char *in, char *out, size_t cap) {
    static const char *keys[] = { "t_us", "windows", "triggers", "frames", "duty", "busy", "capture_errors",
                                  "dropped", "candidates", "decode_max_us", "heap_min", "tx" };
    size_t o = (size_t)snprintf(out, cap, "@STATS {");
    for (unsigned k = 0; k < sizeof keys / sizeof keys[0]; k++) {
        char pat[24]; int pl = snprintf(pat, sizeof pat, "\"%s\":", keys[k]);
        const char *v = strstr(in, pat); if (!v) continue; v += pl;
        size_t vl = strcspn(v, ",}"); if (o + pl + vl + 4 >= cap) return -1;
        if (out[o - 1] != '{') out[o++] = ',';
        memcpy(out + o, pat, pl); o += pl; memcpy(out + o, v, vl); o += vl;
    }
    if (o + 3 >= cap) return -1;
    out[o++] = '}'; out[o++] = '\n'; out[o] = 0; return (int)o;
}
int um_printf(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); int r = vprintf(fmt, ap); va_end(ap);   /* console output unchanged */
    if (!um_ok || fmt[0] != '@') return r;
    char b[720]; va_start(ap, fmt); int n = vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    if (n <= 0 || !wanted(b)) return r;
    if (n >= (int)sizeof b - 1 || b[n - 1] != '\n') { n_drop++; return r; }   /* too long for 01S line buffer */
    char c[256];
    if (!strncmp(b, "@STATS ", 7)) { int m = compact_stats(b, c, sizeof c); if (m <= 0) { n_drop++; return r; } memcpy(b, c, m + 1); n = m; }
    size_t fr = 0;
    if (uart_get_tx_buffer_free_size(UM_UART, &fr) == ESP_OK && fr > (size_t)n + 16) {
        uart_write_bytes(UM_UART, b, n); n_sent++;
    } else n_drop++;
    return r;
}
uint32_t um_sent(void) { return n_sent; }
uint32_t um_dropped(void) { return n_drop; }
int um_read(uint8_t *buf, int cap, int timeout_ms) {
    if (!um_ok) { vTaskDelay(pdMS_TO_TICKS(timeout_ms)); return 0; }
    int n = uart_read_bytes(UM_UART, buf, cap, pdMS_TO_TICKS(timeout_ms)); return n < 0 ? 0 : n;
}
