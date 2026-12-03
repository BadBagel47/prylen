// Battery level (F-012, B-043), USB detection (F-042) and drain estimate (F-039).
// The board only measures the battery voltage (GPIO0, divider 1:3); there is
// no current sensor and no charge-status pin, so charging and drain are inferred.
#include <math.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "driver/usb_serial_jtag.h"
#include "bsp_power_manager.h"
#include "app.h"

static const char *TAG = "power";

#define SAMPLE_MS      2000
#define READS          16
#define TREND_N        150     // 150 samples x 2 s = 5 min trend window
#define HIST_EVERY_US  (120LL * 1000000) // drain history: one point per 2 min
#define HIST_N         31      // 60 min window
#define HIST_MIN       8       // at least 16 min of data before estimating
#define FULL_V         4.17f   // at or above this the charger is holding the cell

static volatile float s_volt;      // smoothed voltage, 0 = unknown
static volatile int s_level = -1;  // shown percent (steps of 5), -1 = unknown
static volatile bool s_usb, s_charging;
static volatile float s_rate;      // percent per hour on battery, 0 = not known yet
static volatile int s_rate_wait_min = -1;

// Resting LiPo voltage to percent
static const float k_curve[][2] = {
    {4.20f, 100}, {4.15f, 95}, {4.11f, 90}, {4.08f, 85}, {4.02f, 80}, {3.98f, 75}, {3.95f, 70},
    {3.91f, 65}, {3.87f, 60}, {3.85f, 55}, {3.84f, 50}, {3.82f, 45}, {3.80f, 40}, {3.79f, 35},
    {3.77f, 30}, {3.75f, 25}, {3.73f, 20}, {3.71f, 15}, {3.69f, 10}, {3.61f, 5}, {3.27f, 0},
};

static float volt_to_pct(float v)
{
    const int n = sizeof(k_curve) / sizeof(k_curve[0]);
    if (v >= k_curve[0][0]) return 100;
    for (int i = 1; i < n; i++) {
        if (v >= k_curve[i][0]) {
            float f = (v - k_curve[i][0]) / (k_curve[i - 1][0] - k_curve[i][0]);
            return k_curve[i][1] + f * (k_curve[i - 1][1] - k_curve[i][1]);
        }
    }
    return 0;
}

static float read_avg(void)
{
    float sum = 0;
    int ok = 0;
    for (int i = 0; i < READS; i++) {
        float v = bsp_get_battery_voltage();
        if (v > 1.0f) { sum += v; ok++; }
    }
    return ok ? sum / ok : 0;
}

static void power_task(void *arg)
{
    static float trend[TREND_N];
    int tn = 0, ti = 0;
    static float hist[HIST_N];
    int hn = 0;
    int64_t hist_next = 0, hist_start = 0;
    bool was_usb = true;

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(SAMPLE_MS));
        bool jtag = usb_serial_jtag_is_connected(); // a computer on the USB port
        // Speaking or the audio test pulls the voltage down; skip those samples
        if (voice_busy() || ui_audio_test_active()) { s_usb = jtag || s_usb; continue; }
        float v = read_avg();
        if (v <= 0) { s_volt = 0; s_level = -1; s_usb = jtag; continue; }

        float prev = s_volt;
        if (prev <= 0) prev = v;
        // Plugging in lifts the reading at once, pulling the cable drops it
        if (v - prev > 0.04f) s_charging = true;
        else if (prev - v > 0.04f) s_charging = false;
        float sm = prev * 0.8f + v * 0.2f;
        s_volt = sm;

        // Slow trend over the last five minutes (catches charging that began before start)
        float old = tn == TREND_N ? trend[ti] : trend[0];
        trend[ti] = sm;
        ti = (ti + 1) % TREND_N;
        if (tn < TREND_N) tn++;
        else if (sm - old > 0.02f) s_charging = true;
        else if (old - sm > 0.01f) s_charging = false;

        bool usb = jtag || s_charging || sm >= FULL_V;
        s_usb = usb;

        float pct = volt_to_pct(sm);
        int shown = (int)(pct / 5 + 0.5f) * 5;
        // On battery the level never goes up (avoids flicker after a load)
        if (usb || s_level < 0 || shown < s_level) s_level = shown;

        // Drain estimate (F-039): a point every 2 min while on battery
        int64_t now = esp_timer_get_time();
        if (usb) {
            hn = 0; s_rate = 0; s_rate_wait_min = -1; was_usb = true;
            continue;
        }
        if (was_usb) { was_usb = false; hn = 0; hist_next = now; hist_start = now; }
        if (now >= hist_next) {
            if (hn == HIST_N) { memmove(hist, hist + 1, sizeof(float) * (HIST_N - 1)); hn--; hist_start += HIST_EVERY_US; }
            hist[hn++] = pct;
            hist_next += HIST_EVERY_US;
            if (hn > HIST_MIN) {
                float hours = (hn - 1) * (HIST_EVERY_US / 1e6f) / 3600.0f;
                float r = (hist[0] - hist[hn - 1]) / hours;
                s_rate = r > 0.2f ? r : 0.2f;
                s_rate_wait_min = 0;
            } else {
                s_rate_wait_min = (HIST_MIN + 1 - hn) * 2;
            }
            ESP_LOGI(TAG, "%.3f V, %.1f %%, %.1f %%/h", sm, pct, s_rate);
        }
    }
}

void power_start(void)
{
    bsp_power_manager_init();
    xTaskCreate(power_task, "power", 3072, NULL, 2, NULL);
}

int power_battery_level(void) { return s_level; }
bool power_on_battery(void) { return !s_usb; }
float power_voltage(void) { return s_volt; }
float power_drain_per_hour(void) { return s_rate; }
int power_estimate_wait_min(void) { return s_rate_wait_min; }
