// Auto-rotation (F-023): the QMI8658 accelerometer tells which edge points
// down; the screen turns in 90 degree steps after the new position has been
// held for a moment. LVGL software rotation is used, so touch follows.
//
// Mapping: dir is the gravity direction in the sensor's x/y plane
// (0: +y up, 1: x down, 2: y down, 3: x up). k = clockwise quarter turns of
// the device = ((dir - offset) * sign) mod 4, which equals LVGL's rotation.
// offset 0 and sign -1 match this board (verified by the owner); both can be calibrated
// from the menu: hold upright, then turn a quarter turn clockwise.
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_lvgl_port.h"
#include <math.h>
#include "bsp_qmi8658.h"
#include "lvgl.h"
#include "app.h"

static const char *TAG = "orient";
static volatile bool s_auto = true;
static int s_offset, s_sign = -1; // -1 matches this board (owner's test 2026-12-02)
static volatile int s_cal_step; // 0 idle, 1 waiting upright, 2 waiting turned
static int s_applied = -1;
// F-057: shake detection for the oracle app, only while it is shown
static volatile bool s_shake_on;
static volatile int s_shakes;
static float s_base;
static int s_jolts, s_jolt_ms, s_quiet_ms;

static void shake_sample(int ms)
{
    qmi8658_data_t d;
    if (!bsp_qmi8658_read_data(&d)) return;
    float m = sqrtf((float)d.acc_x * d.acc_x + (float)d.acc_y * d.acc_y + (float)d.acc_z * d.acc_z);
    if (s_base <= 0) s_base = m;
    float dev = fabsf(m - s_base) / s_base;
    s_base += (m - s_base) * 0.05f; // follows gravity slowly
    s_jolt_ms += ms;
    s_quiet_ms += ms;
    if (dev > 0.6f) { s_jolts++; s_quiet_ms = 0; }
    if (s_jolt_ms > 1200) { s_jolts = 0; s_jolt_ms = 0; }
    // three jolts within about a second, then the device settles: one shake
    if (s_jolts >= 3 && s_quiet_ms >= 300) { s_shakes++; s_jolts = 0; s_jolt_ms = 0; }
}

lv_display_t *display_get(void);

// Returns 0..3, or -1 when lying flat or between positions
static int gravity_dir(void)
{
    qmi8658_data_t d;
    if (!bsp_qmi8658_read_data(&d)) return -1;
    int ax = d.acc_x, ay = d.acc_y, az = d.acc_z;
    int ax_a = abs(ax), ay_a = abs(ay), az_a = abs(az);
    if (az_a > ax_a + ay_a) return -1;                // flat on a table
    if (ax_a > ay_a * 3 / 2) return ax < 0 ? 1 : 3;   // clearly sideways
    if (ay_a > ax_a * 3 / 2) return ay > 0 ? 0 : 2;   // clearly up or down
    return -1;                                        // in between: keep
}

static void apply(int k)
{
    if (k == s_applied) return;
    if (!lvgl_port_lock(200)) return;
    lv_display_set_rotation(display_get(), (lv_display_rotation_t)k);
    lv_obj_invalidate(lv_screen_active());
    lvgl_port_unlock();
    s_applied = k;
    ESP_LOGI(TAG, "rotation %d", k * 90);
}

static int stable_dir(int ms)
{
    int d0 = gravity_dir();
    for (int t = 0; t < ms && d0 >= 0; t += 100) {
        vTaskDelay(pdMS_TO_TICKS(100));
        if (gravity_dir() != d0) return -1;
    }
    return d0;
}

static void orient_task(void *arg)
{
    int last = -1, since = 0;
    for (;;) {
        if (s_shake_on) {
            // sample faster while the oracle listens for a shake
            for (int i = 0; i < 4; i++) { vTaskDelay(pdMS_TO_TICKS(25)); shake_sample(25); }
        } else {
            // F-070: once a second while the screen is dark (nothing to turn), else ten times a second
            vTaskDelay(pdMS_TO_TICKS(ui_screen_dark() && !s_cal_step ? 1000 : 100));
        }
        if (s_cal_step == 1) {
            apply(0);
            ui_set_alert("Håll prylen upprätt och stilla…");
            vTaskDelay(pdMS_TO_TICKS(1500));
            int d = stable_dir(1500);
            if (d < 0) { ui_set_alert("Prylen rörde sig. Försök igen från menyn."); s_cal_step = 0; continue; }
            s_offset = d;
            ui_set_alert("Vrid nu ett kvarts varv medsols och håll still…");
            s_cal_step = 2;
            int d2 = -1;
            for (int t = 0; t < 150 && d2 < 0; t++) {   // up to 15 s
                vTaskDelay(pdMS_TO_TICKS(100));
                int g = gravity_dir();
                if (g >= 0 && g != s_offset) d2 = stable_dir(1000);
                if (d2 == s_offset) d2 = -1;
            }
            int diff = d2 < 0 ? -1 : (d2 - s_offset + 4) % 4;
            if (diff == 1 || diff == 3) {
                s_sign = diff == 1 ? 1 : -1;
                settings_set_int("rot_off", s_offset);
                settings_set_int("rot_sign", s_sign);
                ui_set_alert("Klart! Skärmen följer nu hur prylen står.");
            } else {
                ui_set_alert("Det gick inte. Försök igen från menyn.");
            }
            s_cal_step = 0;
            last = -1;
            s_applied = -1;
            continue;
        }
        if (!s_auto) { apply(0); continue; }
        int d = gravity_dir();
        if (d < 0) { since = 0; continue; }
        if (d != last) { last = d; since = 0; continue; }
        since += 100;
        if (since >= 700) apply((((d - s_offset) * s_sign) % 4 + 4) % 4);
    }
}

void orient_start(i2c_master_bus_handle_t bus)
{
    bsp_qmi8658_init(bus);
    s_auto = settings_get_int("rot_auto", 1) != 0;
    s_offset = settings_get_int("rot_off", 0) & 3;
    s_sign = settings_get_int("rot_sign", -1) < 0 ? -1 : 1;
    xTaskCreate(orient_task, "orient", 3072, NULL, 3, NULL);
}

void orient_set_auto(bool on) { s_auto = on; settings_set_int("rot_auto", on); }
bool orient_get_auto(void) { return s_auto; }
void orient_calibrate(void) { if (!s_cal_step) s_cal_step = 1; }
bool orient_calibrating(void) { return s_cal_step != 0; }

void orient_set_shake(bool on)
{
    if (on && !s_shake_on) { s_base = 0; s_jolts = 0; s_jolt_ms = 0; s_quiet_ms = 0; }
    s_shake_on = on;
}
int orient_shake_count(void) { return s_shakes; }
