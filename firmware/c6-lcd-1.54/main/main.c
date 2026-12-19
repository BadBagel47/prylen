// prylen – firmware for the Waveshare ESP32-C6-Touch-LCD-1.54
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "iot_button.h"
#include "button_gpio.h"
#include "bsp_i2c.h"
#include "bsp_spi.h"
#include "app.h"

static const char *TAG = "main";
void display_start(i2c_master_bus_handle_t bus);

#define BTN_BOOT 9   // talk (hold)
#define BTN_PLUS 18  // next screen

static void boot_cb(void *btn, void *data)
{
    bool down = (int)(intptr_t)data;
    ui_activity();
    if (ui_audio_test_active()) audiotest_button(down);
    else {
        if (down) ui_show_face();
        voice_button(down);
    }
}

static void plus_cb(void *btn, void *data)
{
    ui_next_screen();
}

static void buttons_init(void)
{
    button_config_t cfg = {0};
    button_gpio_config_t g = {.gpio_num = BTN_BOOT, .active_level = 0};
    button_handle_t boot, plus;
    ESP_ERROR_CHECK(iot_button_new_gpio_device(&cfg, &g, &boot));
    iot_button_register_cb(boot, BUTTON_PRESS_DOWN, NULL, boot_cb, (void *)1);
    iot_button_register_cb(boot, BUTTON_PRESS_UP, NULL, boot_cb, (void *)0);
    g.gpio_num = BTN_PLUS;
    ESP_ERROR_CHECK(iot_button_new_gpio_device(&cfg, &g, &plus));
    iot_button_register_cb(plus, BUTTON_SINGLE_CLICK, NULL, plus_cb, NULL);
}

void app_main(void)
{
    ESP_LOGI(TAG, "prylen %s starting", app_version());
    settings_init();
    restart_init();
    reminders_init(); // F-053
    power_boot_check(); // B-050: may go back to sleep while the battery is empty
    i2c_master_bus_handle_t bus = bsp_i2c_init();
    bsp_spi_init();
    audio_init(bus);
    power_start();
    display_start(bus);
    ui_init();
    orient_start(bus);
    wifi_start();
    serial_start();
    voice_init();
    bricks_start(); // F-014
    clips_start();  // D-065: pre-recorded lines
    buttons_init();
    ota_start();
    if (!restart_quiet()) audio_beep(880, 80); // F-038: beep only when switched on
    ESP_LOGI(TAG, "ready, free heap %u, largest block %u", (unsigned)esp_get_free_heap_size(),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
}
