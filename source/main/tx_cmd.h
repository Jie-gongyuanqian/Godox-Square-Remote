#pragma once
/* @TXCMD line protocol from the 01S (UART1 RX = GPIO18, 115200). Default build is DRY-RUN:
   frames are built and logged as @TXDRY, never radiated. Real RF needs the SR_STEP6O build
   (SR_TX_ENABLE=1) plus a runtime arm. */
void tx_cmd_start(void);
