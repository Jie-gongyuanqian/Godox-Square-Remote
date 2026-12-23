#pragma once
/* mirror selected @-lines (@FRAME/@STATS/@PERF/@PACE) to UART1 TX=GPIO17 @115200 for the 01S display.
   Never blocks: line is queued into the UART driver TX ring only if it fits whole, else dropped (counted). */
#include <stdarg.h>
#include <stdint.h>
void um_init(void);
int um_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
uint32_t um_sent(void);
uint32_t um_dropped(void);
int um_read(uint8_t *buf, int cap, int timeout_ms);   /* UART1 RX (GPIO18) bytes from the 01S */
