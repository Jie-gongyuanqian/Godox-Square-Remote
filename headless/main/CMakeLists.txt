# Separate IDF main component so the panel BSP and LVGL manifest are never loaded.
set(core "${CMAKE_CURRENT_LIST_DIR}/../../source/main")
set(files main.c preview.c detect_w32.c tx_init_s3.c rx_s3.c dsp/fast_ddc.c
    dsp/wide32_dsp.c dsp/godox_rx.c w32_fast.c uart_mirror.c tx_frame.c
    tx_cmd.c txv1/tx_core.c)
list(TRANSFORM files PREPEND "${core}/")
idf_component_register(SRCS ${files} INCLUDE_DIRS "${core}" "${core}/dsp"
    LDFRAGMENTS "${core}/linker_6k.lf"
    PRIV_REQUIRES nvs_flash esp_event esp_wifi esp_phy esp_hw_support esp_system
        esp_rom heap esp_timer esp-dsp esp_driver_dma esp_driver_uart esp_driver_usb_serial_jtag hal)
target_compile_definitions(${COMPONENT_LIB} PRIVATE HEADLESS_USB_ONLY=1
    SR_STEP6O=1 SR_TX_ENABLE=1 SR_ENABLE_TX_PLAY=1 SR_STEP6N=1 SR_STEP6M=1
    SR_STEP6L=1 SR_STEP6K=1 SR_STEP6J=1 SR_STEP6I=1)
target_compile_options(${COMPONENT_LIB} PRIVATE -O2 -ffp-contract=off)
# The common sources live outside this IDF project. Strip host paths from __FILE__.
get_filename_component(core_abs "${core}" REALPATH)
target_compile_options(${COMPONENT_LIB} PRIVATE "-ffile-prefix-map=${core_abs}=source/main")
