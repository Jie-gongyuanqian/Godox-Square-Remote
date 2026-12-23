#pragma once
/* Godox 2.4G frame builder (pure C, host-testable). Produces exactly the byte layout the RX emits in @FRAME hex:
   32-bit preamble AAAAAAAA, 16-bit ID word (50024/(id+1)) twice, type byte, payload (D5: 1 byte, A9: group,prop,value),
   then one trailer bit = copy of the last payload bit; remaining bits of the last byte are 0. D5 -> 81 bits, A9 -> 97 bits. */
#include <stdint.h>
#define GX_TX_RAW_MAX 13
/* returns number of bits (81/97) or -1. id: 0 = OFF, 1..99. */
int gx_tx_build(int id, uint8_t kind, uint32_t payload, uint8_t raw[GX_TX_RAW_MAX]);
int gx_tx_hex(const uint8_t *raw, int bits, char *hex, unsigned cap);
