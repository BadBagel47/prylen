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
#include "driver/gpio.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_attr.h"
#include <time.h>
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
#define STEP_V         0.04f   // a plug or unplug moves the reading at least this much
#define EMPTY_V        3.40f   // B-050: below this on battery the device sleeps
#define RESUME_V       3.55f   // after sleeping, start again above this (or when charging)
#define EMPTY_SAMPLES  5       // about 10 s below EMPTY_V before sleeping
#define SLEEP_CHECK_S  60      // while empty, wake every minute to check for a charger
#define PIN_BL         GPIO_NUM_6
#define PIN_PA         GPIO_NUM_15

// B-050/B-051: last known state, kept across a restart (not across power loss)
#define DIAG_MAGIC 0x50524C4E
typedef struct { uint32_t magic; float volt; uint8_t usb; uint32_t uptime_s; int64_t when; } diag_t;
static RTC_NOINIT_ATTR diag_t s_diag;
static RTC_DATA_ATTR float s_sleep_v; // voltage when the device went to sleep empty

static volatile float s_volt;      // smoothed voltage, 0 = unknown
static volatile int s_level = -1;  // shown percent (steps of 5), -1 = unknown
static volatile bool s_usb, s_charging;
static volatile float s_rate;      // percent per hour on battery, 0 = not known yet
static volatile int s_rate_wait_min = -1;
static bool s_adc_ready;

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
    bool was_usb = true, warned = false;
    int up_n = 0, dn_n = 0, empty_n = 0;

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(SAMPLE_MS));
        bool jtag = usb_serial_jtag_is_connected(); // a computer on the USB port
        // Speaking or the audio test pulls the voltage down; skip those samples
        if (voice_busy() || ui_audio_test_active()) { s_usb = jtag || s_usb; continue; }
        float v = read_avg();
        if (v <= 0) { s_volt = 0; s_level = -1; s_usb = jtag; continue; }

        float prev = s_volt;
        if (prev <= 0) prev = v;
        // B-051: the charging state is sticky. Plugging in lifts the reading at once and
        // pulling the cable drops it; only a step seen in two samples in a row counts,
        // so noise and short Wi-Fi peaks no longer flip it.
        up_n = v - prev > STEP_V ? up_n + 1 : 0;
        dn_n = prev - v > STEP_V ? dn_n + 1 : 0;
        if (up_n >= 2) s_charging = true;
        if (dn_n >= 2) s_charging = false;
        float sm = prev * 0.8f + v * 0.2f;
        s_volt = sm;
        if (sm >= FULL_V) s_charging = true; // the charger holds a full cell here

        // Slow trend over the last five minutes (catches charging that began before start)
        float old = tn == TREND_N ? trend[ti] : trend[0];
        trend[ti] = sm;
        ti = (ti + 1) % TREND_N;
        if (tn < TREND_N) tn++;
        else if (sm - old > 0.015f) s_charging = true;
        else if (old - sm > 0.03f) s_charging = false; // clearly falling: on battery

        bool usb = jtag || s_charging;
        s_usb = usb;

        // Remember the state in case of an unexpected restart (B-050)
        s_diag.magic = DIAG_MAGIC;
        s_diag.volt = sm;
        s_diag.usb = usb;
        s_diag.uptime_s = (uint32_t)(esp_timer_get_time() / 1000000);
        time_t now_t = time(NULL);
        s_diag.when = now_t > 1700000000 ? (int64_t)now_t : 0;

        // Low battery: warn at 10 %, sleep when empty (B-050)
        if (usb) { warned = false; empty_n = 0; }
        else {
            if (!warned && sm < 3.69f) {
                warned = true;
                ui_set_alert("Batteriet är snart slut – ladda mig");
                audio_earcon(EARCON_WARN);
                vTaskDelay(pdMS_TO_TICKS(700));
                voice_say("Batteriet är snart slut. Ladda mig."); // D-065: pre-recorded line
            }
            empty_n = sm < EMPTY_V ? empty_n + 1 : 0;
            if (empty_n >= EMPTY_SAMPLES) power_sleep_empty(sm, true);
        }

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

static void adc_init_once(void)
{
    if (!s_adc_ready) { bsp_power_manager_init(); s_adc_ready = true; }
}

// B-050: the battery is empty. Say so, switch everything off and sleep; the device
// wakes every minute and starts again once it is charging.
void power_sleep_empty(float volt, bool tell)
{
    if (tell) {
        ui_set_alert("Batteriet är tomt – ladda mig");
        voice_say("Batteriet är tomt. Ladda mig."); // D-065: pre-recorded line, plays without Wi-Fi
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
    s_sleep_v = volt;
    esp_wifi_stop();
    gpio_set_direction(PIN_BL, GPIO_MODE_OUTPUT);
    gpio_set_level(PIN_BL, 0);
    gpio_set_direction(PIN_PA, GPIO_MODE_OUTPUT);
    gpio_set_level(PIN_PA, 0);
    gpio_hold_en(PIN_BL); // GPIO6 is an LP pin: the backlight stays off in deep sleep
    esp_sleep_enable_timer_wakeup((uint64_t)SLEEP_CHECK_S * 1000000);
    esp_deep_sleep_start();
}

// Called first at start-up. After an empty-battery sleep, go back to sleep unless the
// battery recovered or is charging. After a brown-out on an empty battery, sleep
// instead of starting Wi-Fi again (that is what caused the restart loop).
void power_boot_check(void)
{
    bool woke = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER;
    adc_init_once();
    float v = read_avg();
    if (v > 0) {
        if (woke && v < RESUME_V && v - s_sleep_v < STEP_V) power_sleep_empty(v, false);
        if (!woke && esp_reset_reason() == ESP_RST_BROWNOUT && v < EMPTY_V) power_sleep_empty(v, false);
    }
    gpio_hold_dis(PIN_BL);
}

// Last known state before an unexpected restart, or false
bool power_last_diag(float *volt, bool *usb, uint32_t *uptime_s, int64_t *when)
{
    if (s_diag.magic != DIAG_MAGIC) return false;
    *volt = s_diag.volt;
    *usb = s_diag.usb;
    *uptime_s = s_diag.uptime_s;
    *when = s_diag.when;
    return true;
}

void power_start(void)
{
    adc_init_once();
    xTaskCreate(power_task, "power", 3072, NULL, 2, NULL);
}

int power_battery_level(void) { return s_level; }
bool power_on_battery(void) { return !s_usb; }
float power_voltage(void) { return s_volt; }
float power_drain_per_hour(void) { return s_rate; }
int power_estimate_wait_min(void) { return s_rate_wait_min; }
