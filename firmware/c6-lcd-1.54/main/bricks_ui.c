// Bricks screens (F-014), drawn with simple shapes and text in one draw callback.
// 1 Player (owner's layout A): Hold, the next three pieces, score, level and lines.
// 2 Players (layout C): mode, a row per player with name, score and a bar for the
// stack height, then a result screen. Colours are Prylen's own, not Bricks'.
#include <stdio.h>
#include <string.h>
#include "lvgl.h"
#include "app.h"

LV_FONT_DECLARE(font_sv_16);
LV_FONT_DECLARE(font_sv_22);
LV_FONT_DECLARE(font_clock_72);

#define COL_BG 0x000000
#define COL_BOX 0x141B22
#define COL_TXT 0xD8E2E8
#define COL_DIM 0x7A8A94
#define COL_ACC 0x35E0FF

static bricks_state_t s_view;
static lv_obj_t *s_obj;

static uint32_t piece_color(char p)
{
    switch (p) {
    case 'I': return 0x35E0FF;
    case 'O': return 0xFFD23F;
    case 'T': return 0xB06CFF;
    case 'S': return 0x5EE07A;
    case 'Z': return 0xFF5A5A;
    case 'J': return 0x4F7BFF;
    case 'L': return 0xFF9F40;
    default: return COL_DIM;
    }
}

// Cells of each piece in a 4 x 2 grid
static int piece_cells(char p, int xy[4][2], int *w, int *h)
{
    static const struct { char p; int w, h; int c[4][2]; } P[] = {
        {'I', 4, 1, {{0, 0}, {1, 0}, {2, 0}, {3, 0}}},
        {'O', 2, 2, {{0, 0}, {1, 0}, {0, 1}, {1, 1}}},
        {'T', 3, 2, {{0, 0}, {1, 0}, {2, 0}, {1, 1}}},
        {'S', 3, 2, {{1, 0}, {2, 0}, {0, 1}, {1, 1}}},
        {'Z', 3, 2, {{0, 0}, {1, 0}, {1, 1}, {2, 1}}},
        {'J', 3, 2, {{0, 0}, {0, 1}, {1, 1}, {2, 1}}},
        {'L', 3, 2, {{2, 0}, {0, 1}, {1, 1}, {2, 1}}},
    };
    for (size_t i = 0; i < sizeof(P) / sizeof(P[0]); i++)
        if (P[i].p == p) { memcpy(xy, P[i].c, sizeof(P[i].c)); *w = P[i].w; *h = P[i].h; return 4; }
    return 0;
}

static void rect(lv_layer_t *l, uint32_t c, lv_opa_t opa, int r, int x1, int y1, int x2, int y2)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = lv_color_hex(c);
    d.bg_opa = opa;
    d.radius = r;
    lv_area_t a = {x1, y1, x2, y2};
    lv_draw_rect(l, &d, &a);
}

static void text(lv_layer_t *l, const char *s, const lv_font_t *f, uint32_t c, lv_text_align_t al, int x1, int y1, int x2)
{
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.text = s;
    d.font = f;
    d.color = lv_color_hex(c);
    d.align = al;
    lv_area_t a = {x1, y1, x2, y1 + lv_font_get_line_height(f)};
    lv_draw_label(l, &d, &a);
}

static void box_piece(lv_layer_t *l, char p, int x1, int y1, int x2, int y2, int maxcell)
{
    rect(l, COL_BOX, LV_OPA_COVER, 10, x1, y1, x2, y2);
    int c[4][2], w, h;
    if (!p || !piece_cells(p, c, &w, &h)) return;
    int bw = x2 - x1 - 12, bh = y2 - y1 - 12, cell = bw / w < bh / h ? bw / w : bh / h;
    if (cell > maxcell) cell = maxcell;
    int ox = x1 + (x2 - x1 - cell * w) / 2, oy = y1 + (y2 - y1 - cell * h) / 2;
    for (int i = 0; i < 4; i++) {
        int x = ox + c[i][0] * cell, y = oy + c[i][1] * cell;
        rect(l, piece_color(p), LV_OPA_COVER, 3, x + 1, y + 1, x + cell - 2, y + cell - 2);
    }
}

static const char *status_word(bricks_status_t s)
{
    return s == BRICKS_COUNTDOWN ? "Startar…" : s == BRICKS_PAUSED ? "Paus" : NULL;
}

static void draw_solo(lv_layer_t *l, const bricks_state_t *v)
{
    char buf[48];
    text(l, "Håll", &font_sv_16, COL_DIM, LV_TEXT_ALIGN_LEFT, 14, 6, 104);
    text(l, "Nästa", &font_sv_16, COL_DIM, LV_TEXT_ALIGN_LEFT, 118, 6, 228);
    box_piece(l, v->hold, 12, 28, 104, 96, 18);
    box_piece(l, v->next[0], 116, 28, 228, 96, 20);
    box_piece(l, v->next[1], 116, 102, 170, 142, 10);
    box_piece(l, v->next[2], 174, 102, 228, 142, 10);
    snprintf(buf, sizeof(buf), "Nivå %d", v->level);
    text(l, buf, &font_sv_16, COL_TXT, LV_TEXT_ALIGN_LEFT, 14, 104, 110);
    snprintf(buf, sizeof(buf), "Rader %d", v->lines);
    text(l, buf, &font_sv_16, COL_TXT, LV_TEXT_ALIGN_LEFT, 14, 124, 110);
    const char *sw = status_word(v->status);
    if (v->status == BRICKS_OVER || v->status == BRICKS_LEFT) sw = "Slut";
    snprintf(buf, sizeof(buf), "%d", v->score);
    if (strlen(buf) <= 5) text(l, buf, &font_clock_72, COL_ACC, LV_TEXT_ALIGN_CENTER, 0, 150, 239);
    else text(l, buf, &font_sv_22, COL_ACC, LV_TEXT_ALIGN_CENTER, 0, 176, 239);
    text(l, sw ? sw : "Poäng", &font_sv_16, sw ? COL_TXT : COL_DIM, LV_TEXT_ALIGN_CENTER, 0, 222 - 4, 239);
}

static void draw_match(lv_layer_t *l, const bricks_state_t *v)
{
    char buf[64];
    int n = v->nplayers ? v->nplayers : 1;
    if (v->status == BRICKS_OVER && v->winner >= -1) {
        // result screen
        if (v->winner == -1) snprintf(buf, sizeof(buf), "Oavgjort");
        else if (v->winner >= 0 && v->winner < v->nplayers)
            snprintf(buf, sizeof(buf), "%s vann!", v->players[v->winner].me ? "Du" : v->players[v->winner].name);
        else snprintf(buf, sizeof(buf), "Slut");
        text(l, buf, &font_sv_22, COL_ACC, LV_TEXT_ALIGN_CENTER, 0, 40, 239);
        for (int i = 0; i < v->nplayers; i++) {
            const bricks_player_t *p = &v->players[i];
            snprintf(buf, sizeof(buf), "%s%s  %d", p->name, p->me ? " (du)" : "", p->score);
            text(l, buf, &font_sv_16, i == v->winner ? COL_TXT : COL_DIM, LV_TEXT_ALIGN_CENTER, 0, 100 + i * 26, 239);
        }
        return;
    }
    const char *sw = status_word(v->status);
    snprintf(buf, sizeof(buf), "%s%s%s", v->duel ? "Poängduell" : "Strid", sw ? " · " : "", sw ? sw : "");
    text(l, buf, &font_sv_16, COL_DIM, LV_TEXT_ALIGN_CENTER, 0, 6, 239);
    int top = 32, rowh = (236 - top) / n;
    for (int i = 0; i < n && i < v->nplayers; i++) {
        const bricks_player_t *p = &v->players[i];
        int y = top + i * rowh;
        uint32_t tc = p->out ? COL_DIM : COL_TXT;
        snprintf(buf, sizeof(buf), "%s%s", p->name, p->out ? " (ute)" : "");
        text(l, buf, &font_sv_16, p->me ? COL_ACC : tc, LV_TEXT_ALIGN_LEFT, 12, y, 150);
        snprintf(buf, sizeof(buf), "%d", p->score);
        text(l, buf, &font_sv_22, tc, LV_TEXT_ALIGN_RIGHT, 120, y - 3, 228);
        // stack height 0..20 as a bar: green, amber, red as it gets close to the top
        int h = p->height < 0 ? 0 : p->height > 20 ? 20 : p->height;
        uint32_t bc = h < 10 ? 0x5EE07A : h < 16 ? 0xFFB020 : 0xFF4A42;
        int by = y + (rowh > 60 ? 34 : 26);
        rect(l, COL_BOX, LV_OPA_COVER, 5, 12, by, 228, by + 12);
        if (h) rect(l, p->out ? COL_DIM : bc, LV_OPA_COVER, 5, 12, by, 12 + 216 * h / 20, by + 12);
    }
}

static void draw_cb(lv_event_t *e)
{
    lv_layer_t *l = lv_event_get_layer(e);
    if (s_view.match) draw_match(l, &s_view);
    else draw_solo(l, &s_view);
}

void *bricks_view_create(void *scr)
{
    s_obj = lv_obj_create((lv_obj_t *)scr);
    lv_obj_remove_style_all(s_obj);
    lv_obj_set_size(s_obj, 240, 240);
    lv_obj_set_style_bg_color(s_obj, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_bg_opa(s_obj, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s_obj, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_obj, draw_cb, LV_EVENT_DRAW_MAIN_END, NULL);
    return s_obj;
}

void bricks_view_update(const bricks_state_t *v)
{
    s_view = *v;
    if (s_obj) lv_obj_invalidate(s_obj);
}

void bricks_view_forget(void) { s_obj = NULL; }
