idf_component_register(SRCS "main.c" "panel.c" "preview.c" "detect_w32.c" "tx_init_s3.c" "rx_s3.c" "dsp/fast_ddc.c" "dsp/wide32_dsp.c" "dsp/godox_rx.c" "w32_fast.c" "uart_mirror.c" "tx_frame.c" "tx_cmd.c" "txv1/tx_core.c"
    INCLUDE_DIRS "." "dsp"
    LDFRAGMENTS "linker_6k.lf"
    PRIV_REQUIRES nvs_flash esp_event esp_wifi esp_phy esp_hw_support esp_system esp_rom heap esp_timer esp-dsp esp_driver_dma esp_driver_uart esp_driver_usb_serial_jtag hal)
# Build variant switch (tools/build_s3.sh flips it in a staged copy; never edit it here):
#   SR_STEP6O 0 (default): RX-only live decode, no RF transmit code path is compiled.
#   SR_STEP6O 1 ("step6o-web", release/step6o-web.bin): adds the TX RF backend, the @TXCMD parser on UART1
#     (GPIO18), the UART1 mirror for the ESP-01S web UI (GPIO17) and the optimised RX pipeline
#     (PSRAM queue, bit-exact fast scoring, mixed-radix FFT, hot DSP in IRAM). TX still needs a runtime arm.
set(SR_STEP6O 1)
if(SR_STEP6O)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE SR_STEP6O=1 SR_TX_ENABLE=1 SR_ENABLE_TX_PLAY=1 SR_STEP6N=1 SR_STEP6M=1 SR_STEP6L=1 SR_STEP6K=1 SR_STEP6J=1 SR_STEP6I=1)
    target_compile_options(${COMPONENT_LIB} PRIVATE -O2 -ffp-contract=off)
endif()
# CH1 receive-only: use upstream DSP optimizations, no TX command or UART mirror.
if(NOT SR_STEP6O)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE SR_STEP6L=1 SR_STEP6K=1 SR_STEP6J=1 SR_STEP6I=1)
    target_compile_options(${COMPONENT_LIB} PRIVATE -O2 -ffp-contract=off)
endif()
