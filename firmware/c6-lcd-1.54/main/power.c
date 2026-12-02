// Battery level (F-012). Uses Waveshare's ADC reading on GPIO0.
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "bsp_power_manager.h"
#include "app.h"

static volatile int s_level = 100;
static volatile float s_volt = 4.2f;

static void power_task(void *arg)
{
    for (;;) {
        s_volt = bsp_get_battery_voltage();
        s_level = bsp_get_battery_level();
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}

void power_start(void)
{
    bsp_power_manager_init();
    xTaskCreate(power_task, "power", 2560, NULL, 2, NULL);
}

int power_battery_level(void) { return s_level; }
// Above ~4.15 V the board is most likely on USB power (charging or full)
bool power_on_battery(void) { return s_volt < 4.15f; }
