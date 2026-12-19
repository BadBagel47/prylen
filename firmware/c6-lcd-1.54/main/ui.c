// Screens: apps (Assistent = face, Klocka), menu (info + actions), audio test.
// Swipe left/right switches apps (D-035); PLUS opens the menu from any app.
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <time.h>
#include "esp_heap_caps.h"
#include "esp_lvgl_port.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "bsp_display.h"
#include "lvgl.h"
#include "app.h"

LV_FONT_DECLARE(font_sv_16);
LV_FONT_DECLARE(font_sv_22);
LV_FONT_DECLARE(font_clock_72);

// ---- apps (D-035) ----
enum { APP_ASSIST, APP_CLOCK, APP_ORACLE, APP_COUNT };
static const char *const APP_NAMES[APP_COUNT] = {"Assistent", "Klocka", "Orakel"};
static int s_app = APP_ASSIST;
static lv_obj_t *scr_clock, *lbl_time, *lbl_day, *lbl_date, *lbl_cstatus;
static bool s_temp_face;          // face shown for a voice turn from another app
static uint32_t s_temp_face_idle; // when the voice turn ended
static bool s_gestured;           // this press became a swipe
static lv_obj_t *lbl_clock_btn, *lbl_start_btn, *lbl_bri_btn, *lbl_dim_btn, *lbl_oracle_btn;
// F-057: the oracle app
static lv_obj_t *scr_oracle, *oracle_orb, *oracle_inner, *oracle_lbl, *oracle_hint;
static int s_oracle_state, s_oracle_last = -1, s_oracle_seen;
static uint32_t s_oracle_t0;

static lv_obj_t *scr_face, *scr_menu, *scr_test;
static lv_obj_t *status_box, *status_clip, *scr_hist;
// D-065: menu sections, quick panel, face picker and app dots
static lv_obj_t *scr_sec, *scr_quick, *s_picker, *s_picker_name, *s_dots, *s_hub_title, *q_vol_lbl, *q_bri_lbl, *q_text_lbl;
static int s_sec, s_rem_armed = -1;
static void dots_show(void);
static uint32_t s_dots_until, s_rem_armed_at;
// F-014: Bricks screen and the pairing screen
static lv_obj_t *scr_bricks, *scr_bpair, *bpair_qr, *bpair_lbl, *lbl_bricks_btn;
static lv_obj_t *scr_intro, *intro_title, *intro_body, *intro_foot, *intro_art, *intro_dots[4];
static uint32_t s_bricks_seen, s_bricks_end_at;
static bool s_bpair_shown;
// F-048: Wi-Fi setup from a phone, and the saved networks
static lv_obj_t *scr_setup, *scr_nets, *setup_qr, *lbl_setup_text, *nets_col;
static int s_setup_stage = -1;
static char s_nets[5][33];
static int s_nets_n, s_nets_armed = -1;
static uint32_t s_nets_armed_at;
static int s_status_h; // full height of the status text (F-046)
#define CAP_LINE 20        // line height of the Swedish 16 px font
#define STATUS_MAX_H (3 * CAP_LINE) // D-065: a caption of three lines; longer replies scroll line by line
#define CAP_PAD 6
#define COL_ALERT lv_color_hex(0xFFB347)
static lv_obj_t *lbl_status, *lbl_icons, *lbl_info, *bar_level, *lbl_vol, *lbl_style;
static char s_status[1024]; // room for a whole reply (up to 500 characters, UTF-8) - B-047
static int64_t s_status_until;
static volatile bool s_status_alert;
static bool s_text_on = true;
static lv_obj_t *lbl_text_btn, *lbl_rot_btn, *lbl_robot_btn, *lbl_voice_btn, *lbl_web_btn, *lbl_cmp_btn;
static volatile bool s_status_dirty;
static volatile int s_mic_level;
static int s_brightness = -1;
// F-045: brightness when active and when dimmed, chosen in the menu
static int s_bri_max = 80, s_bri_dim = 15;
static const int BRI_MAX_STEPS[] = {40, 60, 80, 100};
static const int BRI_DIM_STEPS[] = {5, 10, 15, 25}; // never 0: dimming must not turn the screen off

#define COL_TEXT lv_color_hex(0xD8E2E8)
#define COL_DIM lv_color_hex(0x7A8A94)
#define COL_BTN lv_color_hex(0x1E2A32)
#define COL_ACCENT lv_color_hex(face_style_color(face_get_style())) // D-065: accent follows the face

// D-065: the backlight fades to its target instead of jumping: quickly up, slowly down.
// s_brightness is the target that the rest of the code reasons about.
static float s_bri_shown = -1;
static lv_timer_t *s_fade_timer;

static void fade_cb(lv_timer_t *t)
{
    float target = s_brightness, d = target - s_bri_shown;
    if (fabsf(d) < 0.6f) {
        s_bri_shown = target;
        lv_timer_pause(t);
    } else {
        s_bri_shown += d > 0 ? (d * 0.45f > 2 ? d * 0.45f : 2) : (d * 0.1f < -0.6f ? d * 0.1f : -0.6f);
        if ((d > 0 && s_bri_shown > target) || (d < 0 && s_bri_shown < target)) s_bri_shown = target;
    }
    bsp_display_set_brightness((int)(s_bri_shown + 0.5f));
}

static void set_brightness(int b)
{
    if (b == s_brightness) return;
    s_brightness = b;
    if (s_bri_shown < 0) { // first call at start: no fade
        s_bri_shown = b;
        bsp_display_set_brightness(b);
        return;
    }
    if (!s_fade_timer) s_fade_timer = lv_timer_create(fade_cb, 20, NULL);
    lv_timer_resume(s_fade_timer);
}

bool ui_screen_dark(void) { return s_brightness == 0 && s_bri_shown <= 0; }

void ui_activity(void)
{
    if (lvgl_port_lock(100)) { lv_display_trigger_activity(NULL); lvgl_port_unlock(); }
}

static const char *default_status(void)
{
    char tmp[130];
    if (wifi_get_state() == WIFI_ST_NO_CONFIG) return "Ingen wifi – välj Lägg till wifi i menyn";
    if (wifi_get_state() == WIFI_ST_CONNECTING) return "Ansluter till wifi…";
    if (!settings_get_str("server_url", tmp, sizeof(tmp)) || !settings_get_str("device_key", tmp, sizeof(tmp)))
        return "Servern är inte inställd än";
    return "Håll in BOOT och prata";
}

void ui_set_status(const char *text)
{
    if (text) {
        strlcpy(s_status, text, sizeof(s_status));
        s_status_until = esp_timer_get_time() + 60LL * 1000000;
    } else {
        s_status_until = 0;
    }
    s_status_alert = false;
    s_status_dirty = true;
}

// Errors and instructions: shown even when the text is turned off (F-024)
void ui_set_alert(const char *text)
{
    strlcpy(s_status, text, sizeof(s_status));
    s_status_until = esp_timer_get_time() + (s_text_on ? 60LL : 8LL) * 1000000;
    s_status_alert = true;
    s_status_dirty = true;
}

static bool app_visible(int a)
{
    if (a == APP_CLOCK) return settings_get_int("app_clock", 1) != 0;
    if (a == APP_ORACLE) return settings_get_int("app_oracle", 1) != 0; // F-057
    return true;
}

static lv_obj_t *make_screen(void);
static void gesture_cb(lv_event_t *e);

static void clock_update(void)
{
    static const char *const WD[] = {"söndag", "måndag", "tisdag", "onsdag", "torsdag", "fredag", "lördag"};
    static const char *const MO[] = {"januari", "februari", "mars", "april", "maj", "juni", "juli",
                                     "augusti", "september", "oktober", "november", "december"};
    if (!scr_clock) return;
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    if (tm.tm_year + 1900 < 2025) {
        lv_label_set_text(lbl_time, "--:--");
        lv_label_set_text(lbl_day, "");
        lv_label_set_text(lbl_date, wifi_get_state() == WIFI_ST_CONNECTED ? "Hämtar tiden…" : "Väntar på wifi…");
        return;
    }
    lv_label_set_text_fmt(lbl_time, "%02d:%02d", tm.tm_hour, tm.tm_min);
    // Day and date on two lines (owner 2026-12-03)
    lv_label_set_text(lbl_day, WD[tm.tm_wday]);
    lv_label_set_text_fmt(lbl_date, "%d %s", tm.tm_mday, MO[tm.tm_mon]);
}

// Battery lines for the menu (B-043, F-039)
static void battery_text(char *buf, size_t n)
{
    int bat = power_battery_level();
    float v = power_voltage();
    int mv = (int)(v * 1000 + 0.5f);
    if (bat < 0) { snprintf(buf, n, "Batteri: mäts…"); return; }
    if (!power_on_battery()) {
        snprintf(buf, n, "Batteri: laddar, cirka %d %% (%d,%02d V)", bat, mv / 1000, (mv % 1000) / 10);
        return;
    }
    int len = snprintf(buf, n, "Batteri: %d %% (%d,%02d V)\n", bat, mv / 1000, (mv % 1000) / 10);
    float rate = power_drain_per_hour();
    int wait = power_estimate_wait_min();
    if (rate <= 0) {
        if (wait > 0) snprintf(buf + len, n - len, "Förbrukning: mäts, klart om cirka %d min", wait);
        else snprintf(buf + len, n - len, "Förbrukning: mäts");
        return;
    }
    float hours = bat / rate;
    char per[24], left[24];
    if (rate < 1) snprintf(per, sizeof(per), "under 1 %%");
    else snprintf(per, sizeof(per), "cirka %d %%", (int)(rate + 0.5f));
    if (hours < 1) snprintf(left, sizeof(left), "under 1 h");
    else if (hours > 48) snprintf(left, sizeof(left), "över 2 dygn");
    else snprintf(left, sizeof(left), "cirka %d h", (int)(hours + 0.5f));
    snprintf(buf + len, n - len, "Förbrukning: %s per timme, räcker %s", per, left);
}

// ---- Oracle (F-057): think of a yes/no question and shake the device ----
// Original design: a dark orb whose answer rises out of the haze. Own answers.
#define ORACLE_N clips_oracle_count() // the answers live in clips.c, recorded in advance
#define ORACLE_STIR_MS 900

static lv_obj_t *make_screen(void);
static void gesture_cb(lv_event_t *e);

static void oracle_build(void)
{
    scr_oracle = make_screen();
    lv_obj_add_event_cb(scr_oracle, gesture_cb, LV_EVENT_GESTURE, NULL);
    oracle_orb = lv_obj_create(scr_oracle);
    lv_obj_remove_style_all(oracle_orb);
    lv_obj_set_size(oracle_orb, 164, 164);
    lv_obj_set_style_radius(oracle_orb, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(oracle_orb, lv_color_hex(0x0B1030), 0);
    lv_obj_set_style_bg_opa(oracle_orb, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(oracle_orb, lv_color_hex(0x8A6CFF), 0);
    lv_obj_set_style_border_opa(oracle_orb, LV_OPA_60, 0);
    lv_obj_set_style_border_width(oracle_orb, 3, 0);
    lv_obj_remove_flag(oracle_orb, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(oracle_orb, LV_ALIGN_CENTER, 0, -18);
    oracle_inner = lv_obj_create(oracle_orb);
    lv_obj_remove_style_all(oracle_inner);
    lv_obj_set_size(oracle_inner, 124, 124);
    lv_obj_set_style_radius(oracle_inner, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(oracle_inner, lv_color_hex(0x151E4A), 0);
    lv_obj_set_style_bg_opa(oracle_inner, LV_OPA_COVER, 0);
    lv_obj_remove_flag(oracle_inner, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_center(oracle_inner);
    oracle_lbl = lv_label_create(oracle_orb);
    lv_obj_set_width(oracle_lbl, 108);
    lv_label_set_long_mode(oracle_lbl, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(oracle_lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(oracle_lbl, lv_color_hex(0xE8F4FF), 0);
    lv_label_set_text(oracle_lbl, "?");
    lv_obj_set_style_text_font(oracle_lbl, &font_sv_22, 0);
    lv_obj_center(oracle_lbl);
    oracle_hint = lv_label_create(scr_oracle);
    lv_obj_set_width(oracle_hint, 220);
    lv_label_set_long_mode(oracle_hint, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(oracle_hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(oracle_hint, COL_DIM, 0);
    lv_label_set_text(oracle_hint, "Tänk på en fråga och skaka");
    lv_obj_align(oracle_hint, LV_ALIGN_BOTTOM_MID, 0, -8);
    s_oracle_state = 0;
    s_oracle_seen = orient_shake_count();
    orient_set_shake(true);
}

// Called every 100 ms from the refresh timer (LVGL task)
static void oracle_update(uint32_t now)
{
    bool active = scr_oracle && lv_screen_active() == scr_oracle;
    orient_set_shake(active);
    if (!active) return;
    int n = orient_shake_count();
    if (n != s_oracle_seen) {
        s_oracle_seen = n;
        lv_display_trigger_activity(NULL); // a shake wakes the screen
        if (s_oracle_state != 1 && !voice_busy()) {
            s_oracle_state = 1;
            s_oracle_t0 = now;
            lv_obj_set_style_opa(oracle_lbl, LV_OPA_TRANSP, 0);
            lv_label_set_text(oracle_hint, "");
            audio_earcon(EARCON_SHAKE);
        }
    }
    if (s_oracle_state == 1) {
        uint32_t t = now - s_oracle_t0;
        // the orb stirs: the rim pulses and the inner haze breathes
        int w = 3 + (int)(5 * fabsf(sinf(t * 0.012f)));
        lv_obj_set_style_border_width(oracle_orb, w, 0);
        lv_obj_set_style_border_opa(oracle_orb, LV_OPA_COVER, 0);
        int sz = 112 + (int)(16 * sinf(t * 0.009f));
        lv_obj_set_size(oracle_inner, sz, sz);
        lv_obj_center(oracle_inner);
        if (t >= ORACLE_STIR_MS) {
            int i;
            do { i = (int)(esp_random() % ORACLE_N); } while (i == s_oracle_last && ORACLE_N > 1);
            s_oracle_last = i;
            lv_obj_set_style_border_width(oracle_orb, 3, 0);
            lv_obj_set_style_border_opa(oracle_orb, LV_OPA_60, 0);
            lv_obj_set_size(oracle_inner, 124, 124);
            lv_obj_center(oracle_inner);
            const char *a = clips_oracle(i);
            lv_obj_set_style_text_font(oracle_lbl, strlen(a) > 24 ? &font_sv_16 : &font_sv_22, 0);
            lv_label_set_text(oracle_lbl, a);
            lv_obj_set_style_opa(oracle_lbl, LV_OPA_COVER, 0);
            lv_obj_fade_in(oracle_lbl, 700, 0);
            lv_label_set_text(oracle_hint, "Skaka igen för en ny fråga");
            voice_say(a); // pre-recorded in flash (D-065), else read aloud via the server
            s_oracle_state = 2;
        }
    }
}

static void clock_build(void)
{
    scr_clock = make_screen();
    lv_obj_add_event_cb(scr_clock, gesture_cb, LV_EVENT_GESTURE, NULL);
    lbl_time = lv_label_create(scr_clock);
    lv_obj_set_style_text_font(lbl_time, &font_clock_72, 0);
    lv_obj_set_style_text_color(lbl_time, COL_ACCENT, 0);
    lv_obj_align(lbl_time, LV_ALIGN_CENTER, 0, -34);
    lbl_day = lv_label_create(scr_clock);
    lv_obj_set_style_text_font(lbl_day, &font_sv_22, 0);
    lv_obj_set_style_text_color(lbl_day, COL_DIM, 0);
    lv_obj_align(lbl_day, LV_ALIGN_CENTER, 0, 26);
    lbl_date = lv_label_create(scr_clock);
    lv_obj_set_style_text_font(lbl_date, &font_sv_22, 0);
    lv_obj_align(lbl_date, LV_ALIGN_CENTER, 0, 56);
    lbl_cstatus = lv_label_create(scr_clock);
    lv_obj_set_width(lbl_cstatus, 220);
    lv_obj_set_style_text_align(lbl_cstatus, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(lbl_cstatus, COL_DIM, 0);
    lv_label_set_long_mode(lbl_cstatus, LV_LABEL_LONG_WRAP);
    lv_obj_align(lbl_cstatus, LV_ALIGN_BOTTOM_MID, 0, -12);
    lv_label_set_text(lbl_cstatus, "");
    clock_update();
}

// The clock and "Senaste svar" screens are built when shown and deleted when
// left, so their memory is freed. Returns true if cur is such a screen.
static bool forget_temp_screen(lv_obj_t *cur)
{
    if (scr_clock && cur == scr_clock) { scr_clock = NULL; return true; }
    if (scr_hist && cur == scr_hist) { scr_hist = NULL; return true; }
    if (scr_oracle && cur == scr_oracle) { scr_oracle = oracle_orb = oracle_inner = oracle_lbl = oracle_hint = NULL; orient_set_shake(false); return true; }
    if (scr_bricks && cur == scr_bricks) { scr_bricks = NULL; bricks_view_forget(); return true; }
    if (scr_sec && cur == scr_sec) {
        scr_sec = NULL;
        lbl_info = lbl_style = lbl_vol = lbl_text_btn = lbl_rot_btn = lbl_voice_btn = lbl_robot_btn = NULL;
        lbl_web_btn = lbl_cmp_btn = lbl_bri_btn = lbl_dim_btn = lbl_clock_btn = lbl_oracle_btn = NULL;
        lbl_start_btn = lbl_bricks_btn = NULL;
        return true;
    }
    if (scr_quick && cur == scr_quick) { scr_quick = q_vol_lbl = q_bri_lbl = q_text_lbl = NULL; return true; }
    if (scr_bpair && cur == scr_bpair) { scr_bpair = bpair_qr = bpair_lbl = NULL; return true; }
    if (scr_setup && cur == scr_setup) { scr_setup = NULL; setup_qr = lbl_setup_text = NULL; setup_stop(); return true; }
    if (scr_nets && cur == scr_nets) { scr_nets = NULL; nets_col = NULL; return true; }
    if (scr_intro && cur == scr_intro) { scr_intro = intro_title = intro_body = intro_foot = intro_art = NULL; return true; }
    return false;
}

// Show an app. Leaving the clock deletes its screen, so its memory is freed.
static void load_app(int a, lv_screen_load_anim_t anim)
{
    lv_obj_t *old = lv_screen_active();
    bool del_old = old && forget_temp_screen(old);
    lv_obj_t *target;
    if (a == APP_CLOCK) { clock_build(); target = scr_clock; }
    else if (a == APP_ORACLE) { oracle_build(); target = scr_oracle; }
    else target = scr_face;
    if (target == old) return;
    lv_screen_load_anim(target, anim, anim == LV_SCREEN_LOAD_ANIM_NONE ? 0 : 220, 0, del_old);
    s_app = a;
}

static void switch_app(int dir)
{
    for (int i = 1; i < APP_COUNT; i++) {
        int c = ((s_app + dir * i) % APP_COUNT + APP_COUNT) % APP_COUNT;
        if (app_visible(c)) {
            s_temp_face = false;
            load_app(c, dir > 0 ? LV_SCREEN_LOAD_ANIM_MOVE_LEFT : LV_SCREEN_LOAD_ANIM_MOVE_RIGHT);
            dots_show();
            return;
        }
    }
}

// ---- "Senaste svar" (F-046): the conversation memory, newest first ----
static void hist_close(void)
{
    if (!scr_hist || lv_screen_active() != scr_hist) return;
    scr_hist = NULL;
    lv_screen_load_anim(scr_face, LV_SCREEN_LOAD_ANIM_MOVE_BOTTOM, 220, 0, true);
}

static void on_hist_back(lv_event_t *e) { hist_close(); }

static void hist_gesture_cb(lv_event_t *e)
{
    if (lv_indev_get_gesture_dir(lv_indev_active()) == LV_DIR_BOTTOM) hist_close();
}

static lv_obj_t *make_button(lv_obj_t *parent, const char *text, lv_event_cb_t cb, void *arg);

static lv_obj_t *wrap_label(lv_obj_t *parent, const char *text, lv_color_t color)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_width(l, lv_pct(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(l, color, 0);
    lv_label_set_text(l, text);
    return l;
}

static void hist_open(void)
{
    if (scr_hist) return;
    scr_hist = make_screen();
    lv_obj_add_event_cb(scr_hist, hist_gesture_cb, LV_EVENT_GESTURE, NULL);
    lv_obj_t *col = lv_obj_create(scr_hist);
    lv_obj_remove_style_all(col);
    lv_obj_set_size(col, 240, 240);
    lv_obj_set_style_pad_all(col, 12, 0);
    lv_obj_set_style_pad_row(col, 6, 0);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_add_flag(col, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(col, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_t *title = lv_label_create(col);
    lv_obj_set_style_text_font(title, &font_sv_22, 0);
    lv_obj_set_style_text_color(title, COL_ACCENT, 0);
    lv_label_set_text(title, "Senaste svar");
    make_button(col, "Tillbaka", on_hist_back, NULL);
    int n = voice_history_count();
    if (n == 0) {
        wrap_label(col, "Inga svar att visa. Samtalet glöms efter fem minuters tystnad.", COL_DIM);
    } else {
        char *u = malloc(640), *b = malloc(1024);
        for (int i = 0; u && b && voice_history_item(i, u, 640, b, 1024); i++) {
            static char q[1400]; // LVGL task only; too big for its stack
            // F-054: with the comparison on, show both transcripts instead of "Du: …"
            if (!voice_history_compare(i, q, sizeof(q))) snprintf(q, sizeof(q), "Du: %s", u);
            lv_obj_t *lq = wrap_label(col, q, COL_DIM);
            if (i > 0) lv_obj_set_style_margin_top(lq, 10, 0);
            wrap_label(col, b, COL_TEXT);
        }
        free(u);
        free(b);
    }
    lv_screen_load_anim(scr_hist, LV_SCREEN_LOAD_ANIM_MOVE_TOP, 220, 0, false);
}

// ---- Wi-Fi setup screen (F-048): QR to join the device's network, then QR to the page ----
static void setup_close(void)
{
    lv_obj_t *cur = lv_screen_active();
    if (cur != scr_setup) { setup_stop(); return; }
    load_app(s_app, LV_SCREEN_LOAD_ANIM_NONE); // deletes the screen and stops the setup
}

// Screen changes from a button on a screen that gets deleted run after the event (F-048)
static void back_async(void *arg) { load_app(s_app, LV_SCREEN_LOAD_ANIM_NONE); }
static void setup_close_async(void *arg) { setup_close(); }
static void on_setup_cancel(lv_event_t *e) { lv_async_call(setup_close_async, NULL); }

static void setup_update(void)
{
    if (!scr_setup || lv_screen_active() != scr_setup) return;
    if (!setup_active()) { setup_close(); return; }
    char ssid[20], pass[12], txt[200], qr[80];
    setup_get_ap(ssid, sizeof(ssid), pass, sizeof(pass));
    int stage = wifi_ap_clients() > 0 ? 1 : 0;
    if (stage != s_setup_stage) {
        s_setup_stage = stage;
        if (stage == 0) snprintf(qr, sizeof(qr), "WIFI:T:WPA;S:%s;P:%s;;", ssid, pass);
        else snprintf(qr, sizeof(qr), "http://192.168.4.1/");
        lv_qrcode_update(setup_qr, qr, strlen(qr));
    }
    bool ok = false;
    const char *msg = setup_message(&ok);
    if (msg) snprintf(txt, sizeof(txt), "%s", msg);
    else if (stage == 0) snprintf(txt, sizeof(txt), "Skanna med kameran\n%s · %s", ssid, pass);
    else snprintf(txt, sizeof(txt), "Öppna sidan som kommer upp, eller skanna igen");
    if (strcmp(lv_label_get_text(lbl_setup_text), txt)) {
        lv_label_set_text(lbl_setup_text, txt);
        lv_obj_set_style_text_color(lbl_setup_text, msg && ok ? COL_ACCENT : COL_TEXT, 0);
    }
}

static void setup_open(void)
{
    if (scr_setup) return;
    if (!setup_start()) { ui_set_alert("Kunde inte starta prylens wifi"); return; }
    lv_obj_t *old = lv_screen_active();
    bool del = forget_temp_screen(old);
    s_temp_face = false;
    scr_setup = make_screen();
    lv_obj_t *t = lv_label_create(scr_setup);
    lv_obj_set_style_text_font(t, &font_sv_22, 0);
    lv_obj_set_style_text_color(t, COL_ACCENT, 0);
    lv_label_set_text(t, "Lägg till wifi");
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 2);
    setup_qr = lv_qrcode_create(scr_setup);
    lv_qrcode_set_size(setup_qr, 100);
    lv_qrcode_set_dark_color(setup_qr, lv_color_black());
    lv_qrcode_set_light_color(setup_qr, lv_color_white());
    lv_obj_set_style_border_color(setup_qr, lv_color_white(), 0);
    lv_obj_set_style_border_width(setup_qr, 5, 0);
    lv_obj_align(setup_qr, LV_ALIGN_TOP_MID, 0, 32);
    lbl_setup_text = lv_label_create(scr_setup);
    lv_obj_set_width(lbl_setup_text, 228);
    lv_obj_set_style_text_align(lbl_setup_text, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(lbl_setup_text, LV_LABEL_LONG_WRAP);
    lv_label_set_text(lbl_setup_text, "");
    lv_obj_align(lbl_setup_text, LV_ALIGN_TOP_MID, 0, 146);
    lv_obj_t *b = make_button(scr_setup, "Avbryt", on_setup_cancel, NULL);
    lv_obj_set_size(b, 120, 34);
    lv_obj_align(b, LV_ALIGN_BOTTOM_MID, 0, -4);
    s_setup_stage = -1;
    setup_update();
    lv_screen_load_anim(scr_setup, LV_SCREEN_LOAD_ANIM_NONE, 0, 0, del);
}

static void setup_open_async(void *arg) { setup_open(); }
static void on_setup_open(lv_event_t *e) { lv_async_call(setup_open_async, NULL); }

// ---- Saved networks (F-048): tap twice to remove one ----
static void on_nets_back(lv_event_t *e) { lv_async_call(back_async, NULL); }
static void nets_build(void);
static void nets_rebuild_async(void *arg) { if (nets_col) nets_build(); }

static void on_net(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (i < 0 || i >= s_nets_n) return;
    if (s_nets_armed == i && lv_tick_elaps(s_nets_armed_at) < 4000) {
        wifi_forget(s_nets[i]);
        s_nets_armed = -1;
    } else {
        s_nets_armed = i;
        s_nets_armed_at = lv_tick_get();
    }
    lv_async_call(nets_rebuild_async, NULL); // never delete the button inside its own event
}

static void nets_build(void)
{
    lv_obj_clean(nets_col);
    lv_obj_t *t = lv_label_create(nets_col);
    lv_obj_set_style_text_font(t, &font_sv_22, 0);
    lv_obj_set_style_text_color(t, COL_ACCENT, 0);
    lv_label_set_text(t, "Sparade wifi");
    s_nets_n = wifi_saved(s_nets, 5);
    char cur[33];
    wifi_get_ssid(cur, sizeof(cur));
    if (!s_nets_n) {
        lv_obj_t *l = lv_label_create(nets_col);
        lv_obj_set_width(l, lv_pct(100));
        lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_color(l, COL_DIM, 0);
        lv_label_set_text(l, "Inga sparade nät.");
    }
    for (int i = 0; i < s_nets_n; i++) {
        char txt[200];
        if (s_nets_armed == i) snprintf(txt, sizeof(txt), "Tryck igen för att ta bort %s", s_nets[i]);
        else snprintf(txt, sizeof(txt), "%s%s", s_nets[i], strcmp(cur, s_nets[i]) ? "" : " (ansluten)");
        lv_obj_t *b = make_button(nets_col, txt, on_net, (void *)(intptr_t)i);
        lv_obj_t *bl = lv_obj_get_child(b, 0);
        lv_label_set_long_mode(bl, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(bl, lv_pct(100));
        lv_obj_set_style_text_align(bl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_height(b, LV_SIZE_CONTENT);
        lv_obj_set_style_pad_ver(b, 10, 0);
        if (s_nets_armed == i) lv_obj_set_style_bg_color(b, lv_color_hex(0x5A2A2A), 0);
    }
    lv_obj_t *hint = lv_label_create(nets_col);
    lv_obj_set_width(hint, lv_pct(100));
    lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(hint, COL_DIM, 0);
    lv_label_set_text(hint, "Tryck två gånger på ett nät för att ta bort det.");
    make_button(nets_col, "Lägg till wifi", on_setup_open, NULL);
    make_button(nets_col, "Tillbaka", on_nets_back, NULL);
}

static void nets_open(void)
{
    if (scr_nets) return;
    lv_obj_t *old = lv_screen_active();
    bool del = forget_temp_screen(old);
    scr_nets = make_screen();
    nets_col = lv_obj_create(scr_nets);
    lv_obj_remove_style_all(nets_col);
    lv_obj_set_size(nets_col, 240, 240);
    lv_obj_set_style_pad_all(nets_col, 12, 0);
    lv_obj_set_style_pad_row(nets_col, 8, 0);
    lv_obj_set_flex_flow(nets_col, LV_FLEX_FLOW_COLUMN);
    lv_obj_add_flag(nets_col, LV_OBJ_FLAG_SCROLLABLE);
    s_nets_armed = -1;
    nets_build();
    lv_screen_load_anim(scr_nets, LV_SCREEN_LOAD_ANIM_NONE, 0, 0, del);
}

static void on_nets_open(lv_event_t *e) { nets_open(); }

// ---- F-053: a reminder that is due: chime, show it and read it aloud ----
static void reminder_tick(uint32_t now)
{
    static uint32_t last;
    if (now - last < 1000 || voice_busy()) return;
    last = now;
    reminder_t r;
    if (!reminders_due(&r)) return;
    lv_display_trigger_activity(NULL);
    set_brightness(s_bri_max);
    audio_earcon(EARCON_REMIND);
    face_set_emotion(EMO_SURPRISED);
    char msg[96];
    snprintf(msg, sizeof(msg), "Påminnelse: %s", r.text);
    ui_set_alert(msg);
    snprintf(msg, sizeof(msg), "Påminnelse. %s", r.text);
    voice_say(msg); // without Wi-Fi only the chime and the text
}

// ---- F-014: Bricks on Prylen ----
// Pairing: a QR code with the Bricks link; the token is made and registered first.
static void bpair_update(void)
{
    if (!scr_bpair || lv_screen_active() != scr_bpair) return;
    char link[100];
    bricks_link(link, sizeof(link));
    const char *msg = bricks_pair_message();
    if (link[0] && !bricks_pairing() && !msg) {
        if (!s_bpair_shown) { lv_qrcode_update(bpair_qr, link, strlen(link)); s_bpair_shown = true; }
        lv_obj_remove_flag(bpair_qr, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(bpair_lbl, "Skanna med mobilen. Spelet visas här när du spelar.");
    } else {
        lv_obj_add_flag(bpair_qr, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(bpair_lbl, msg ? msg : "Kopplar…");
    }
}

static void bpair_open_async(void *arg)
{
    if (scr_bpair) return;
    lv_obj_t *old = lv_screen_active();
    bool del = forget_temp_screen(old);
    char tok[40];
    if (!bricks_token(tok, sizeof(tok))) bricks_pair(); // makes and registers a new token
    scr_bpair = make_screen();
    lv_obj_t *t = lv_label_create(scr_bpair);
    lv_obj_set_style_text_font(t, &font_sv_22, 0);
    lv_obj_set_style_text_color(t, COL_ACCENT, 0);
    lv_label_set_text(t, "Koppla Bricks");
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 2);
    bpair_qr = lv_qrcode_create(scr_bpair);
    lv_qrcode_set_size(bpair_qr, 110);
    lv_qrcode_set_dark_color(bpair_qr, lv_color_black());
    lv_qrcode_set_light_color(bpair_qr, lv_color_white());
    lv_obj_set_style_border_color(bpair_qr, lv_color_white(), 0);
    lv_obj_set_style_border_width(bpair_qr, 5, 0);
    lv_obj_align(bpair_qr, LV_ALIGN_TOP_MID, 0, 32);
    bpair_lbl = lv_label_create(scr_bpair);
    lv_obj_set_width(bpair_lbl, 228);
    lv_obj_set_style_text_align(bpair_lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(bpair_lbl, LV_LABEL_LONG_WRAP);
    lv_label_set_text(bpair_lbl, "");
    lv_obj_align(bpair_lbl, LV_ALIGN_TOP_MID, 0, 154);
    lv_obj_t *b = make_button(scr_bpair, "Klar", on_nets_back, NULL);
    lv_obj_set_size(b, 120, 34);
    lv_obj_align(b, LV_ALIGN_BOTTOM_MID, 0, -4);
    s_bpair_shown = false;
    bpair_update();
    lv_screen_load_anim(scr_bpair, LV_SCREEN_LOAD_ANIM_NONE, 0, 0, del);
}

static void on_bpair_open(lv_event_t *e) { lv_async_call(bpair_open_async, NULL); }

// ---- D-065: a short introduction the first time (and from "Om prylen") ----
static int s_intro_step;

static const char *const INTRO_TITLE[4] = {"Prata med mig", "Byt app", "Svep upp och ned", "Meny"};
static const char *const INTRO_BODY[4] = {
    "Håll in BOOT medan du pratar. Släpp när du är klar.",
    "Svep åt sidan för Klocka och Orakel.",
    "Uppåt: senaste svaren.\nNedåt: volym och ljus.",
    "Tryck på PLUS-knappen för alla inställningar.",
};

static void intro_anim_x(void *o, int32_t v) { lv_obj_set_x((lv_obj_t *)o, v); }
static void intro_anim_y(void *o, int32_t v) { lv_obj_set_y((lv_obj_t *)o, v); }
static void intro_anim_ring(void *o, int32_t v)
{
    lv_obj_set_style_outline_pad((lv_obj_t *)o, v / 4, 0);
    lv_obj_set_style_outline_opa((lv_obj_t *)o, (lv_opa_t)(255 - v * 255 / 64), 0);
}

// The picture for each step: a pulsing button, or a fingertip that swipes
static void intro_art_build(int step)
{
    if (intro_art) lv_obj_delete(intro_art);
    intro_art = lv_obj_create(scr_intro);
    lv_obj_remove_style_all(intro_art);
    lv_obj_remove_flag(intro_art, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(intro_art, 240, 84);
    lv_obj_set_pos(intro_art, 0, 22);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    if (step == 0 || step == 3) {
        lv_obj_t *b = lv_obj_create(intro_art);
        lv_obj_remove_style_all(b);
        lv_obj_set_size(b, 96, 40);
        lv_obj_set_style_radius(b, 20, 0);
        lv_obj_set_style_bg_color(b, COL_BTN, 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(b, COL_ACCENT, 0);
        lv_obj_set_style_border_width(b, 2, 0);
        lv_obj_set_style_outline_color(b, COL_ACCENT, 0);
        lv_obj_set_style_outline_width(b, 3, 0);
        lv_obj_center(b);
        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text(l, step == 0 ? "BOOT" : "PLUS");
        lv_obj_center(l);
        lv_anim_set_var(&a, b);
        lv_anim_set_exec_cb(&a, intro_anim_ring);
        lv_anim_set_values(&a, 0, 64);
        lv_anim_set_duration(&a, 1100);
        lv_anim_set_repeat_delay(&a, 300);
    } else {
        bool horiz = step == 1;
        lv_obj_t *track = lv_obj_create(intro_art);
        lv_obj_remove_style_all(track);
        lv_obj_set_style_bg_color(track, COL_ACCENT, 0);
        lv_obj_set_style_bg_opa(track, LV_OPA_20, 0);
        lv_obj_set_style_radius(track, 3, 0);
        lv_obj_set_size(track, horiz ? 120 : 6, horiz ? 6 : 64);
        lv_obj_center(track);
        lv_obj_t *f = lv_obj_create(intro_art);
        lv_obj_remove_style_all(f);
        lv_obj_set_size(f, 26, 26);
        lv_obj_set_style_radius(f, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(f, COL_ACCENT, 0);
        lv_obj_set_style_bg_opa(f, LV_OPA_80, 0);
        lv_obj_set_style_shadow_color(f, COL_ACCENT, 0);
        lv_obj_set_style_shadow_width(f, 18, 0);
        lv_obj_set_style_shadow_opa(f, LV_OPA_50, 0);
        lv_obj_set_pos(f, horiz ? 167 : 107, horiz ? 29 : 59);
        lv_anim_set_var(&a, f);
        lv_anim_set_exec_cb(&a, horiz ? intro_anim_x : intro_anim_y);
        lv_anim_set_values(&a, horiz ? 167 : 59, horiz ? 47 : -1);
        lv_anim_set_duration(&a, 900);
        lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
        lv_anim_set_playback_duration(&a, 900); // there and back: left and right, up and down
        lv_anim_set_repeat_delay(&a, 400);
    }
    lv_anim_start(&a);
}

static void intro_show(int step)
{
    s_intro_step = step;
    lv_label_set_text(intro_title, INTRO_TITLE[step]);
    lv_label_set_text(intro_body, INTRO_BODY[step]);
    lv_label_set_text(intro_foot, step == 3 ? "Tryck för att börja" : "Tryck för att fortsätta");
    for (int i = 0; i < 4; i++) {
        lv_obj_set_style_bg_opa(intro_dots[i], i == step ? LV_OPA_COVER : LV_OPA_30, 0);
        lv_obj_set_width(intro_dots[i], i == step ? 18 : 8);
    }
    intro_art_build(step);
}

static void intro_next(lv_event_t *e)
{
    if (s_intro_step < 3) { intro_show(s_intro_step + 1); return; }
    load_app(s_app, LV_SCREEN_LOAD_ANIM_FADE_IN); // leaving deletes the intro screen
}

static void intro_open_async(void *arg)
{
    if (scr_intro) return;
    settings_set_int("intro", 1); // shown once by itself; "Visa introduktion" shows it again
    lv_obj_t *old = lv_screen_active();
    bool del = forget_temp_screen(old);
    scr_intro = make_screen();
    lv_obj_add_flag(scr_intro, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(scr_intro, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(scr_intro, intro_next, LV_EVENT_CLICKED, NULL);
    lv_obj_t *row = lv_obj_create(scr_intro);
    lv_obj_remove_style_all(row);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(row, 80, 8);
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, 12);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 6, 0);
    for (int i = 0; i < 4; i++) {
        intro_dots[i] = lv_obj_create(row);
        lv_obj_remove_style_all(intro_dots[i]);
        lv_obj_set_size(intro_dots[i], 8, 8);
        lv_obj_set_style_radius(intro_dots[i], 4, 0);
        lv_obj_set_style_bg_color(intro_dots[i], COL_ACCENT, 0);
    }
    intro_title = lv_label_create(scr_intro);
    lv_obj_set_style_text_font(intro_title, &font_sv_22, 0);
    lv_obj_set_style_text_color(intro_title, COL_ACCENT, 0);
    lv_obj_align(intro_title, LV_ALIGN_TOP_MID, 0, 112);
    intro_body = lv_label_create(scr_intro);
    lv_obj_set_width(intro_body, 212);
    lv_obj_set_style_text_align(intro_body, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(intro_body, LV_LABEL_LONG_WRAP);
    lv_obj_align(intro_body, LV_ALIGN_TOP_MID, 0, 142);
    intro_foot = lv_label_create(scr_intro);
    lv_obj_set_style_text_color(intro_foot, COL_DIM, 0);
    lv_obj_align(intro_foot, LV_ALIGN_BOTTOM_MID, 0, -8);
    intro_art = NULL;
    intro_show(0);
    lv_screen_load_anim(scr_intro, LV_SCREEN_LOAD_ANIM_FADE_IN, 250, 0, del);
}
static void on_intro_open(lv_event_t *e) { lv_async_call(intro_open_async, NULL); }

// ---- D-065: frame rate of the face, for "Om prylen" ----
static uint32_t s_frames, s_render_us, s_fps = 0, s_frame_ms = 0;
static int64_t s_render_t0;
static void render_evt(lv_event_t *e)
{
    if (lv_screen_active() != scr_face) return;
    if (lv_event_get_code(e) == LV_EVENT_RENDER_START) s_render_t0 = esp_timer_get_time();
    else if (s_render_t0) { s_frames++; s_render_us += (uint32_t)(esp_timer_get_time() - s_render_t0); s_render_t0 = 0; }
}
static void fps_update(uint32_t elapsed_ms)
{
    if (lv_screen_active() == scr_face && elapsed_ms > 0) {
        s_fps = (s_frames * 1000 + elapsed_ms / 2) / elapsed_ms;
        s_frame_ms = s_frames ? s_render_us / s_frames / 1000 : 0;
    }
    s_frames = s_render_us = 0;
}

static void update_toggle_labels(void);
static void on_bricks_toggle(lv_event_t *e)
{
    bricks_set_enabled(!bricks_enabled());
    update_toggle_labels();
}

// The Bricks screen opens by itself when a game is running (owner's Q2) and closes a while
// after the game ends, when the player leaves, or when summaries stop coming.
static bool bricks_can_take_over(void)
{
    lv_obj_t *cur = lv_screen_active();
    if (voice_busy() || s_temp_face) return false;
    // B-066: also from the pairing screen, where the owner waits for the game (not from the menu, Q31)
    return cur == scr_face || (scr_clock && cur == scr_clock) || (scr_oracle && cur == scr_oracle) ||
           (scr_bpair && cur == scr_bpair);
}

static void bricks_ui_tick(uint32_t now)
{
    bricks_state_t st;
    uint32_t seq;
    int64_t age;
    if (!bricks_get(&st, &seq, &age)) return;
    bool active = st.status == BRICKS_COUNTDOWN || st.status == BRICKS_PLAYING || st.status == BRICKS_PAUSED;
    if (seq != s_bricks_seen) {
        s_bricks_seen = seq;
        // a summary saved on the server long ago (sent again on reconnect) does not take over the screen
        time_t t = time(NULL);
        bool fresh = st.at_ms == 0 || t < 1700000000 || (long long)t * 1000 - st.at_ms < 120000;
        if (active && fresh && !scr_bricks && bricks_enabled() && bricks_can_take_over()) {
            lv_obj_t *old = lv_screen_active();
            bool del = forget_temp_screen(old);
            scr_bricks = make_screen();
            bricks_view_create(scr_bricks);
            lv_obj_add_event_cb(scr_bricks, gesture_cb, LV_EVENT_GESTURE, NULL);
            lv_screen_load_anim(scr_bricks, LV_SCREEN_LOAD_ANIM_FADE_IN, 250, 0, del);
        }
        if (scr_bricks) bricks_view_update(&st);
        if (!active) s_bricks_end_at = now;
    }
    if (scr_bricks && lv_screen_active() == scr_bricks && !voice_busy()) {
        uint32_t wait = st.status == BRICKS_LEFT ? 5000 : 20000;
        if ((!active && now - s_bricks_end_at > wait) || (active && age > 60000)) load_app(s_app, LV_SCREEN_LOAD_ANIM_FADE_IN);
    }
}

// ---- D-065: menu sections, quick panel, face picker and app dots ----
enum { SEC_SOUND, SEC_VOICE, SEC_FACE, SEC_SCREEN, SEC_APPS, SEC_WIFI, SEC_ABOUT, SEC_COUNT };
static const char *const SEC_NAMES[SEC_COUNT] = {"Ljud", "Röst och samtal", "Ansikte och text", "Skärm", "Appar", "Wifi", "Om prylen"};
static void on_vol(lv_event_t *e);
static void on_audiotest(lv_event_t *e);
static void on_text(lv_event_t *e);
static void on_voice(lv_event_t *e);
static void on_robot(lv_event_t *e);
static void on_web(lv_event_t *e);
static void on_cmp(lv_event_t *e);
static void on_bri(lv_event_t *e);
static void on_dim(lv_event_t *e);
static void on_rot(lv_event_t *e);
static void on_calibrate(lv_event_t *e);
static void on_clock_toggle(lv_event_t *e);
static void on_oracle_toggle(lv_event_t *e);
static void on_start_app(lv_event_t *e);
static void on_update(lv_event_t *e);
static void on_reset_restarts(lv_event_t *e);
static void on_setup_open(lv_event_t *e);
static void on_nets_open(lv_event_t *e);
static void on_bpair_open(lv_event_t *e);
static void on_bricks_toggle(lv_event_t *e);
static void update_vol_style_labels(void);
static void update_toggle_labels(void);
static void set_text_on(bool on);
static void sec_open_async(void *arg);
static void picker_open_async(void *arg);

static void dots_show(void)
{
    if (!s_dots) {
        s_dots = lv_obj_create(lv_layer_top());
        lv_obj_remove_style_all(s_dots);
        lv_obj_set_size(s_dots, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(s_dots, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_column(s_dots, 8, 0);
        lv_obj_remove_flag(s_dots, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_align(s_dots, LV_ALIGN_TOP_MID, 0, 6);
    }
    lv_obj_clean(s_dots);
    for (int a = 0; a < APP_COUNT; a++) {
        if (!app_visible(a)) continue;
        lv_obj_t *d = lv_obj_create(s_dots);
        lv_obj_remove_style_all(d);
        lv_obj_set_size(d, a == s_app ? 18 : 7, 7);
        lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(d, a == s_app ? COL_ACCENT : COL_DIM, 0);
    }
    lv_obj_align(s_dots, LV_ALIGN_TOP_MID, 0, 6);
    lv_obj_remove_flag(s_dots, LV_OBJ_FLAG_HIDDEN);
    s_dots_until = lv_tick_get() + 1500;
}

static lv_obj_t *sec_column(lv_obj_t *scr, const char *title)
{
    lv_obj_t *col = lv_obj_create(scr);
    lv_obj_remove_style_all(col);
    lv_obj_set_size(col, 240, 240);
    lv_obj_set_style_pad_all(col, 12, 0);
    lv_obj_set_style_pad_row(col, 8, 0);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_add_flag(col, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *t = lv_label_create(col);
    lv_obj_set_style_text_font(t, &font_sv_22, 0);
    lv_obj_set_style_text_color(t, COL_ACCENT, 0);
    lv_label_set_text(t, title);
    return col;
}

static lv_obj_t *sec_label(lv_obj_t *col, const char *text, lv_color_t c)
{
    lv_obj_t *l = lv_label_create(col);
    lv_obj_set_width(l, lv_pct(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(l, c, 0);
    lv_label_set_text(l, text);
    return l;
}

static void hub_async(void *arg)
{
    lv_obj_t *old = lv_screen_active();
    bool del = forget_temp_screen(old);
    if (s_hub_title) lv_obj_set_style_text_color(s_hub_title, COL_ACCENT, 0);
    lv_screen_load_anim(scr_menu, LV_SCREEN_LOAD_ANIM_FADE_IN, 150, 0, del);
}
static void on_hub(lv_event_t *e) { lv_async_call(hub_async, NULL); }
static void on_sec(lv_event_t *e) { lv_async_call(sec_open_async, lv_event_get_user_data(e)); }

// F-053: reminders in "Röst och samtal"; tap twice to remove one
static void on_rem(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (s_rem_armed == i && lv_tick_elaps(s_rem_armed_at) < 4000) { reminders_remove_index(i); s_rem_armed = -1; }
    else { s_rem_armed = i; s_rem_armed_at = lv_tick_get(); }
    lv_async_call(sec_open_async, (void *)(intptr_t)SEC_VOICE);
}

static void on_pick(lv_event_t *e) { lv_async_call(picker_open_async, NULL); }

static void sec_open_async(void *arg)
{
    int id = (int)(intptr_t)arg;
    lv_obj_t *old = lv_screen_active();
    bool del = forget_temp_screen(old);
    if (scr_sec) { lv_obj_delete(scr_sec); scr_sec = NULL; } // left behind by a screen opened from it
    if (id != SEC_VOICE) s_rem_armed = -1;
    s_sec = id;
    scr_sec = make_screen();
    lv_obj_t *col = sec_column(scr_sec, SEC_NAMES[id]);
    switch (id) {
    case SEC_SOUND:
        lbl_vol = sec_label(col, "", COL_TEXT);
        make_button(col, "Volym +", on_vol, (void *)(intptr_t)10);
        make_button(col, "Volym −", on_vol, (void *)(intptr_t)-10);
        make_button(col, "Ljudtest", on_audiotest, NULL);
        break;
    case SEC_VOICE: {
        lbl_voice_btn = lv_obj_get_child(make_button(col, "", on_voice, NULL), 0);
        lbl_robot_btn = lv_obj_get_child(make_button(col, "", on_robot, NULL), 0);
        lbl_web_btn = lv_obj_get_child(make_button(col, "", on_web, NULL), 0);
        lbl_cmp_btn = lv_obj_get_child(make_button(col, "", on_cmp, NULL), 0);
        lv_obj_t *h = sec_label(col, "Påminnelser", COL_ACCENT);
        lv_obj_set_style_text_font(h, &font_sv_22, 0);
        reminder_t rs[REMINDERS_MAX];
        int n = reminders_get(rs, REMINDERS_MAX);
        if (!n) sec_label(col, "Inga påminnelser. Säg till exempel \"påminn mig klockan tre att ringa mamma\".", COL_DIM);
        for (int i = 0; i < n; i++) {
            char txt[120];
            time_t t = (time_t)rs[i].at;
            struct tm tm;
            localtime_r(&t, &tm);
            if (s_rem_armed == i) snprintf(txt, sizeof(txt), "Tryck igen för att ta bort");
            else snprintf(txt, sizeof(txt), "%04d-%02d-%02d %02d:%02d %s", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                          tm.tm_hour, tm.tm_min, rs[i].text);
            lv_obj_t *b = make_button(col, txt, on_rem, (void *)(intptr_t)i);
            lv_obj_t *bl = lv_obj_get_child(b, 0);
            lv_label_set_long_mode(bl, LV_LABEL_LONG_WRAP);
            lv_obj_set_width(bl, lv_pct(100));
            lv_obj_set_style_text_align(bl, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_set_height(b, LV_SIZE_CONTENT);
            lv_obj_set_style_pad_ver(b, 10, 0);
            if (s_rem_armed == i) lv_obj_set_style_bg_color(b, lv_color_hex(0x5A2A2A), 0);
        }
        break;
    }
    case SEC_FACE:
        lbl_style = sec_label(col, "", COL_TEXT);
        make_button(col, "Välj ansikte", on_pick, NULL);
        lbl_text_btn = lv_obj_get_child(make_button(col, "", on_text, NULL), 0);
        break;
    case SEC_SCREEN:
        lbl_bri_btn = lv_obj_get_child(make_button(col, "", on_bri, NULL), 0);
        lbl_dim_btn = lv_obj_get_child(make_button(col, "", on_dim, NULL), 0);
        lbl_rot_btn = lv_obj_get_child(make_button(col, "", on_rot, NULL), 0);
        make_button(col, "Kalibrera vridning", on_calibrate, NULL);
        break;
    case SEC_APPS:
        lbl_clock_btn = lv_obj_get_child(make_button(col, "", on_clock_toggle, NULL), 0);
        lbl_oracle_btn = lv_obj_get_child(make_button(col, "", on_oracle_toggle, NULL), 0);
        lbl_start_btn = lv_obj_get_child(make_button(col, "", on_start_app, NULL), 0);
        make_button(col, "Koppla Bricks", on_bpair_open, NULL);
        lbl_bricks_btn = lv_obj_get_child(make_button(col, "", on_bricks_toggle, NULL), 0);
        break;
    case SEC_WIFI:
        make_button(col, "Lägg till wifi", on_setup_open, NULL);
        make_button(col, "Sparade wifi", on_nets_open, NULL);
        break;
    case SEC_ABOUT:
        lbl_info = sec_label(col, "", COL_TEXT);
        make_button(col, "Sök uppdatering", on_update, NULL);
        make_button(col, "Nollställ omstarter", on_reset_restarts, NULL);
        make_button(col, "Visa introduktion", on_intro_open, NULL);
        break;
    }
    make_button(col, "Tillbaka", on_hub, NULL);
    update_vol_style_labels();
    update_toggle_labels();
    lv_screen_load_anim(scr_sec, LV_SCREEN_LOAD_ANIM_FADE_IN, 150, 0, del);
}

// Face picker: the real face with arrows; swipe or tap the arrows, "Klar" goes back
static void picker_close(void)
{
    if (s_picker) { lv_obj_delete(s_picker); s_picker = s_picker_name = NULL; }
}

static void picker_step(int d)
{
    face_set_style(face_get_style() + d);
    if (s_picker_name) lv_label_set_text(s_picker_name, face_style_name(face_get_style()));
}

static void on_pick_prev(lv_event_t *e) { picker_step(-1); }
static void on_pick_next(lv_event_t *e) { picker_step(1); }
static void picker_done_async(void *arg)
{
    picker_close();
    if (s_hub_title) lv_obj_set_style_text_color(s_hub_title, COL_ACCENT, 0);
    lv_async_call(sec_open_async, (void *)(intptr_t)SEC_FACE);
}
static void on_pick_done(lv_event_t *e) { lv_async_call(picker_done_async, NULL); }

static void picker_open_async(void *arg)
{
    lv_obj_t *old = lv_screen_active();
    bool del = forget_temp_screen(old);
    picker_close();
    s_temp_face = false;
    s_picker = lv_obj_create(scr_face);
    lv_obj_remove_style_all(s_picker);
    lv_obj_set_size(s_picker, 240, 84);
    lv_obj_align(s_picker, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(s_picker, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_picker, LV_OPA_80, 0);
    lv_obj_remove_flag(s_picker, LV_OBJ_FLAG_SCROLLABLE);
    s_picker_name = lv_label_create(s_picker);
    lv_obj_set_style_text_font(s_picker_name, &font_sv_22, 0);
    lv_label_set_text(s_picker_name, face_style_name(face_get_style()));
    lv_obj_align(s_picker_name, LV_ALIGN_TOP_MID, 0, 4);
    lv_obj_t *b = make_button(s_picker, LV_SYMBOL_LEFT, on_pick_prev, NULL);
    lv_obj_set_style_text_font(lv_obj_get_child(b, 0), &lv_font_montserrat_14, 0);
    lv_obj_set_size(b, 64, 40);
    lv_obj_align(b, LV_ALIGN_BOTTOM_LEFT, 8, -6);
    b = make_button(s_picker, "Klar", on_pick_done, NULL);
    lv_obj_set_size(b, 84, 40);
    lv_obj_align(b, LV_ALIGN_BOTTOM_MID, 0, -6);
    b = make_button(s_picker, LV_SYMBOL_RIGHT, on_pick_next, NULL);
    lv_obj_set_style_text_font(lv_obj_get_child(b, 0), &lv_font_montserrat_14, 0);
    lv_obj_set_size(b, 64, 40);
    lv_obj_align(b, LV_ALIGN_BOTTOM_RIGHT, -8, -6);
    lv_screen_load_anim(scr_face, LV_SCREEN_LOAD_ANIM_FADE_IN, 150, 0, del);
}

// Quick panel: swipe down for volume, brightness and text
static void quick_labels(void)
{
    char t[40];
    if (q_vol_lbl) { snprintf(t, sizeof(t), "Volym %d", audio_get_volume()); lv_label_set_text(q_vol_lbl, t); }
    if (q_bri_lbl) { snprintf(t, sizeof(t), "Ljusstyrka %d %%", s_bri_max); lv_label_set_text(q_bri_lbl, t); }
    if (q_text_lbl) lv_label_set_text(q_text_lbl, s_text_on ? "Text: visas" : "Text: dold");
}

static void on_q_vol(lv_event_t *e)
{
    lv_obj_t *sl = lv_event_get_target(e);
    int v = lv_slider_get_value(sl) / 10 * 10;
    audio_set_volume(v);
    if (lv_event_get_code(e) == LV_EVENT_RELEASED) audio_earcon(EARCON_TICK);
    quick_labels();
}

static void on_q_bri(lv_event_t *e)
{
    lv_obj_t *sl = lv_event_get_target(e);
    s_bri_max = lv_slider_get_value(sl) / 10 * 10;
    if (s_bri_dim >= s_bri_max) s_bri_dim = 15;
    settings_set_int("bri_max", s_bri_max);
    set_brightness(s_bri_max);
    quick_labels();
}

static void on_q_text(lv_event_t *e) { set_text_on(!s_text_on); quick_labels(); }
static void quick_close_async(void *arg) { load_app(s_app, LV_SCREEN_LOAD_ANIM_FADE_IN); }
static void on_q_done(lv_event_t *e) { lv_async_call(quick_close_async, NULL); }
static void quick_gesture_cb(lv_event_t *e)
{
    if (lv_indev_get_gesture_dir(lv_indev_active()) == LV_DIR_TOP) lv_async_call(quick_close_async, NULL);
}

static lv_obj_t *quick_slider(lv_obj_t *col, int min, int max, int val, lv_event_cb_t cb)
{
    lv_obj_t *sl = lv_slider_create(col);
    lv_obj_set_width(sl, lv_pct(92));
    lv_obj_set_height(sl, 12);
    lv_obj_set_style_margin_left(sl, 8, 0);
    lv_slider_set_range(sl, min, max);
    lv_slider_set_value(sl, val, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(sl, COL_BTN, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(sl, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(sl, COL_ACCENT, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(sl, COL_ACCENT, LV_PART_KNOB);
    lv_obj_set_style_pad_all(sl, 6, LV_PART_KNOB);
    lv_obj_add_event_cb(sl, cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(sl, cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_flag(sl, LV_OBJ_FLAG_GESTURE_BUBBLE);
    return sl;
}

static void quick_open_async(void *arg)
{
    if (scr_quick) return;
    lv_obj_t *old = lv_screen_active();
    bool del = forget_temp_screen(old);
    scr_quick = make_screen();
    lv_obj_add_event_cb(scr_quick, quick_gesture_cb, LV_EVENT_GESTURE, NULL);
    lv_obj_t *col = sec_column(scr_quick, "Snabbval");
    lv_obj_set_style_pad_row(col, 10, 0);
    q_vol_lbl = sec_label(col, "", COL_TEXT);
    quick_slider(col, 0, 100, audio_get_volume(), on_q_vol);
    q_bri_lbl = sec_label(col, "", COL_TEXT);
    quick_slider(col, 40, 100, s_bri_max, on_q_bri);
    q_text_lbl = lv_obj_get_child(make_button(col, "", on_q_text, NULL), 0);
    make_button(col, "Fler inställningar", on_hub, NULL);
    make_button(col, "Klar", on_q_done, NULL);
    quick_labels();
    lv_screen_load_anim(scr_quick, LV_SCREEN_LOAD_ANIM_OVER_BOTTOM, 200, 0, del);
}

static void gesture_cb(lv_event_t *e)
{
    lv_dir_t d = lv_indev_get_gesture_dir(lv_indev_active());
    s_gestured = true;
    if (voice_busy()) return;
    if (s_picker) { // D-065: in the face picker a swipe changes the face
        if (d == LV_DIR_LEFT || d == LV_DIR_RIGHT) picker_step(d == LV_DIR_LEFT ? 1 : -1);
        return;
    }
    lv_obj_t *cur = lv_screen_active();
    if (d == LV_DIR_LEFT) switch_app(1);
    else if (d == LV_DIR_RIGHT) switch_app(-1);
    else if (d == LV_DIR_TOP && cur == scr_face) hist_open();
    else if (d == LV_DIR_BOTTOM && (cur == scr_face || (scr_clock && cur == scr_clock) || (scr_oracle && cur == scr_oracle)))
        lv_async_call(quick_open_async, NULL); // D-065: quick panel
}

// ---- Wi-Fi feedback (F-033): search gaze, happy chime, sad tone ----
// (D-065 menu code follows the Wi-Fi feedback section)
static void wifi_feedback(uint32_t now)
{
    static int prev = -1;
    static uint32_t since, hold_until;
    static bool alerted, first_connect = true;
    wifi_state_t ws = wifi_get_state();
    bool busy = voice_busy();
    face_set_searching(ws == WIFI_ST_CONNECTING);
    if (prev < 0) { prev = ws; since = now; }
    if ((int)ws != prev) {
        if (ws == WIFI_ST_CONNECTED) {
            if (!busy) { face_set_emotion(EMO_HAPPY); hold_until = now + 2500; }
            if (!(first_connect && restart_quiet())) audio_earcon(EARCON_WIFI_OK);
            alerted = false;
            first_connect = false;
        } else if (prev == WIFI_ST_CONNECTED) {
            if (!busy) { face_set_emotion(EMO_SAD); hold_until = now + 3000; }
            audio_earcon(EARCON_WIFI_LOST);
            ui_set_alert("Wifi tappades – letar…");
            alerted = true;
            since = now;
        } else {
            since = now;
        }
        prev = ws;
    }
    if (ws != WIFI_ST_CONNECTED && !alerted && now - since > 30000) {
        if (!busy) { face_set_emotion(EMO_SAD); hold_until = now + 3000; }
        audio_earcon(EARCON_WIFI_LOST);
        ui_set_alert(ws == WIFI_ST_NO_CONFIG ? "Ingen wifi – välj Lägg till wifi i menyn"
                                             : "Hittar ingen sparad wifi – letar vidare");
        alerted = true;
    }
    if (hold_until && now > hold_until) {
        hold_until = 0;
        if (!busy) face_set_emotion(EMO_NEUTRAL);
    }
}

static void refresh_cb(lv_timer_t *t)
{
    static uint32_t last_slow;
    uint32_t now = lv_tick_get();
    bool status_active = s_status_until > esp_timer_get_time();
    if (s_status_dirty || now - last_slow > 1000) {
        s_status_dirty = false;
        const char *t = status_active ? ((s_text_on || s_status_alert) ? s_status : "")
                                      : (s_text_on ? default_status() : "");
        // D-065: a caption - replies bright on a dark plate, alerts amber, hints dim and bare
        int kind = !status_active ? 0 : s_status_alert ? 2 : 1;
        static int s_kind = -1;
        if (strcmp(lv_label_get_text(lbl_status), t) || kind != s_kind) {
            s_kind = kind;
            lv_label_set_text(lbl_status, t);
            lv_obj_set_style_text_color(lbl_status, kind == 2 ? COL_ALERT : kind == 1 ? COL_TEXT : COL_DIM, 0);
            lv_obj_set_style_bg_opa(status_box, kind && *t ? LV_OPA_70 : LV_OPA_TRANSP, 0);
            lv_obj_update_layout(lbl_status);
            s_status_h = lv_obj_get_height(lbl_status);
            int h = s_status_h < STATUS_MAX_H ? s_status_h : STATUS_MAX_H;
            lv_obj_set_height(status_clip, h);
            if (*t) lv_obj_remove_flag(status_box, LV_OBJ_FLAG_HIDDEN);
            else lv_obj_add_flag(status_box, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_y(lbl_status, 0);
        }
        if (scr_clock) lv_label_set_text(lbl_cstatus, status_active && s_status_alert ? s_status : "");
    }
    oracle_update(now); // F-057
    if (s_dots && !lv_obj_has_flag(s_dots, LV_OBJ_FLAG_HIDDEN) && (int32_t)(now - s_dots_until) > 0)
        lv_obj_add_flag(s_dots, LV_OBJ_FLAG_HIDDEN);
    reminder_tick(now);  // F-053
    bricks_ui_tick(now); // F-014
    bpair_update();
    // F-046: a long reply scrolls up while it is spoken, keeping the spoken part mid-box
    int over = s_status_h - STATUS_MAX_H;
    float prog = voice_speak_progress();
    if (over > 0 && prog >= 0) {
        int y = (int)(prog * s_status_h) - STATUS_MAX_H / 2;
        if (y < 0) y = 0;
        if (y > over) y = over;
        if (y < over) y -= y % CAP_LINE; // whole lines, like subtitles
        lv_obj_set_y(lbl_status, -y);
    }
    if (scr_test && lv_screen_active() == scr_test) lv_bar_set_value(bar_level, s_mic_level, LV_ANIM_OFF);
    if (now - last_slow < 1000) return;
    fps_update(now - last_slow); // D-065
    last_slow = now;

    wifi_feedback(now);

    // D-065: the introduction shows once by itself, when the face is up and Wi-Fi works
    static bool intro_checked;
    if (!intro_checked && now > 4000 && lv_screen_active() == scr_face && wifi_get_state() == WIFI_ST_CONNECTED &&
        !voice_busy() && !setup_active()) {
        intro_checked = true;
        if (!settings_get_int("intro", 0)) lv_async_call(intro_open_async, NULL);
    }

    // F-048: Wi-Fi setup screen, saved networks, and setup by itself when nothing is saved
    setup_update();
    if (s_nets_armed >= 0 && lv_tick_elaps(s_nets_armed_at) > 4000) {
        s_nets_armed = -1;
        if (nets_col) nets_build();
    }
    static bool auto_setup_done;
    if (!auto_setup_done && now > 4000 && wifi_get_state() == WIFI_ST_NO_CONFIG &&
        lv_screen_active() == scr_face && !voice_busy()) {
        auto_setup_done = true;
        setup_open();
    }
    if (scr_clock && lv_screen_active() == scr_clock) clock_update();

    // Back to the app after a voice turn started from it (D-035)
    if (s_temp_face && lv_screen_active() == scr_face && !voice_busy() && !orient_calibrating()) {
        if (!s_temp_face_idle) s_temp_face_idle = now;
        else if (now - s_temp_face_idle > 3000) {
            s_temp_face = false;
            s_temp_face_idle = 0;
            load_app(s_app, LV_SCREEN_LOAD_ANIM_FADE_IN);
        }
    } else {
        s_temp_face_idle = 0;
    }

    // Icons: wifi + battery
    int bat = power_battery_level();
    const char *bat_sym = bat > 80 ? LV_SYMBOL_BATTERY_FULL : bat > 55 ? LV_SYMBOL_BATTERY_3 :
                          bat > 30 ? LV_SYMBOL_BATTERY_2 : bat > 10 ? LV_SYMBOL_BATTERY_1 : LV_SYMBOL_BATTERY_EMPTY;
    char icons[32];
    snprintf(icons, sizeof(icons), "%s  %s", wifi_get_state() == WIFI_ST_CONNECTED ? LV_SYMBOL_WIFI : "",
             !power_on_battery() ? LV_SYMBOL_USB : bat >= 0 ? bat_sym : "");
    lv_label_set_text(lbl_icons, s_text_on ? icons : ""); // F-024: icons follow the text setting

    if (lbl_info && scr_sec && lv_screen_active() == scr_sec) { // D-065: "Om prylen"
        char ssid[33], ip[16], server[128];
        wifi_get_ssid(ssid, sizeof(ssid));
        wifi_get_ip(ip, sizeof(ip));
        bool has_server = settings_get_str("server_url", server, sizeof(server));
        char nets[5][33];
        int nn = wifi_saved(nets, 5);
        char batt[120], quota[160];
        battery_text(batt, sizeof(batt));
        usage_text(quota, sizeof(quota));
        // F-058: when the device last started. The clock is set from the network
        // after start, so the time is worked out backwards from the uptime.
        char restart_text[120];
        time_t now_t = time(NULL);
        int64_t up_s = esp_timer_get_time() / 1000000;
        if (now_t > 1700000000) {
            time_t boot = now_t - (time_t)up_s;
            struct tm tm;
            localtime_r(&boot, &tm);
            snprintf(restart_text, sizeof(restart_text), "%s, %04d-%02d-%02d %02d:%02d", restart_reason(),
                     tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min);
        } else {
            snprintf(restart_text, sizeof(restart_text), "%s", restart_reason());
        }
        char bricks_text[90]; // F-014: where the game feed stops, if it does
        bricks_status_text(bricks_text, sizeof(bricks_text));
        char fps_text[80]; // D-065: measured while the face was last shown
        if (s_fps) snprintf(fps_text, sizeof(fps_text), "Ansiktet: %u bilder/s, %u ms per bild", (unsigned)s_fps, (unsigned)s_frame_ms);
        else snprintf(fps_text, sizeof(fps_text), "Ansiktet: bildfrekvensen mäts när ansiktet visas");
        static char info[1100];
        snprintf(info, sizeof(info),
                 "Version: %s\nWifi: %s (%s), %d sparade\nIP: %s\nServer: %s\n%s\n%s\n"
                 "Minne: %u kB ledigt, största bit %u kB\n%s\n%s\nSenaste omstart: %s\nOväntade omstarter: %d%s%s",
                 app_version(), ssid,
                 wifi_get_state() == WIFI_ST_CONNECTED ? "ansluten" :
                 wifi_get_state() == WIFI_ST_CONNECTING ? "letar" : "saknas",
                 nn, ip, has_server ? "inställd" : "saknas",
                 batt, quota,
                 (unsigned)(esp_get_free_heap_size() / 1024),
                 (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024),
                 fps_text, bricks_text, restart_text, restart_unexpected_count(),
                 restart_unexpected_info()[0] ? "\nSenaste oväntade: " : "", restart_unexpected_info());
        lv_label_set_text(lbl_info, info);
    }

    // Dim and turn off the screen when idle (F-012)
    uint32_t idle = lv_display_get_inactive_time(NULL);
    if (voice_busy() || ui_audio_test_active() || setup_active()) idle = 0;
    // F-042: the clock stays dimmed instead of going dark while on the charger
    bool clock_stays = s_app == APP_CLOCK && scr_clock && lv_screen_active() == scr_clock && !power_on_battery();
    if (idle > 180000 && !clock_stays) { set_brightness(0); face_set_emotion(EMO_SLEEPY); }
    else if (idle > 60000) { set_brightness(s_bri_dim); face_set_emotion(EMO_SLEEPY); }
    else {
        if (s_brightness < s_bri_max && !voice_busy()) face_set_emotion(EMO_NEUTRAL);
        set_brightness(s_bri_max);
    }
}

static lv_obj_t *make_screen(void)
{
    lv_obj_t *s = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(s, lv_color_black(), 0);
    lv_obj_set_style_text_color(s, COL_TEXT, 0);
    lv_obj_set_style_text_font(s, &font_sv_16, 0);
    return s;
}

static lv_obj_t *make_button(lv_obj_t *parent, const char *text, lv_event_cb_t cb, void *arg)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_width(b, lv_pct(100));
    lv_obj_set_height(b, 40);
    lv_obj_set_style_bg_color(b, COL_BTN, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x2F4552), LV_STATE_PRESSED);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_radius(b, 12, 0);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, text);
    lv_obj_center(l);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, arg);
    return b;
}

static void update_toggle_labels(void);

static void set_text_on(bool on)
{
    s_text_on = on;
    settings_set_int("text_on", on);
    s_status_until = 0;
    s_status_dirty = true;
    if (!on && lbl_icons) lv_label_set_text(lbl_icons, "");
    update_toggle_labels();
}

static bool s_wake_press; // B-037: this press woke a dimmed or dark screen

// B-061: on any screen, a touch on a dimmed or dark screen only wakes it. The
// touch driver's read callback is wrapped; the press is hidden from LVGL until
// the finger lifts, so no button under the finger is clicked.
static lv_indev_read_cb_t s_touch_read;
static bool s_touch_swallow;
static void touch_read_guard(lv_indev_t *indev, lv_indev_data_t *data)
{
    s_touch_read(indev, data);
    if (data->state == LV_INDEV_STATE_PRESSED) {
        if (!s_touch_swallow && s_brightness >= 0 && s_brightness < s_bri_max) {
            s_touch_swallow = true;
            set_brightness(s_bri_max);
            lv_display_trigger_activity(NULL);
            if (!voice_busy()) face_set_emotion(EMO_NEUTRAL);
        }
        if (s_touch_swallow) data->state = LV_INDEV_STATE_RELEASED;
    } else {
        s_touch_swallow = false;
    }
}

static void touch_guard_install(void)
{
    for (lv_indev_t *i = lv_indev_get_next(NULL); i; i = lv_indev_get_next(i)) {
        if (lv_indev_get_type(i) == LV_INDEV_TYPE_POINTER && lv_indev_get_read_cb(i) != touch_read_guard) {
            s_touch_read = lv_indev_get_read_cb(i);
            lv_indev_set_read_cb(i, touch_read_guard);
            return;
        }
    }
}

static void face_touch_cb(lv_event_t *e)
{
    lv_event_code_t c = lv_event_get_code(e);
    if (c == LV_EVENT_PRESSED) {
        s_gestured = false;
        // A press on a dimmed or dark screen only wakes it; the next short tap toggles the text
        s_wake_press = s_brightness >= 0 && s_brightness < s_bri_max;
        if (s_wake_press) {
            set_brightness(s_bri_max);
            if (!voice_busy()) face_set_emotion(EMO_NEUTRAL);
        }
    } else if (c == LV_EVENT_LONG_PRESSED) {
        if (!s_gestured && !s_picker) voice_button(true);
    } else if (c == LV_EVENT_RELEASED) voice_button(false);
    else if (c == LV_EVENT_SHORT_CLICKED && !voice_busy() && !s_wake_press && !s_gestured && !s_picker) set_text_on(!s_text_on);
}

static void on_audiotest(lv_event_t *e)
{
    lv_screen_load(scr_test);
    audiotest_start();
}

static void on_back(lv_event_t *e)
{
    if (lv_screen_active() == scr_test) audiotest_stop();
    load_app(s_app, LV_SCREEN_LOAD_ANIM_NONE);
}

static void update_vol_style_labels(void)
{
    char t[48];
    snprintf(t, sizeof(t), "Volym: %d", audio_get_volume());
    if (lbl_vol) lv_label_set_text(lbl_vol, t);
    snprintf(t, sizeof(t), "Ansikte: %s", face_style_name(face_get_style()));
    if (lbl_style) lv_label_set_text(lbl_style, t);
}


static void on_vol(lv_event_t *e)
{
    int d = (int)(intptr_t)lv_event_get_user_data(e);
    audio_set_volume(audio_get_volume() + d);
    update_vol_style_labels();
    audio_earcon(EARCON_TICK);
}

static void update_toggle_labels(void)
{
    if (lbl_text_btn) lv_label_set_text(lbl_text_btn, s_text_on ? "Text: visas" : "Text: dold");
    if (lbl_rot_btn) lv_label_set_text(lbl_rot_btn, orient_get_auto() ? "Vrid skärmen: på" : "Vrid skärmen: av");
    static const char *robot[] = {"Robotfilter: av", "Robotfilter: lätt", "Robotfilter: stark"};
    if (lbl_robot_btn) lv_label_set_text(lbl_robot_btn, robot[audio_robot_get()]);
    static const char *voices[] = {"Röst: manlig 1", "Röst: manlig 2", "Röst: kvinnlig"};
    if (lbl_voice_btn) lv_label_set_text(lbl_voice_btn, voices[voice_get_choice() % 3]);
    if (lbl_web_btn) lv_label_set_text(lbl_web_btn, voice_get_web_search() ? "Webbsökning: på" : "Webbsökning: av");
    if (lbl_cmp_btn) lv_label_set_text(lbl_cmp_btn, voice_get_compare() ? "Jämför tolkning: på" : "Jämför tolkning: av");
    if (lbl_bri_btn) lv_label_set_text_fmt(lbl_bri_btn, "Ljusstyrka: %d %%", s_bri_max);
    if (lbl_dim_btn) lv_label_set_text_fmt(lbl_dim_btn, "Dämpad: %d %%", s_bri_dim);
    if (lbl_clock_btn) lv_label_set_text(lbl_clock_btn, app_visible(APP_CLOCK) ? "Klocka: visas" : "Klocka: dold");
    if (lbl_oracle_btn) lv_label_set_text(lbl_oracle_btn, app_visible(APP_ORACLE) ? "Orakel: visas" : "Orakel: dold");
    if (lbl_bricks_btn) lv_label_set_text(lbl_bricks_btn, bricks_enabled() ? "Bricks: på" : "Bricks: av");
    if (lbl_start_btn) lv_label_set_text_fmt(lbl_start_btn, "Startapp: %s", APP_NAMES[settings_get_int("app_start", APP_ASSIST) % APP_COUNT]);
}

static void on_text(lv_event_t *e) { set_text_on(!s_text_on); }

static int next_step(const int *steps, int n, int cur)
{
    for (int i = 0; i < n; i++) if (steps[i] > cur) return steps[i];
    return steps[0];
}

static void on_bri(lv_event_t *e)
{
    s_bri_max = next_step(BRI_MAX_STEPS, 4, s_bri_max);
    settings_set_int("bri_max", s_bri_max);
    set_brightness(s_bri_max);
    update_toggle_labels();
}

static void on_dim(lv_event_t *e)
{
    s_bri_dim = next_step(BRI_DIM_STEPS, 4, s_bri_dim);
    settings_set_int("bri_dim", s_bri_dim);
    update_toggle_labels();
}

static void on_voice(lv_event_t *e)
{
    voice_set_choice((voice_get_choice() + 1) % 3);
    update_toggle_labels();
}

static void on_web(lv_event_t *e)
{
    voice_set_web_search(!voice_get_web_search());
    update_toggle_labels();
}

static void on_cmp(lv_event_t *e)
{
    voice_set_compare(!voice_get_compare());
    update_toggle_labels();
}

static void on_robot(lv_event_t *e)
{
    audio_robot_set(audio_robot_get() + 1);
    update_toggle_labels();
}

static void on_rot(lv_event_t *e)
{
    orient_set_auto(!orient_get_auto());
    update_toggle_labels();
}

static void on_reset_restarts(lv_event_t *e)
{
    restart_reset_count();
    ui_set_alert("Räknaren för omstarter är nollställd");
}

static void on_calibrate(lv_event_t *e)
{
    // B-063: calibrate on the face, then go back to the app the owner was in
    int prev = s_app;
    load_app(APP_ASSIST, LV_SCREEN_LOAD_ANIM_NONE);
    s_app = prev;
    s_temp_face = prev != APP_ASSIST;
    orient_calibrate();
}

static void on_clock_toggle(lv_event_t *e)
{
    bool on = !app_visible(APP_CLOCK);
    settings_set_int("app_clock", on);
    if (!on) {
        if (s_app == APP_CLOCK) s_app = APP_ASSIST;
        if (settings_get_int("app_start", APP_ASSIST) == APP_CLOCK) settings_set_int("app_start", APP_ASSIST);
    }
    update_toggle_labels();
}

static void on_oracle_toggle(lv_event_t *e)
{
    bool on = !app_visible(APP_ORACLE);
    settings_set_int("app_oracle", on);
    if (!on) {
        if (s_app == APP_ORACLE) s_app = APP_ASSIST;
        if (settings_get_int("app_start", APP_ASSIST) == APP_ORACLE) settings_set_int("app_start", APP_ASSIST);
    }
    update_toggle_labels();
}

static void on_start_app(lv_event_t *e)
{
    int a = settings_get_int("app_start", APP_ASSIST);
    for (int i = 1; i <= APP_COUNT; i++) {
        int c = (a + i) % APP_COUNT;
        if (app_visible(c)) { settings_set_int("app_start", c); break; }
    }
    update_toggle_labels();
}

static void on_update(lv_event_t *e)
{
    ota_check_now();
}

static void on_beep(lv_event_t *e)
{
    audio_beep(660, 250);
    audio_beep(880, 250); // queued, played after the first
}

void ui_init(void)
{
    lvgl_port_lock(0);
    // Face screen
    scr_face = make_screen();
    face_create(scr_face);
    lv_obj_t *face = lv_obj_get_child(scr_face, 0);
    lv_obj_add_flag(face, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(face, face_touch_cb, LV_EVENT_LONG_PRESSED, NULL);
    lv_obj_add_event_cb(face, face_touch_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(face, face_touch_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_add_event_cb(face, face_touch_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(scr_face, gesture_cb, LV_EVENT_GESTURE, NULL);
    s_text_on = settings_get_int("text_on", 1) != 0;
    s_bri_max = settings_get_int("bri_max", 80);
    if (s_bri_max < 40 || s_bri_max > 100) s_bri_max = 80;
    s_bri_dim = settings_get_int("bri_dim", 15);
    if (s_bri_dim < 5 || s_bri_dim >= s_bri_max) s_bri_dim = 15;
    // The status text sits in a clipping box so long replies can scroll (F-046)
    status_box = lv_obj_create(scr_face);
    lv_obj_remove_style_all(status_box);
    lv_obj_remove_flag(status_box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(status_box, 216, LV_SIZE_CONTENT);
    lv_obj_align(status_box, LV_ALIGN_BOTTOM_MID, 0, -8);
    lv_obj_set_style_bg_color(status_box, lv_color_black(), 0);
    lv_obj_set_style_radius(status_box, 10, 0);
    lv_obj_set_style_pad_all(status_box, CAP_PAD, 0);
    lv_obj_set_style_pad_hor(status_box, 8, 0);
    lv_obj_add_flag(status_box, LV_OBJ_FLAG_HIDDEN);
    status_clip = lv_obj_create(status_box); // clips the scrolling text inside the plate
    lv_obj_remove_style_all(status_clip);
    lv_obj_remove_flag(status_clip, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(status_clip, 200, 0);
    lbl_status = lv_label_create(status_clip);
    lv_obj_set_width(lbl_status, 200);
    lv_obj_set_style_text_align(lbl_status, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(lbl_status, COL_DIM, 0);
    lv_label_set_long_mode(lbl_status, LV_LABEL_LONG_WRAP);
    lv_obj_set_pos(lbl_status, 0, 0);
    lv_label_set_text(lbl_status, ""); // LVGL's default label text is "Text"
    lbl_icons = lv_label_create(scr_face);
    lv_obj_set_style_text_font(lbl_icons, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(lbl_icons, COL_DIM, 0);
    lv_obj_align(lbl_icons, LV_ALIGN_TOP_RIGHT, -10, 8);
    lv_label_set_text(lbl_icons, "");

    // Menu (D-065): a short hub with sections; each section is built when opened
    scr_menu = make_screen();
    lv_obj_t *col = lv_obj_create(scr_menu);
    lv_obj_remove_style_all(col);
    lv_obj_set_size(col, 240, 240);
    lv_obj_set_style_pad_all(col, 12, 0);
    lv_obj_set_style_pad_row(col, 8, 0);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_add_flag(col, LV_OBJ_FLAG_SCROLLABLE);
    s_hub_title = lv_label_create(col);
    lv_obj_set_style_text_font(s_hub_title, &font_sv_22, 0);
    lv_label_set_text(s_hub_title, "Meny");
    for (int k = 0; k < SEC_COUNT; k++) make_button(col, SEC_NAMES[k], on_sec, (void *)(intptr_t)k);
    make_button(col, "Tillbaka", on_back, NULL);

    // Audio test screen (F-005)
    scr_test = make_screen();
    lv_obj_t *tc = lv_obj_create(scr_test);
    lv_obj_remove_style_all(tc);
    lv_obj_set_size(tc, 240, 240);
    lv_obj_set_style_pad_all(tc, 12, 0);
    lv_obj_set_style_pad_row(tc, 10, 0);
    lv_obj_set_flex_flow(tc, LV_FLEX_FLOW_COLUMN);
    lv_obj_t *tt = lv_label_create(tc);
    lv_obj_set_style_text_font(tt, &font_sv_22, 0);
    lv_obj_set_style_text_color(tt, COL_ACCENT, 0);
    lv_label_set_text(tt, "Ljudtest");
    bar_level = lv_bar_create(tc);
    lv_obj_set_size(bar_level, lv_pct(100), 18);
    lv_bar_set_range(bar_level, 0, 100);
    lv_obj_set_style_bg_color(bar_level, COL_ACCENT, LV_PART_INDICATOR);
    lv_obj_t *ti = lv_label_create(tc);
    lv_obj_set_width(ti, lv_pct(100));
    lv_label_set_long_mode(ti, LV_LABEL_LONG_WRAP);
    lv_label_set_text(ti, "Prata: stapeln ska röra sig.\nHåll in BOOT: spela in.\nSläpp: spela upp.");
    make_button(tc, "Testton", on_beep, NULL);
    make_button(tc, "Tillbaka", on_back, NULL);

    int start = settings_get_int("app_start", APP_ASSIST) % APP_COUNT;
    if (!app_visible(start)) start = APP_ASSIST;
    lv_screen_load(scr_face);
    if (start != APP_ASSIST) load_app(start, LV_SCREEN_LOAD_ANIM_NONE);
    lv_timer_create(refresh_cb, 100, NULL);
    touch_guard_install(); // B-061
    lv_display_add_event_cb(lv_display_get_default(), render_evt, LV_EVENT_RENDER_START, NULL); // D-065
    lv_display_add_event_cb(lv_display_get_default(), render_evt, LV_EVENT_RENDER_READY, NULL);
    lvgl_port_unlock();
}

void ui_next_screen(void)
{
    if (!lvgl_port_lock(200)) return;
    lv_display_trigger_activity(NULL);
    lv_obj_t *cur = lv_screen_active();
    picker_close();
    if (s_hub_title) lv_obj_set_style_text_color(s_hub_title, COL_ACCENT, 0);
    if (cur == scr_face || (scr_clock && cur == scr_clock) || (scr_hist && cur == scr_hist) ||
        (scr_oracle && cur == scr_oracle)) { // B-060: PLUS from Orakel opens the menu too
        // Settings from any app (D-035); leaving the clock or "Senaste svar" frees its screen
        bool del = forget_temp_screen(cur);
        s_temp_face = false;
        lv_screen_load_anim(scr_menu, LV_SCREEN_LOAD_ANIM_NONE, 0, 0, del);
    } else {
        if (cur == scr_test) audiotest_stop();
        load_app(s_app, LV_SCREEN_LOAD_ANIM_NONE);
    }
    lvgl_port_unlock();
}

// BOOT pressed: show the face for the voice turn, then return to the app
void ui_show_face(void)
{
    if (!lvgl_port_lock(200)) return;
    picker_close();
    lv_obj_t *cur = lv_screen_active();
    if (cur != scr_face) {
        if (cur == scr_test) audiotest_stop();
        bool del = forget_temp_screen(cur);
        s_temp_face = s_app != APP_ASSIST;
        lv_screen_load_anim(scr_face, LV_SCREEN_LOAD_ANIM_NONE, 0, 0, del);
    }
    lvgl_port_unlock();
}

bool ui_audio_test_active(void) { return scr_test && lv_screen_active() == scr_test; }
void ui_set_mic_level(int level) { s_mic_level = level; }
