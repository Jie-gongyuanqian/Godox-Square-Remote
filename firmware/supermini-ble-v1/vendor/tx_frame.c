#include "tx_frame.h"
#include <stdio.h>
#include <string.h>
static void put(uint8_t *raw, int *n, uint32_t v, int nb) { for (int i = nb - 1; i >= 0; i--, (*n)++) if ((v >> i) & 1) raw[*n / 8] |= 0x80 >> (*n % 8); }
int gx_tx_build(int id, uint8_t kind, uint32_t payload, uint8_t raw[GX_TX_RAW_MAX]) {
    if (id < 0 || id > 99 || (kind != 0xD5 && kind != 0xA9) || payload > (kind == 0xD5 ? 0xFFu : 0xFFFFFFu)) return -1;
    memset(raw, 0, GX_TX_RAW_MAX);
    int n = 0; uint32_t w = 50024u / (unsigned)(id + 1);
    put(raw, &n, 0xAAAAAAAAu, 32); put(raw, &n, w, 16); put(raw, &n, w, 16); put(raw, &n, kind, 8);
    put(raw, &n, payload, kind == 0xD5 ? 8 : 24);
    put(raw, &n, payload & 1, 1);   /* trailer repeats the last bit */
    return n;
}
int gx_tx_hex(const uint8_t *raw, int bits, char *hex, unsigned cap) {
    int nb = (bits + 7) / 8; if (bits <= 0 || cap < (unsigned)(2 * nb + 1)) return -1;
    for (int i = 0; i < nb; i++) sprintf(hex + 2 * i, "%02X", raw[i]);
    return 2 * nb;
}
