set(core "${CMAKE_CURRENT_LIST_DIR}/../vendor")
idf_component_register(SRCS "main.c" "${core}/rx_s3.c" "${core}/tx_init_s3.c" "${core}/txv1/tx_core.c"
 INCLUDE_DIRS "." "${core}"
 PRIV_REQUIRES bootloader_support esp_driver_gpio esp_driver_rmt mbedtls bt nvs_flash esp_event esp_wifi esp_phy esp_hw_support esp_system
   esp_rom heap esp_timer esp_driver_dma esp_driver_uart esp_driver_usb_serial_jtag hal)
target_compile_definitions(${COMPONENT_LIB} PRIVATE HEADLESS_USB_ONLY=1
 SR_STEP6O=1 SR_TX_ENABLE=1 SR_ENABLE_TX_PLAY=1 SR_STEP6N=1 SR_STEP6M=1
 SR_STEP6L=1 SR_STEP6K=1 SR_STEP6J=1 SR_STEP6I=1)
target_compile_options(${COMPONENT_LIB} PRIVATE -O2 -ffp-contract=off)
