// Shared state, style and helpers for the screen files (D-065 point 14).
// ui.c is the core (status text, brightness, apps, gestures, refresh); each screen has its own file.
#pragma once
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

enum { APP_ASSIST, APP_CLOCK, APP_ORACLE, APP_COUNT };
#define CAP_LINE 20        // line height of the Swedish 16 px font
#define STATUS_MAX_H (3 * CAP_LINE) // D-065: a caption of three lines; longer replies scroll line by line
#define CAP_PAD 6
#define COL_ALERT lv_color_hex(0xFFB347)
#define COL_TEXT lv_color_hex(0xD8E2E8)
#define COL_DIM lv_color_hex(0x7A8A94)
#define COL_BTN lv_color_hex(0x1E2A32)
#define COL_ACCENT lv_color_hex(face_style_color(face_get_style())) // D-065: accent follows the face
enum { SEC_SOUND, SEC_VOICE, SEC_FACE, SEC_SCREEN, SEC_APPS, SEC_WIFI, SEC_ABOUT, SEC_COUNT };
#define ORACLE_N clips_oracle_count() // the answers live in clips.c, recorded in advance
#define ORACLE_STIR_MS 900

// ---- state shared between the screen files ----
extern int s_app;
extern lv_obj_t *scr_clock, *lbl_time, *lbl_day, *lbl_date, *lbl_cstatus;
extern bool s_temp_face;
extern lv_obj_t *lbl_batsave_btn;
extern lv_obj_t *lbl_clock_btn, *lbl_start_btn, *lbl_bri_btn, *lbl_dim_btn, *lbl_oracle_btn;
extern lv_obj_t *scr_oracle, *oracle_orb, *oracle_inner, *oracle_lbl, *oracle_hint;
extern lv_obj_t *scr_face, *scr_menu, *scr_test;
extern lv_obj_t *status_box, *status_clip, *scr_hist;
extern lv_obj_t *scr_sec, *scr_quick, *s_picker, *s_picker_name, *s_dots, *s_hub_title, *q_vol_lbl, *q_bri_lbl, *q_text_lbl;
extern uint32_t s_dots_until, s_rem_armed_at;
extern lv_obj_t *scr_bricks, *scr_bpair, *bpair_qr, *bpair_lbl, *lbl_bricks_btn;
extern lv_obj_t *scr_intro, *intro_title, *intro_body, *intro_foot, *intro_art, *intro_dots[4];
extern lv_obj_t *scr_setup, *scr_nets, *setup_qr, *lbl_setup_text, *nets_col;
extern int s_nets_n, s_nets_armed;
extern uint32_t s_nets_armed_at;
extern lv_obj_t *lbl_status, *lbl_icons, *lbl_info, *bar_level, *lbl_vol, *lbl_style;
extern bool s_text_on;
extern lv_obj_t *lbl_text_btn, *lbl_rot_btn, *lbl_robot_btn, *lbl_voice_btn, *lbl_web_btn, *lbl_cmp_btn;
extern int s_bri_max, s_bri_dim;
extern const char *const SEC_NAMES[SEC_COUNT];

// ---- functions shared between the screen files ----
void set_brightness(int b);
bool app_visible(int a);
bool forget_temp_screen(lv_obj_t *cur);
void load_app(int a, lv_screen_load_anim_t anim);
void gesture_cb(lv_event_t *e);
void set_text_on(bool on);
void bpair_update(void);
void on_bpair_open(lv_event_t *e);
void on_bricks_toggle(lv_event_t *e);
void bricks_ui_tick(uint32_t now);
void clock_update(void);
void clock_build(void);
void hist_open(void);
void intro_open_async(void *arg);
void on_intro_open(lv_event_t *e);
void battery_text(char *buf, size_t n);
void dots_show(void);
void on_sec(lv_event_t *e);
void picker_close(void);
void picker_step(int d);
void quick_open_async(void *arg);
void on_back(lv_event_t *e);
void update_toggle_labels(void);
void on_beep(lv_event_t *e);
void oracle_build(void);
void oracle_update(uint32_t now);
lv_obj_t *wrap_label(lv_obj_t *parent, const char *text, lv_color_t color);
lv_obj_t *sec_column(lv_obj_t *scr, const char *title);
lv_obj_t *sec_label(lv_obj_t *col, const char *text, lv_color_t c);
lv_obj_t *make_screen(void);
lv_obj_t *make_button(lv_obj_t *parent, const char *text, lv_event_cb_t cb, void *arg);
void setup_update(void);
void setup_open(void);
void on_setup_open(lv_event_t *e);
void on_nets_back(lv_event_t *e);
void nets_build(void);
void on_nets_open(lv_event_t *e);
