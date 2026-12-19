// Common look: screens, buttons, labels and section columns (D-065 point 14).
#include "ui_int.h"

lv_obj_t *wrap_label(lv_obj_t *parent, const char *text, lv_color_t color)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_width(l, lv_pct(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(l, color, 0);
    lv_label_set_text(l, text);
    return l;
}

lv_obj_t *sec_column(lv_obj_t *scr, const char *title)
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

lv_obj_t *sec_label(lv_obj_t *col, const char *text, lv_color_t c)
{
    lv_obj_t *l = lv_label_create(col);
    lv_obj_set_width(l, lv_pct(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(l, c, 0);
    lv_label_set_text(l, text);
    return l;
}

lv_obj_t *make_screen(void)
{
    lv_obj_t *s = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(s, lv_color_black(), 0);
    lv_obj_set_style_text_color(s, COL_TEXT, 0);
    lv_obj_set_style_text_font(s, &font_sv_16, 0);
    return s;
}

lv_obj_t *make_button(lv_obj_t *parent, const char *text, lv_event_cb_t cb, void *arg)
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
