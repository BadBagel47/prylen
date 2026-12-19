// The introduction shown the first time (D-065).
#include "ui_int.h"

static void intro_anim_x(void *o, int32_t v);
static void intro_anim_y(void *o, int32_t v);
static void intro_anim_ring(void *o, int32_t v);
static void intro_art_build(int step);
static void intro_show(int step);
static void intro_next(lv_event_t *e);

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

void intro_open_async(void *arg)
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
void on_intro_open(lv_event_t *e) { lv_async_call(intro_open_async, NULL); }
