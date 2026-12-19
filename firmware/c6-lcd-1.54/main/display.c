#include "esp_log.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lvgl_port.h"
#include "bsp_display.h"
#include "bsp_touch.h"
#include "lvgl.h"
#include "app.h"
static esp_lcd_panel_io_handle_t io;
static esp_lcd_panel_handle_t panel;
static esp_lcd_touch_handle_t touch;
static lv_display_t *s_disp;
lv_display_t *display_get(void) { return s_disp; }

// F-070: the panel itself sleeps while the backlight is off (its memory keeps the picture)
void display_panel_sleep(bool sleep)
{
    if (panel) esp_lcd_panel_disp_sleep(panel, sleep); // waits 100 ms for the panel
}
void display_start(i2c_master_bus_handle_t bus)
{
    bsp_display_brightness_init();
    bsp_display_init(&io, &panel, 240 * 20);
    bsp_touch_init(&touch, bus, 240, 240, 0, NULL);
    lvgl_port_cfg_t cfg = ESP_LVGL_PORT_INIT_CONFIG();
    lvgl_port_init(&cfg);
    lvgl_port_display_cfg_t d = {
        .io_handle = io, .panel_handle = panel, .buffer_size = 240 * 20, .double_buffer = true,
        .hres = 240, .vres = 240, .color_format = LV_COLOR_FORMAT_RGB565,
        .flags = {.buff_dma = 1, .swap_bytes = 1, .sw_rotate = 1},
    };
    lv_display_t *disp = lvgl_port_add_disp(&d);
    s_disp = disp;
    lvgl_port_touch_cfg_t t = {.disp = disp, .handle = touch};
    lvgl_port_add_touch(&t);
    int b = settings_get_int("bri_max", 80); // F-045
    bsp_display_set_brightness(b >= 40 && b <= 100 ? b : 80);
}
