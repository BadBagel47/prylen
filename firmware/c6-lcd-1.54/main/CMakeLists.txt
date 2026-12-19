file(GLOB SRCS "*.c" "fonts/*.c")
idf_component_register(
    SRCS ${SRCS}
    INCLUDE_DIRS "."
    REQUIRES waveshare_bsp espressif__esp_websocket_client nvs_flash esp_wifi esp_netif esp_event esp_http_client
             esp_https_ota esp_http_server app_update esp_driver_usb_serial_jtag esp_timer mbedtls json esp_driver_gpio)
