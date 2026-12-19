// "Senaste svar": the conversation memory (F-046).
#include "ui_int.h"

static void hist_close(void);
static void on_hist_back(lv_event_t *e);
static void hist_gesture_cb(lv_event_t *e);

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

void hist_open(void)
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
