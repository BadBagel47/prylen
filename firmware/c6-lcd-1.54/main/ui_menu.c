// The menu: hub, sections, face picker, quick panel and their settings (D-065).
#include "ui_int.h"

lv_obj_t *lbl_batsave_btn; // F-070

static void hub_async(void *arg);
static void on_hub(lv_event_t *e);
static void on_rem(lv_event_t *e);
static void on_pick(lv_event_t *e);
static void sec_open_async(void *arg);
static void on_pick_prev(lv_event_t *e);
static void on_pick_next(lv_event_t *e);
static void picker_done_async(void *arg);
static void on_pick_done(lv_event_t *e);
static void picker_open_async(void *arg);
static void quick_labels(void);
static void on_q_vol(lv_event_t *e);
static void on_q_bri(lv_event_t *e);
static void on_q_text(lv_event_t *e);
static void quick_close_async(void *arg);
static void on_q_done(lv_event_t *e);
static void quick_gesture_cb(lv_event_t *e);
static lv_obj_t *quick_slider(lv_obj_t *col, int min, int max, int val, lv_event_cb_t cb);
static void on_audiotest(lv_event_t *e);
static void update_vol_style_labels(void);
static void on_vol(lv_event_t *e);
static void on_text(lv_event_t *e);
static int next_step(const int *steps, int n, int cur);
static void on_bri(lv_event_t *e);
static void on_dim(lv_event_t *e);
static void on_batsave(lv_event_t *e);
static void on_voice(lv_event_t *e);
static void on_web(lv_event_t *e);
static void on_cmp(lv_event_t *e);
static void on_robot(lv_event_t *e);
static void on_rot(lv_event_t *e);
static void on_reset_restarts(lv_event_t *e);
static void on_calibrate(lv_event_t *e);
static void on_clock_toggle(lv_event_t *e);
static void on_oracle_toggle(lv_event_t *e);
static void on_start_app(lv_event_t *e);
static void on_update(lv_event_t *e);

static const int BRI_DIM_STEPS[] = {5, 10, 15, 25}; // never 0: dimming must not turn the screen off
static const int BRI_MAX_STEPS[] = {40, 60, 80, 100};
static int s_sec, s_rem_armed = -1;
static const char *const APP_NAMES[APP_COUNT] = {"Assistent", "Klocka", "Orakel"};
// Battery lines for the menu (B-043, F-039)
void battery_text(char *buf, size_t n)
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

// ---- D-065: menu sections, quick panel, face picker and app dots ----
const char *const SEC_NAMES[SEC_COUNT] = {"Ljud", "Röst och samtal", "Ansikte och text", "Skärm", "Appar", "Wifi", "Om prylen"};

void dots_show(void)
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

static void hub_async(void *arg)
{
    lv_obj_t *old = lv_screen_active();
    bool del = forget_temp_screen(old);
    if (s_hub_title) lv_obj_set_style_text_color(s_hub_title, COL_ACCENT, 0);
    lv_screen_load_anim(scr_menu, LV_SCREEN_LOAD_ANIM_FADE_IN, 150, 0, del);
}
static void on_hub(lv_event_t *e) { lv_async_call(hub_async, NULL); }
void on_sec(lv_event_t *e) { lv_async_call(sec_open_async, lv_event_get_user_data(e)); }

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
        lbl_batsave_btn = lv_obj_get_child(make_button(col, "", on_batsave, NULL), 0); // F-070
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
void picker_close(void)
{
    if (s_picker) { lv_obj_delete(s_picker); s_picker = s_picker_name = NULL; }
}

void picker_step(int d)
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

void quick_open_async(void *arg)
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

static void on_audiotest(lv_event_t *e)
{
    lv_screen_load(scr_test);
    audiotest_start();
}

void on_back(lv_event_t *e)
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

void update_toggle_labels(void)
{
    if (lbl_text_btn) lv_label_set_text(lbl_text_btn, s_text_on ? "Text: visas" : "Text: dold");
    if (lbl_rot_btn) lv_label_set_text(lbl_rot_btn, orient_get_auto() ? "Vrid skärmen: på" : "Vrid skärmen: av");
    if (lbl_robot_btn) lv_label_set_text(lbl_robot_btn, audio_robot_get() ? "Robotröst: på" : "Robotröst: av"); // F-055
    static const char *voices[] = {"Röst: manlig 1", "Röst: manlig 2", "Röst: kvinnlig"};
    if (lbl_voice_btn) lv_label_set_text(lbl_voice_btn, voices[voice_get_choice() % 3]);
    if (lbl_web_btn) lv_label_set_text(lbl_web_btn, voice_get_web_search() ? "Webbsökning: på" : "Webbsökning: av");
    if (lbl_cmp_btn) lv_label_set_text(lbl_cmp_btn, voice_get_compare() ? "Jämför tolkning: på" : "Jämför tolkning: av");
    if (lbl_bri_btn) lv_label_set_text_fmt(lbl_bri_btn, "Ljusstyrka: %d %%", s_bri_max);
    if (lbl_dim_btn) lv_label_set_text_fmt(lbl_dim_btn, "Dämpad: %d %%", s_bri_dim);
    if (lbl_batsave_btn) lv_label_set_text(lbl_batsave_btn, settings_get_int("bat_save", 1) ? "Spara batteri: på" : "Spara batteri: av");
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

static void on_batsave(lv_event_t *e)
{
    settings_set_int("bat_save", !settings_get_int("bat_save", 1));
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

void on_beep(lv_event_t *e)
{
    audio_beep(660, 250);
    audio_beep(880, 250); // queued, played after the first
}
