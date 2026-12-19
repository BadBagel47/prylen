// The oracle app (F-057).
#include "ui_int.h"

static uint32_t s_oracle_t0;
static int s_oracle_state, s_oracle_last = -1, s_oracle_seen;
// ---- Oracle (F-057): think of a yes/no question and shake the device ----
// Original design: a dark orb whose answer rises out of the haze. Own answers.

void oracle_build(void)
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
void oracle_update(uint32_t now)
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
