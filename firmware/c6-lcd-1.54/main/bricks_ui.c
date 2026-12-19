// Bricks screens (F-014), drawn with simple shapes and text in one draw callback.
// 1 Player (owner's layout A): Hold, the next three pieces, score, level and lines.
// 2 Players (layout C): mode, a row per player with name, score and a bar for the
// stack height, then a result screen. Piece and player colours come from the game when
// it sends them (F-068), else Prylen's own.
#include <stdio.h>
#include <string.h>
#include "lvgl.h"
#include "lvgl_private.h" // lv_text_get_width, to shorten long names
#include "app.h"

LV_FONT_DECLARE(font_sv_16);
LV_FONT_DECLARE(font_sv_22);
LV_FONT_DECLARE(font_clock_72);
LV_FONT_DECLARE(font_score_44); // F-068: digits and a thin space, for six and seven digit scores

#define COL_BG 0x000000
#define COL_BOX 0x141B22
#define COL_TXT 0xD8E2E8
#define COL_DIM 0x7A8A94
#define COL_ACC 0x35E0FF

static bricks_state_t s_view;
static lv_obj_t *s_obj;

static uint32_t own_color(char p)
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

// F-068: the game's colours when it sent them
static int piece_index(char p)
{
    const char *k = p ? strchr("IOTSZJL", p) : NULL;
    return k ? (int)(k - "IOTSZJL") : -1;
}

static uint32_t piece_fill(const bricks_state_t *v, char p)
{
    int i = piece_index(p);
    return v->colors && i >= 0 ? v->fill[i] : own_color(p);
}

static bool piece_ring(const bricks_state_t *v, char p, uint32_t *ring)
{
    int i = piece_index(p);
    if (!v->colors || i < 0 || !(v->ring_mask & (1 << i))) return false;
    *ring = v->ring[i];
    return true;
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

static void cell_rect(lv_layer_t *l, uint32_t fill, const uint32_t *ring, int cell, int x1, int y1, int x2, int y2)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = lv_color_hex(fill);
    d.bg_opa = LV_OPA_COVER;
    d.radius = 3;
    if (ring) { // a light piece with a coloured outline, as the game draws it
        d.border_color = lv_color_hex(*ring);
        d.border_width = cell >= 14 ? 2 : 1;
        d.border_opa = LV_OPA_COVER;
    }
    lv_area_t a = {x1, y1, x2, y2};
    lv_draw_rect(l, &d, &a);
}

static void box_piece(lv_layer_t *l, const bricks_state_t *v, char p, int x1, int y1, int x2, int y2, int maxcell)
{
    rect(l, COL_BOX, LV_OPA_COVER, 10, x1, y1, x2, y2);
    int c[4][2], w, h;
    if (!p || !piece_cells(p, c, &w, &h)) return;
    int bw = x2 - x1 - 12, bh = y2 - y1 - 12, cell = bw / w < bh / h ? bw / w : bh / h;
    if (cell > maxcell) cell = maxcell;
    int ox = x1 + (x2 - x1 - cell * w) / 2, oy = y1 + (y2 - y1 - cell * h) / 2;
    for (int i = 0; i < 4; i++) {
        int x = ox + c[i][0] * cell, y = oy + c[i][1] * cell;
        uint32_t ring;
        bool has_ring = piece_ring(v, p, &ring);
        cell_rect(l, piece_fill(v, p), has_ring ? &ring : NULL, cell, x + 1, y + 1, x + cell - 2, y + cell - 2);
    }
}

// F-068: digits in groups of three with a separator, like the game ("12 480")
static void group_digits(char *out, size_t n, int score, const char *sep)
{
    char d[16];
    int len = snprintf(d, sizeof(d), "%d", score < 0 ? 0 : score), o = 0;
    for (int i = 0; i < len && o < (int)n - 4; i++) {
        if (i && (len - i) % 3 == 0) o += snprintf(out + o, n - o, "%s", sep);
        out[o++] = d[i];
    }
    out[o] = 0;
}

static int text_width(const char *s, const lv_font_t *f)
{
    lv_text_attributes_t a;
    lv_text_attributes_init(&a);
    return lv_text_get_width(s, strlen(s), f, &a);
}

// Shorten a name with "…" until it fits in w pixels
static void fit_name(char *s, const lv_font_t *f, int w)
{
    if (text_width(s, f) <= w) return;
    size_t n = strlen(s);
    while (n > 1) {
        do n--; while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80); // whole UTF-8 characters
        char t[64];
        snprintf(t, sizeof(t), "%.*s…", (int)n, s);
        if (text_width(t, f) <= w) { strcpy(s, t); return; }
    }
}

static const char *status_word(bricks_status_t s)
{
    return s == BRICKS_COUNTDOWN ? "Startar…" : s == BRICKS_PAUSED ? "Paus" : NULL;
}

static void draw_solo(lv_layer_t *l, const bricks_state_t *v)
{
    char buf[48];
    // F-068: the piece boxes are a little lower in height, so the score gets air above it
    text(l, "Håll", &font_sv_16, COL_DIM, LV_TEXT_ALIGN_LEFT, 14, 4, 104);
    text(l, "Nästa", &font_sv_16, COL_DIM, LV_TEXT_ALIGN_LEFT, 118, 4, 228);
    box_piece(l, v, v->hold, 12, 26, 104, 86, 18);
    box_piece(l, v, v->next[0], 116, 26, 228, 86, 20);
    box_piece(l, v, v->next[1], 116, 92, 170, 126, 9);
    box_piece(l, v, v->next[2], 174, 92, 228, 126, 9);
    snprintf(buf, sizeof(buf), "Nivå %d", v->level);
    text(l, buf, &font_sv_16, COL_TXT, LV_TEXT_ALIGN_LEFT, 14, 90, 110);
    snprintf(buf, sizeof(buf), "Rader %d", v->lines);
    text(l, buf, &font_sv_16, COL_TXT, LV_TEXT_ALIGN_LEFT, 14, 108, 110);
    const char *sw = status_word(v->status);
    if (v->status == BRICKS_OVER || v->status == BRICKS_LEFT) sw = "Slut";
    // up to four digits large, five to seven a size smaller with thin spaces, more as text
    snprintf(buf, sizeof(buf), "%d", v->score);
    size_t digits = strlen(buf);
    if (digits <= 4) text(l, buf, &font_clock_72, COL_ACC, LV_TEXT_ALIGN_CENTER, 0, 148, 239);
    else if (digits <= 7) {
        group_digits(buf, sizeof(buf), v->score, "\xE2\x80\x89");
        text(l, buf, &font_score_44, COL_ACC, LV_TEXT_ALIGN_CENTER, 0, 166, 239);
    } else {
        group_digits(buf, sizeof(buf), v->score, " ");
        text(l, buf, &font_sv_22, COL_ACC, LV_TEXT_ALIGN_CENTER, 0, 176, 239);
    }
    text(l, sw ? sw : "Poäng", &font_sv_16, sw ? COL_TXT : COL_DIM, LV_TEXT_ALIGN_CENTER, 0, 218, 239);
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
            char sc[24];
            group_digits(sc, sizeof(sc), p->score, " ");
            snprintf(buf, sizeof(buf), "%s%s  %s", p->name, p->me ? " (du)" : "", sc);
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
        // F-068: the score is drawn first and the name gets the room that is left
        char sc[24];
        group_digits(sc, sizeof(sc), p->score, " ");
        int scw = text_width(sc, &font_sv_22);
        text(l, sc, &font_sv_22, tc, LV_TEXT_ALIGN_RIGHT, 228 - scw - 4, y - 3, 228);
        int nx = 12;
        if (p->has_color) { // the player's colour from the game lobby
            rect(l, p->color, p->out ? LV_OPA_40 : LV_OPA_COVER, 3, 12, y + 3, 22, y + 15);
            nx = 28;
        }
        snprintf(buf, sizeof(buf), "%s%s", p->name, p->out ? " (ute)" : "");
        fit_name(buf, &font_sv_16, 228 - scw - 10 - nx);
        text(l, buf, &font_sv_16, p->me ? COL_ACC : tc, LV_TEXT_ALIGN_LEFT, nx, y, 228 - scw - 10);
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
