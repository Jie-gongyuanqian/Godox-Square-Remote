#pragma once
/* TX RF backend (see tx_init_s3.c sr_tx_fire). */
#include <stdint.h>
typedef struct {
    int64_t entered_us, tone_enter_us, tone_return_us, play_us, stop_enter_us, stopped_us;
    uint32_t control, before, after, play_end, owner_end; int rf_stop;
} sr_tx_report_t;
int sr_tx_fire(const uint32_t *wave, int n, int phy, int backoff_qdb, sr_tx_report_t *t);
/* capture-loop hook (tx_cmd.c): runs a pending armed fire, returns 1 if RF was touched (caller restores RX) */
int tx_cmd_poll_fire(void);
