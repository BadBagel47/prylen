// Bricks on Prylen: the pairing screen and the game screen taking over (F-014).
#include "ui_int.h"

static void bpair_open_async(void *arg);
static bool bricks_can_take_over(void);

static bool s_bpair_shown;
static uint32_t s_bricks_seen, s_bricks_end_at;
// ---- F-014: Bricks on Prylen ----
// Pairing: a QR code with the Bricks link; the token is made and registered first.
void bpair_update(void)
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

void on_bpair_open(lv_event_t *e) { lv_async_call(bpair_open_async, NULL); }

void on_bricks_toggle(lv_event_t *e)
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

void bricks_ui_tick(uint32_t now)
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
        // B-067: a running game on the screen keeps it awake (and wakes it); a paused or ended
        // game does not, so the screen dims after the usual time from the last running summary
        if (scr_bricks && lv_screen_active() == scr_bricks && fresh &&
            (st.status == BRICKS_COUNTDOWN || st.status == BRICKS_PLAYING))
            lv_display_trigger_activity(NULL);
    }
    if (scr_bricks && lv_screen_active() == scr_bricks && !voice_busy()) {
        uint32_t wait = st.status == BRICKS_LEFT ? 5000 : 20000;
        if ((!active && now - s_bricks_end_at > wait) || (active && age > 60000)) load_app(s_app, LV_SCREEN_LOAD_ANIM_FADE_IN);
    }
}
