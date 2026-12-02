idf_component_register(
    SRCS "bsp_i2c.c" "bsp_spi.c" "bsp_display.c" "bsp_touch.c" "bsp_codec.c" "bsp_power_manager.c" "bsp_qmi8658.c"
    INCLUDE_DIRS "."
    REQUIRES esp_lcd driver esp_adc esp_driver_i2c espressif__esp_lcd_touch_cst816s espressif__esp_codec_dev
    PRIV_REQUIRES esp_driver_ledc esp_driver_spi esp_driver_gpio esp_driver_i2s)
