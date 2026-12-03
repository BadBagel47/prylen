// Screens: face (main), menu (info + actions), audio test. Swedish text.
#include <string.h>
#include <stdio.h>
#include "esp_lvgl_port.h"
#include "esp_timer.h"
#include "bsp_display.h"
#include "lvgl.h"
#include "app.h"

LV_FONT_DECLARE(font_sv_16);
LV_FONT_DECLARE(font_sv_22);

static lv_obj_t *scr_face, *scr_menu, *scr_test;
static lv_obj_t *lbl_status, *lbl_icons, *lbl_info, *bar_level, *lbl_vol, *lbl_style;
static char s_status[160];
static int64_t s_status_until;
static volatile bool s_status_alert;
static bool s_text_on = true;
static lv_obj_t *lbl_text_btn, *lbl_rot_btn, *lbl_robot_btn, *lbl_voice_btn, *lbl_web_btn;
static volatile bool s_status_dirty;
static volatile int s_mic_level;
static int s_brightness = -1;

#define COL_TEXT lv_color_hex(0xD8E2E8)
#define COL_DIM lv_color_hex(0x7A8A94)
#define COL_BTN lv_color_hex(0x1E2A32)
#define COL_ACCENT lv_color_hex(0x35E0FF)

static void set_brightness(int b)
{
    if (b != s_brightness) { s_brightness = b; bsp_display_set_brightness(b); }
}

void ui_activity(void)
{
    if (lvgl_port_lock(100)) { lv_display_trigger_activity(NULL); lvgl_port_unlock(); }
}

static const char *default_status(void)
{
    char tmp[130];
    if (wifi_get_state() == WIFI_ST_NO_CONFIG) return "Ingen wifi – ställ in den på installationssidan";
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

static void refresh_cb(lv_timer_t *t)
{
    static uint32_t last_slow;
    uint32_t now = lv_tick_get();
    bool status_active = s_status_until > esp_timer_get_time();
    if (s_status_dirty || now - last_slow > 1000) {
        s_status_dirty = false;
        const char *t = status_active ? ((s_text_on || s_status_alert) ? s_status : "")
                                      : (s_text_on ? default_status() : "");
        lv_label_set_text(lbl_status, t);
    }
    if (scr_test && lv_screen_active() == scr_test) lv_bar_set_value(bar_level, s_mic_level, LV_ANIM_OFF);
    if (now - last_slow < 1000) return;
    last_slow = now;

    // Icons: wifi + battery
    int bat = power_battery_level();
    const char *bat_sym = bat > 80 ? LV_SYMBOL_BATTERY_FULL : bat > 55 ? LV_SYMBOL_BATTERY_3 :
                          bat > 30 ? LV_SYMBOL_BATTERY_2 : bat > 10 ? LV_SYMBOL_BATTERY_1 : LV_SYMBOL_BATTERY_EMPTY;
    char icons[32];
    snprintf(icons, sizeof(icons), "%s  %s", wifi_get_state() == WIFI_ST_CONNECTED ? LV_SYMBOL_WIFI : "",
             power_on_battery() ? bat_sym : LV_SYMBOL_USB);
    lv_label_set_text(lbl_icons, s_text_on ? icons : ""); // F-024: icons follow the text setting

    if (lv_screen_active() == scr_menu) {
        char ssid[33], ip[16], server[128];
        wifi_get_ssid(ssid, sizeof(ssid));
        wifi_get_ip(ip, sizeof(ip));
        bool has_server = settings_get_str("server_url", server, sizeof(server));
        char info[400];
        snprintf(info, sizeof(info),
                 "Version: %s\nWifi: %s (%s)\nIP: %s\nServer: %s\nBatteri: %s%d %%",
                 app_version(), ssid,
                 wifi_get_state() == WIFI_ST_CONNECTED ? "ansluten" :
                 wifi_get_state() == WIFI_ST_CONNECTING ? "ansluter" : "saknas",
                 ip, has_server ? "inställd" : "saknas",
                 power_on_battery() ? "" : "laddar, ", bat);
        lv_label_set_text(lbl_info, info);
    }

    // Dim and turn off the screen when idle (F-012)
    uint32_t idle = lv_display_get_inactive_time(NULL);
    if (voice_busy() || ui_audio_test_active()) idle = 0;
    if (idle > 180000) { set_brightness(0); face_set_emotion(EMO_SLEEPY); }
    else if (idle > 60000) { set_brightness(15); face_set_emotion(EMO_SLEEPY); }
    else {
        if (s_brightness < 80 && !voice_busy()) face_set_emotion(EMO_NEUTRAL);
        set_brightness(80);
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

static void face_touch_cb(lv_event_t *e)
{
    lv_event_code_t c = lv_event_get_code(e);
    if (c == LV_EVENT_PRESSED) {
        // A press on a dimmed or dark screen only wakes it; the next short tap toggles the text
        s_wake_press = s_brightness >= 0 && s_brightness < 80;
        if (s_wake_press) {
            set_brightness(80);
            if (!voice_busy()) face_set_emotion(EMO_NEUTRAL);
        }
    } else if (c == LV_EVENT_LONG_PRESSED) voice_button(true);
    else if (c == LV_EVENT_RELEASED) voice_button(false);
    else if (c == LV_EVENT_SHORT_CLICKED && !voice_busy() && !s_wake_press) set_text_on(!s_text_on);
}

static void on_audiotest(lv_event_t *e)
{
    lv_screen_load(scr_test);
    audiotest_start();
}

static void on_back(lv_event_t *e)
{
    if (lv_screen_active() == scr_test) audiotest_stop();
    lv_screen_load(scr_face);
}

static void update_vol_style_labels(void)
{
    char t[48];
    snprintf(t, sizeof(t), "Volym: %d", audio_get_volume());
    lv_label_set_text(lbl_vol, t);
    snprintf(t, sizeof(t), "Ansikte: %s", face_style_name(face_get_style()));
    lv_label_set_text(lbl_style, t);
}

static void on_style(lv_event_t *e)
{
    face_set_style(face_get_style() + 1);
    update_vol_style_labels();
}

static void on_vol(lv_event_t *e)
{
    int d = (int)(intptr_t)lv_event_get_user_data(e);
    audio_set_volume(audio_get_volume() + d);
    update_vol_style_labels();
    audio_beep(880, 120);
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
}

static void on_text(lv_event_t *e) { set_text_on(!s_text_on); }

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

static void on_calibrate(lv_event_t *e)
{
    lv_screen_load(scr_face);
    orient_calibrate();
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
    s_text_on = settings_get_int("text_on", 1) != 0;
    lbl_status = lv_label_create(scr_face);
    lv_obj_set_width(lbl_status, 220);
    lv_obj_set_style_text_align(lbl_status, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(lbl_status, COL_DIM, 0);
    lv_label_set_long_mode(lbl_status, LV_LABEL_LONG_WRAP);
    lv_obj_align(lbl_status, LV_ALIGN_BOTTOM_MID, 0, -12);
    lbl_icons = lv_label_create(scr_face);
    lv_obj_set_style_text_font(lbl_icons, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(lbl_icons, COL_DIM, 0);
    lv_obj_align(lbl_icons, LV_ALIGN_TOP_RIGHT, -10, 8);
    lv_label_set_text(lbl_icons, "");

    // Menu screen
    scr_menu = make_screen();
    lv_obj_t *col = lv_obj_create(scr_menu);
    lv_obj_remove_style_all(col);
    lv_obj_set_size(col, 240, 240);
    lv_obj_set_style_pad_all(col, 12, 0);
    lv_obj_set_style_pad_row(col, 8, 0);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_add_flag(col, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *title = lv_label_create(col);
    lv_obj_set_style_text_font(title, &font_sv_22, 0);
    lv_obj_set_style_text_color(title, COL_ACCENT, 0);
    lv_label_set_text(title, "Meny");
    lbl_info = lv_label_create(col);
    lv_obj_set_width(lbl_info, lv_pct(100));
    lv_label_set_long_mode(lbl_info, LV_LABEL_LONG_WRAP);
    lv_label_set_text(lbl_info, "");
    make_button(col, "Ljudtest", on_audiotest, NULL);
    lv_obj_t *b = make_button(col, "", on_style, NULL);
    lbl_style = lv_obj_get_child(b, 0);
    lbl_vol = lv_label_create(col);
    make_button(col, "Volym +", on_vol, (void *)(intptr_t)10);
    make_button(col, "Volym −", on_vol, (void *)(intptr_t)-10);
    lbl_text_btn = lv_obj_get_child(make_button(col, "", on_text, NULL), 0);
    lbl_rot_btn = lv_obj_get_child(make_button(col, "", on_rot, NULL), 0);
    lbl_voice_btn = lv_obj_get_child(make_button(col, "", on_voice, NULL), 0);
    lbl_robot_btn = lv_obj_get_child(make_button(col, "", on_robot, NULL), 0);
    lbl_web_btn = lv_obj_get_child(make_button(col, "", on_web, NULL), 0);
    make_button(col, "Kalibrera vridning", on_calibrate, NULL);
    make_button(col, "Sök uppdatering", on_update, NULL);
    make_button(col, "Tillbaka", on_back, NULL);
    update_vol_style_labels();
    update_toggle_labels();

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

    lv_screen_load(scr_face);
    lv_timer_create(refresh_cb, 100, NULL);
    lvgl_port_unlock();
}

void ui_next_screen(void)
{
    if (!lvgl_port_lock(200)) return;
    lv_display_trigger_activity(NULL);
    lv_obj_t *cur = lv_screen_active();
    if (cur == scr_face) lv_screen_load(scr_menu);
    else {
        if (cur == scr_test) audiotest_stop();
        lv_screen_load(scr_face);
    }
    lvgl_port_unlock();
}

void ui_show_face(void)
{
    if (!lvgl_port_lock(200)) return;
    if (lv_screen_active() != scr_face) {
        if (lv_screen_active() == scr_test) audiotest_stop();
        lv_screen_load(scr_face);
    }
    lvgl_port_unlock();
}

bool ui_audio_test_active(void) { return scr_test && lv_screen_active() == scr_test; }
void ui_set_mic_level(int level) { s_mic_level = level; }
