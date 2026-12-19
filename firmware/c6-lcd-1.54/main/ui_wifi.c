// Wi-Fi setup from a phone and the saved networks (F-048).
#include "ui_int.h"

static void setup_close(void);
static void back_async(void *arg);
static void setup_close_async(void *arg);
static void on_setup_cancel(lv_event_t *e);
static void setup_open_async(void *arg);
static void nets_rebuild_async(void *arg);
static void on_net(lv_event_t *e);
static void nets_open(void);

static char s_nets[5][33];
static int s_setup_stage = -1;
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

void setup_update(void)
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

void setup_open(void)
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
void on_setup_open(lv_event_t *e) { lv_async_call(setup_open_async, NULL); }

// ---- Saved networks (F-048): tap twice to remove one ----
void on_nets_back(lv_event_t *e) { lv_async_call(back_async, NULL); }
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

void nets_build(void)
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

void on_nets_open(lv_event_t *e) { nets_open(); }
