// The clock app (D-035).
#include "ui_int.h"

void clock_update(void)
{
    static const char *const WD[] = {"söndag", "måndag", "tisdag", "onsdag", "torsdag", "fredag", "lördag"};
    static const char *const MO[] = {"januari", "februari", "mars", "april", "maj", "juni", "juli",
                                     "augusti", "september", "oktober", "november", "december"};
    if (!scr_clock) return;
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    if (tm.tm_year + 1900 < 2025) {
        lv_label_set_text(lbl_time, "--:--");
        lv_label_set_text(lbl_day, "");
        lv_label_set_text(lbl_date, wifi_get_state() == WIFI_ST_CONNECTED ? "Hämtar tiden…" : "Väntar på wifi…");
        return;
    }
    lv_label_set_text_fmt(lbl_time, "%02d:%02d", tm.tm_hour, tm.tm_min);
    // Day and date on two lines (owner 2026-12-03)
    lv_label_set_text(lbl_day, WD[tm.tm_wday]);
    lv_label_set_text_fmt(lbl_date, "%d %s", tm.tm_mday, MO[tm.tm_mon]);
}

void clock_build(void)
{
    scr_clock = make_screen();
    lv_obj_add_event_cb(scr_clock, gesture_cb, LV_EVENT_GESTURE, NULL);
    lbl_time = lv_label_create(scr_clock);
    lv_obj_set_style_text_font(lbl_time, &font_clock_72, 0);
    lv_obj_set_style_text_color(lbl_time, COL_ACCENT, 0);
    lv_obj_align(lbl_time, LV_ALIGN_CENTER, 0, -34);
    lbl_day = lv_label_create(scr_clock);
    lv_obj_set_style_text_font(lbl_day, &font_sv_22, 0);
    lv_obj_set_style_text_color(lbl_day, COL_DIM, 0);
    lv_obj_align(lbl_day, LV_ALIGN_CENTER, 0, 26);
    lbl_date = lv_label_create(scr_clock);
    lv_obj_set_style_text_font(lbl_date, &font_sv_22, 0);
    lv_obj_align(lbl_date, LV_ALIGN_CENTER, 0, 56);
    lbl_cstatus = lv_label_create(scr_clock);
    lv_obj_set_width(lbl_cstatus, 220);
    lv_obj_set_style_text_align(lbl_cstatus, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(lbl_cstatus, COL_DIM, 0);
    lv_label_set_long_mode(lbl_cstatus, LV_LABEL_LONG_WRAP);
    lv_obj_align(lbl_cstatus, LV_ALIGN_BOTTOM_MID, 0, -12);
    lv_label_set_text(lbl_cstatus, "");
    clock_update();
}
