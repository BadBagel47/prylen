// Screens: apps (Assistent = face, Klocka), menu (info + actions), audio test.
// Swipe left/right switches apps (D-035); PLUS opens the menu from any app.
#include "ui_int.h"

static void fade_cb(lv_timer_t *t);
static const char *default_status(void);
static void switch_app(int dir);
static void reminder_tick(uint32_t now);
static void render_evt(lv_event_t *e);
static void fps_update(uint32_t elapsed_ms);
static void wifi_feedback(uint32_t now);
static void refresh_cb(lv_timer_t *t);
static void touch_read_guard(lv_indev_t *indev, lv_indev_data_t *data);
static void touch_guard_install(void);
static void face_touch_cb(lv_event_t *e);


// ---- apps (D-035) ----
int s_app = APP_ASSIST;
lv_obj_t *scr_clock, *lbl_time, *lbl_day, *lbl_date, *lbl_cstatus;
bool s_temp_face;          // face shown for a voice turn from another app
static uint32_t s_temp_face_idle; // when the voice turn ended
static bool s_gestured;           // this press became a swipe
lv_obj_t *lbl_clock_btn, *lbl_start_btn, *lbl_bri_btn, *lbl_dim_btn, *lbl_oracle_btn;
// F-057: the oracle app
lv_obj_t *scr_oracle, *oracle_orb, *oracle_inner, *oracle_lbl, *oracle_hint;

lv_obj_t *scr_face, *scr_menu, *scr_test;
lv_obj_t *status_box, *status_clip, *scr_hist;
// D-065: menu sections, quick panel, face picker and app dots
lv_obj_t *scr_sec, *scr_quick, *s_picker, *s_picker_name, *s_dots, *s_hub_title, *q_vol_lbl, *q_bri_lbl, *q_text_lbl;
uint32_t s_dots_until, s_rem_armed_at;
// F-014: Bricks screen and the pairing screen
lv_obj_t *scr_bricks, *scr_bpair, *bpair_qr, *bpair_lbl, *lbl_bricks_btn;
lv_obj_t *scr_intro, *intro_title, *intro_body, *intro_foot, *intro_art, *intro_dots[4];
// F-048: Wi-Fi setup from a phone, and the saved networks
lv_obj_t *scr_setup, *scr_nets, *setup_qr, *lbl_setup_text, *nets_col;
int s_nets_n, s_nets_armed = -1;
uint32_t s_nets_armed_at;
static int s_status_h; // full height of the status text (F-046)
lv_obj_t *lbl_status, *lbl_icons, *lbl_info, *bar_level, *lbl_vol, *lbl_style;
static char s_status[1024]; // room for a whole reply (up to 500 characters, UTF-8) - B-047
static int64_t s_status_until;
static volatile bool s_status_alert;
bool s_text_on = true;
lv_obj_t *lbl_text_btn, *lbl_rot_btn, *lbl_robot_btn, *lbl_voice_btn, *lbl_web_btn, *lbl_cmp_btn;
static volatile bool s_status_dirty;
static volatile int s_mic_level;
static int s_brightness = -1;
// F-045: brightness when active and when dimmed, chosen in the menu
int s_bri_max = 80, s_bri_dim = 15;

// D-065: the backlight fades to its target instead of jumping: quickly up, slowly down.
// s_brightness is the target that the rest of the code reasons about.
static float s_bri_shown = -1;
static lv_timer_t *s_fade_timer;

// F-070: while the screen is dark the panel sleeps, nothing is drawn and the UI ticks slowly
static bool s_panel_asleep;
static lv_timer_t *s_refresh_timer;
static void panel_rest(bool rest)
{
    if (rest == s_panel_asleep) return;
    s_panel_asleep = rest;
    if (rest) {
        lv_display_enable_invalidation(lv_display_get_default(), false);
        display_panel_sleep(true);
        if (s_refresh_timer) lv_timer_set_period(s_refresh_timer, 500);
    } else {
        display_panel_sleep(false);
        lv_display_enable_invalidation(lv_display_get_default(), true);
        lv_obj_invalidate(lv_screen_active()); // the picture may have changed meanwhile
        if (s_refresh_timer) lv_timer_set_period(s_refresh_timer, 100);
    }
}

static void fade_cb(lv_timer_t *t)
{
    float target = s_brightness, d = target - s_bri_shown;
    if (fabsf(d) < 0.6f) {
        s_bri_shown = target;
        lv_timer_pause(t);
        if (target == 0) { bsp_display_set_brightness(0); panel_rest(true); return; }
    } else {
        s_bri_shown += d > 0 ? (d * 0.45f > 2 ? d * 0.45f : 2) : (d * 0.1f < -0.6f ? d * 0.1f : -0.6f);
        if ((d > 0 && s_bri_shown > target) || (d < 0 && s_bri_shown < target)) s_bri_shown = target;
    }
    bsp_display_set_brightness((int)(s_bri_shown + 0.5f));
}

void set_brightness(int b)
{
    if (b == s_brightness) return;
    s_brightness = b;
    if (b > 0) panel_rest(false); // wake the panel before the light comes up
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

bool app_visible(int a)
{
    if (a == APP_CLOCK) return settings_get_int("app_clock", 1) != 0;
    if (a == APP_ORACLE) return settings_get_int("app_oracle", 1) != 0; // F-057
    return true;
}

// The clock and "Senaste svar" screens are built when shown and deleted when
// left, so their memory is freed. Returns true if cur is such a screen.
bool forget_temp_screen(lv_obj_t *cur)
{
    if (scr_clock && cur == scr_clock) { scr_clock = NULL; return true; }
    if (scr_hist && cur == scr_hist) { scr_hist = NULL; return true; }
    if (scr_oracle && cur == scr_oracle) { scr_oracle = oracle_orb = oracle_inner = oracle_lbl = oracle_hint = NULL; orient_set_shake(false); return true; }
    if (scr_bricks && cur == scr_bricks) { scr_bricks = NULL; bricks_view_forget(); return true; }
    if (scr_sec && cur == scr_sec) {
        scr_sec = NULL;
        lbl_info = lbl_style = lbl_vol = lbl_text_btn = lbl_rot_btn = lbl_voice_btn = lbl_robot_btn = NULL;
        lbl_web_btn = lbl_cmp_btn = lbl_bri_btn = lbl_dim_btn = lbl_clock_btn = lbl_oracle_btn = NULL;
        lbl_batsave_btn = NULL;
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
void load_app(int a, lv_screen_load_anim_t anim)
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

void gesture_cb(lv_event_t *e)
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
        char play_text[140]; // B-069: how the last reply played
        voice_play_stats_text(play_text, sizeof(play_text));
        char bricks_text[90]; // F-014: where the game feed stops, if it does
        bricks_status_text(bricks_text, sizeof(bricks_text));
        char fps_text[80]; // D-065: measured while the face was last shown
        if (s_fps) snprintf(fps_text, sizeof(fps_text), "Ansiktet: %u bilder/s, %u ms per bild", (unsigned)s_fps, (unsigned)s_frame_ms);
        else snprintf(fps_text, sizeof(fps_text), "Ansiktet: bildfrekvensen mäts när ansiktet visas");
        static char info[1250];
        snprintf(info, sizeof(info),
                 "Version: %s\nWifi: %s (%s), %d sparade\nIP: %s\nServer: %s\n%s\n%s\n"
                 "Minne: %u kB ledigt, största bit %u kB\n%s\n%s\n%s\nSenaste omstart: %s\nOväntade omstarter: %d%s%s",
                 app_version(), ssid,
                 wifi_get_state() == WIFI_ST_CONNECTED ? "ansluten" :
                 wifi_get_state() == WIFI_ST_CONNECTING ? "letar" : "saknas",
                 nn, ip, has_server ? "inställd" : "saknas",
                 batt, quota,
                 (unsigned)(esp_get_free_heap_size() / 1024),
                 (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024),
                 fps_text, play_text, bricks_text, restart_text, restart_unexpected_count(),
                 restart_unexpected_info()[0] ? "\nSenaste oväntade: " : "", restart_unexpected_info());
        lv_label_set_text(lbl_info, info);
    }

    // Dim and turn off the screen when idle (F-012)
    uint32_t idle = lv_display_get_inactive_time(NULL);
    if (voice_busy() || ui_audio_test_active() || setup_active()) idle = 0;
    // F-042: the clock stays dimmed instead of going dark while on the charger
    bool clock_stays = s_app == APP_CLOCK && scr_clock && lv_screen_active() == scr_clock && !power_on_battery();
    // F-070: on battery with "Spara batteri" on, dim after 30 s and go dark after 90 s
    bool save = power_on_battery() && settings_get_int("bat_save", 1);
    uint32_t off_ms = save ? 90000 : 180000, dim_ms = save ? 30000 : 60000;
    if (idle > off_ms && !clock_stays) { set_brightness(0); face_set_emotion(EMO_SLEEPY); }
    else if (idle > dim_ms) { set_brightness(s_bri_dim); face_set_emotion(EMO_SLEEPY); }
    else {
        if (s_brightness < s_bri_max && !voice_busy()) face_set_emotion(EMO_NEUTRAL);
        set_brightness(s_bri_max);
    }
}

void set_text_on(bool on)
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
    s_refresh_timer = lv_timer_create(refresh_cb, 100, NULL);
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
