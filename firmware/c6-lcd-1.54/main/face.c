// Animated face: an original two-eye design drawn with simple shapes.
// Three styles to choose from (D-016). Emotion targets are set from any task;
// an LVGL timer animates towards them, so no locking is needed by callers.
#include <string.h>
#include <math.h>
#include "esp_random.h"
#include "lvgl.h"
#include "app.h"
#include "face_sound.h"

typedef struct { float w, h, lid_in, lid_out, bottom, dx, dy; } eye_t;
typedef struct { eye_t e[2]; } face_t;

typedef struct {
    const char *name;
    uint32_t color;
    int w, h, radius, gap;
    bool visor;
    bool evil;   // F-026: permanent inner frown and slit pupils
    bool pixel;  // F-027: hand-drawn pixel sprites
    int sound;   // F-056: a sound face without eyes (SOUND_*), 0 for eyes
} style_t;

static const style_t STYLES[] = {
    {"Glöd", 0x35E0FF, 56, 76, LV_RADIUS_CIRCLE, 48, false, false, false, 0},
    {"Bärnsten", 0xFFB020, 66, 60, 16, 50, false, false, false, 0},
    {"Visir", 0x7CFF6B, 44, 44, LV_RADIUS_CIRCLE, 42, true, false, false, 0},
    {"Retro", 0xFF4FD8, 60, 80, LV_RADIUS_CIRCLE, 50, false, false, true, 0},
    {"Ond", 0xFF2D2D, 64, 46, 8, 50, false, true, false, 0},
    // F-056: sound faces without eyes
    {"Oscilloskop", 0x7DFF9A, 0, 0, 0, 0, false, false, false, SOUND_SCOPE},
    {"Oscilloskop XY", 0x7DFF9A, 0, 0, 0, 0, false, false, false, SOUND_SCOPE_XY},
    {"Oscilloskop färg", 0x35E0FF, 0, 0, 0, 0, false, false, false, SOUND_SCOPE_COLOR},
    {"Upplösning", 0x35E0FF, 0, 0, 0, 0, false, false, false, SOUND_DISSOLVE},
    {"Linje", 0x35E0FF, 0, 0, 0, 0, false, false, false, SOUND_LINE},
    {"Svärm", 0x35E0FF, 0, 0, 0, 0, false, false, false, SOUND_SWARM},
    {"Partikelklot", 0x35E0FF, 0, 0, 0, 0, false, false, false, SOUND_SPHERE}, // F-059
};

// Retro sprites, 7x8 cells of 10 px, for the LEFT eye (inner side = right).
// The right eye is mirrored. Movement is in whole cells so shapes never deform.
#define PX 10
static const char *const SPR_NEUTRAL[8] = {".......", ".#####.", "#######", "#######", "#######", "#######", ".#####.", "......."};
static const char *const SPR_BIG[8]     = {"..###..", ".#####.", "#######", "#######", "#######", "#######", ".#####.", "..###.."};
static const char *const SPR_HAPPY[8]   = {".......", "..###..", ".#####.", "###.###", "##...##", "#.....#", ".......", "......."};
static const char *const SPR_SAD[8]     = {".......", "....##.", "..#####", ".######", "#######", "#######", ".#####.", "......."};
static const char *const SPR_ANGRY[8]   = {".......", ".##....", "#####..", "######.", "#######", "#######", ".#####.", "......."};
static const char *const SPR_HALF[8]    = {".......", ".......", ".......", "#######", "#######", "#######", ".#####.", "......."};
static const char *const SPR_SLEEPY[8]  = {".......", ".......", ".......", ".......", ".......", "#######", ".#####.", "......."};
static const char *const SPR_CLOSED[8]  = {".......", ".......", ".......", ".......", ".......", "#######", ".......", "......."};
#define NSTYLES (int)(sizeof(STYLES) / sizeof(STYLES[0]))
#define CY 100

static lv_obj_t *s_obj;
static face_t s_cur, s_target, s_drawn;
static volatile emotion_t s_emotion = EMO_NEUTRAL;
static volatile bool s_searching; // F-033: looking around while Wi-Fi connects
static volatile int s_talk_target;
static float s_talk;
static float s_blink = 1.0f;
static int s_style;
static uint32_t s_next_blink, s_blink_start, s_next_gaze;
static float s_gx, s_gy;

static const eye_t E0 = {1, 1, 0, 0, 0, 0, 0};

static void make_target(emotion_t em, face_t *f)
{
    f->e[0] = E0;
    f->e[1] = E0;
    for (int i = 0; i < 2; i++) {
        eye_t *e = &f->e[i];
        switch (em) {
        case EMO_HAPPY: e->bottom = 0.5f; e->h = 0.95f; break;
        case EMO_SAD: e->lid_out = 0.38f; e->lid_in = 0.02f; e->dy = 6; e->h = 0.9f; break;
        case EMO_ANGRY: e->lid_in = 0.45f; e->lid_out = 0.02f; e->h = 0.95f; break;
        case EMO_SURPRISED: e->w = 1.1f; e->h = 1.2f; e->dy = -4; break;
        case EMO_CURIOUS:
            if (i == 0) { e->lid_in = e->lid_out = 0.3f; e->h = 0.92f; }
            else { e->w = 1.08f; e->h = 1.12f; }
            e->dx = 6; e->dy = -4; break;
        case EMO_THINKING: e->lid_in = e->lid_out = 0.22f; e->dy = -4; e->h = 0.95f; break; // gaze circles (D-065)
        case EMO_SLEEPY: e->lid_in = e->lid_out = 0.62f; e->dy = 4; break;
        case EMO_LISTENING: e->w = 1.1f; e->h = 1.12f; break; // wide open, with the level meter below (D-065)
        default: break;
        }
    }
}

static float lerp(float a, float b, float t) { return a + (b - a) * t; }

// D-065: a damped spring, so movements end with a small overshoot instead of
// creeping to a stop. Called once per 33 ms tick; k = stiffness, d = damping.
static void spring(float *x, float *v, float target, float k, float d)
{
    *v = *v * d + (target - *x) * k;
    *x += *v;
}
static face_t s_vel; // spring velocities for the eye shapes
static float s_gvx, s_gvy;

static void draw_rect(lv_layer_t *layer, lv_color_t c, lv_opa_t opa, int radius,
                      int x1, int y1, int x2, int y2)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = c;
    d.bg_opa = opa;
    d.radius = radius;
    lv_area_t a = {x1, y1, x2, y2};
    lv_draw_rect(layer, &d, &a);
}

static lv_color_t s_lid_color; // background behind the eyes: black, or the visor (B-025)

static void draw_tri(lv_layer_t *layer, int ax, int ay, int bx, int by, int cx, int cy)
{
    lv_draw_triangle_dsc_t d;
    lv_draw_triangle_dsc_init(&d);
    d.color = s_lid_color;
    d.opa = LV_OPA_COVER;
    d.p[0].x = ax; d.p[0].y = ay;
    d.p[1].x = bx; d.p[1].y = by;
    d.p[2].x = cx; d.p[2].y = cy;
    lv_draw_triangle(layer, &d);
}

static void draw_eye(lv_layer_t *layer, const style_t *st, const eye_t *e_in, int side)
{
    eye_t ev = *e_in, *e = &ev;
    if (st->evil) {
        e->lid_in += 0.5f;
        if (e->lid_in > 0.9f) e->lid_in = 0.9f;
    }
    int cx = 120 + (side ? st->gap : -st->gap) + (int)(e->dx + s_gx);
    int cy = CY + (int)(e->dy + s_gy);
    float talk = s_talk / 100.0f;
    int w = (int)(st->w * e->w);
    int h = (int)(st->h * e->h * s_blink * (1.0f - 0.12f * talk));
    if (h < 4) h = 4;
    int x1 = cx - w / 2, x2 = x1 + w, y1 = cy - h / 2, y2 = y1 + h;
    lv_color_t col = lv_color_hex(st->color);
    int r = st->radius;
    // Glow
    draw_rect(layer, col, (lv_opa_t)(28 + 40 * talk), r == LV_RADIUS_CIRCLE ? r : r + 10, x1 - 10, y1 - 10, x2 + 10, y2 + 10);
    draw_rect(layer, col, (lv_opa_t)(60 + 40 * talk), r == LV_RADIUS_CIRCLE ? r : r + 5, x1 - 5, y1 - 5, x2 + 5, y2 + 5);
    draw_rect(layer, col, LV_OPA_COVER, r, x1, y1, x2, y2);
    if (st->evil) {
        // Slit pupil, slightly towards the nose
        int px = cx + (side ? -6 : 6), ph = (int)(h * 0.78f);
        if (ph < 4) ph = 4;
        draw_rect(layer, lv_color_black(), LV_OPA_COVER, 3, px - 3, cy - ph / 2 + 4, px + 3, cy + ph / 2 + 4);
    }
    // Upper lid: a quad in the background colour, slanted between inner and
    // outer corner. On the visor it stays inside the visor (B-025).
    const int g = st->visor ? 4 : 12, gy = st->visor ? 8 : 12;
    if (e->lid_in > 0.01f || e->lid_out > 0.01f) {
        float l_left = side ? e->lid_in : e->lid_out;   // left edge of this eye
        float l_right = side ? e->lid_out : e->lid_in;
        int yl = y1 + (int)(l_left * h), yr = y1 + (int)(l_right * h);
        // A rectangle down to the higher corner, overlapping one triangle for
        // the slope: no seam along a shared diagonal (B-028)
        int ytop = yl < yr ? yl : yr;
        draw_rect(layer, s_lid_color, LV_OPA_COVER, 0, x1 - g, y1 - gy, x2 + g, ytop + 2);
        if (yl != yr) draw_tri(layer, x1 - g, ytop, x2 + g, ytop, yl > yr ? x1 - g : x2 + g, yl > yr ? yl : yr);
    }
    // Lower lid (happy): an oval in the background colour pushing up from
    // below, ending just under the glow so it never leaves the visor
    if (e->bottom > 0.01f) {
        int ow = (int)(w * 1.6f);
        int top = y2 - (int)(e->bottom * h);
        int bottom = y2 + (st->visor ? 8 : 12);
        draw_rect(layer, s_lid_color, LV_OPA_COVER, LV_RADIUS_CIRCLE,
                  cx - ow / 2, top, cx + ow / 2, bottom + (bottom - top) / 2);
    }
}

static const char *const *pick_sprite(int side)
{
    if (s_blink < 0.45f) return SPR_CLOSED;
    if (s_blink < 0.85f) return SPR_HALF;
    switch (s_emotion) {
    case EMO_HAPPY: return SPR_HAPPY;
    case EMO_SAD: return SPR_SAD;
    case EMO_ANGRY: return SPR_ANGRY;
    case EMO_SURPRISED: case EMO_LISTENING: return SPR_BIG;
    case EMO_SLEEPY: return SPR_SLEEPY;
    case EMO_THINKING: return SPR_HALF;
    case EMO_CURIOUS: return side ? SPR_BIG : SPR_HALF;
    default: return SPR_NEUTRAL;
    }
}

static void draw_pixel_face(lv_layer_t *layer, const style_t *st)
{
    lv_color_t col = lv_color_hex(st->color);
    int bx, by;
    if (s_emotion == EMO_THINKING) { bx = -1; by = -1; }
    else {
        bx = (int)lroundf(s_gx / 8.0f);
        if (bx < -1) bx = -1;
        if (bx > 1) bx = 1;
        by = (s_emotion == EMO_SAD || s_emotion == EMO_SLEEPY) ? 0 : (int)lroundf(s_gy / 5.0f);
        if (by < -1) by = -1;
        if (by > 0) by = 0;
    }
    lv_opa_t glow = (lv_opa_t)(40 + 56 * s_talk / 100.0f);
    for (int side = 0; side < 2; side++) {
        const char *const *sp = pick_sprite(side);
        int col0 = (side ? 14 : 3) + bx, row0 = 6 + by;
        for (int pass = 0; pass < 2; pass++) {
            for (int r = 0; r < 8; r++) {
                for (int c = 0; c < 7; c++) {
                    char ch = side ? sp[r][6 - c] : sp[r][c];
                    if (ch != '#') continue;
                    int x = (col0 + c) * PX, y = (row0 + r) * PX;
                    if (pass == 0) draw_rect(layer, col, glow, 0, x - 2, y - 2, x + PX + 1, y + PX + 1);
                    else draw_rect(layer, col, LV_OPA_COVER, 0, x + 1, y + 1, x + PX - 2, y + PX - 2);
                }
            }
        }
    }
    // Scanlines over the eye band for the old-screen look
    for (int y = CY - 50; y < CY + 50; y += 2)
        draw_rect(layer, lv_color_black(), LV_OPA_30, 0, 0, y, 239, y);
}

static void draw_cb(lv_event_t *ev)
{
    lv_layer_t *layer = lv_event_get_layer(ev);
    const style_t *st = &STYLES[s_style];
    if (st->sound) { sound_draw(layer, st->sound); return; }
    s_lid_color = st->visor ? lv_color_hex(0x0E2A26) : lv_color_black();
    if (st->visor) {
        draw_rect(layer, s_lid_color, LV_OPA_COVER, 46, 20, CY - 50, 220, CY + 50);
    }
    if (st->pixel) draw_pixel_face(layer, st);
    else {
        draw_eye(layer, st, &s_cur.e[0], 0);
        draw_eye(layer, st, &s_cur.e[1], 1);
    }
    lv_color_t col = lv_color_hex(st->color);
    if (s_emotion == EMO_LISTENING) {
        // D-065: a level meter under the eyes shows that the microphone is on
        int lvl = (int)s_talk;
        for (int i = 0; i < 9; i++) {
            int d = i < 4 ? 4 - i : i - 4;                 // centre bars react most
            int h = 4 + (lvl * (14 - d * 2)) / 60;
            if (h > 18) h = 18;
            int x = 120 - 4 * 14 + i * 14 - 3;
            draw_rect(layer, col, d * 15 < lvl ? LV_OPA_COVER : LV_OPA_40, 3, x, CY + 74 - h, x + 6, CY + 74 + h);
        }
    } else if (s_emotion == EMO_THINKING) {
        // D-065: three dots that light up in turn while the eyes circle
        uint32_t ph = (lv_tick_get() / 260) % 3;
        for (int i = 0; i < 3; i++)
            draw_rect(layer, col, (uint32_t)i == ph ? LV_OPA_COVER : LV_OPA_30, LV_RADIUS_CIRCLE,
                      120 - 22 + i * 22 - 5, CY + 61, 120 - 22 + i * 22 + 5, CY + 71);
    }
    s_drawn = s_cur;
}

static bool differs(const face_t *a, const face_t *b)
{
    const float *pa = (const float *)a, *pb = (const float *)b;
    for (size_t i = 0; i < sizeof(face_t) / sizeof(float); i++)
        if (fabsf(pa[i] - pb[i]) > 0.003f) return true;
    return false;
}

// F-056: sound faces animate on their own clock, about 20 frames a second
#define SOUND_FRAME_MS 50
static void sound_face_tick(const style_t *st, uint32_t now)
{
    static uint32_t last;
    if (now - last < SOUND_FRAME_MS) return;
    float dt = last ? (now - last) / 1000.0f : 0.05f;
    if (dt > 0.2f) dt = 0.2f;
    last = now;
    int mode = s_emotion == EMO_LISTENING ? SOUND_LISTEN : s_emotion == EMO_THINKING ? SOUND_THINK
             : voice_speak_progress() >= 0 ? SOUND_SPEAK : SOUND_IDLE;
    sound_tick(st->sound, dt, mode, s_talk_target, s_emotion);
    lv_area_t a = {0, 2, 239, 199};
    lv_obj_invalidate_area(s_obj, &a);
}

static void tick_cb(lv_timer_t *t)
{
    uint32_t now = lv_tick_get();
    if (ui_screen_dark()) { lv_timer_set_period(t, 500); return; } // D-065, F-070: rest while the screen is off
    lv_timer_set_period(t, 33);
    if (STYLES[s_style].sound) { sound_face_tick(&STYLES[s_style], now); return; }
    make_target(s_emotion, &s_target);
    float *c = (float *)&s_cur, *tg = (float *)&s_target, *v = (float *)&s_vel;
    for (size_t i = 0; i < sizeof(face_t) / sizeof(float); i++) spring(&c[i], &v[i], tg[i], 0.10f, 0.62f);

    // Blink every 2.5–6 s (not when sleepy); now and then a double blink (D-065)
    float old_blink = s_blink;
    if (now >= s_next_blink && s_emotion != EMO_SLEEPY) {
        bool second = now - s_blink_start < 600; // this is the second of a pair
        s_blink_start = now;
        s_next_blink = !second && esp_random() % 6 == 0 ? now + 280 : now + 2500 + esp_random() % 3500;
    }
    uint32_t bt = now - s_blink_start;
    if (bt < 180) s_blink = bt < 90 ? 1.0f - bt / 100.0f : 0.1f + (bt - 90) / 100.0f;
    else s_blink = 1.0f;

    // Gaze wander when calm
    float ogx = s_gx, ogy = s_gy;
    static float tgx, tgy;
    if (s_searching && (s_emotion == EMO_NEUTRAL || s_emotion == EMO_SLEEPY)) {
        // Slow side-to-side search while Wi-Fi connects (F-033)
        if (now >= s_next_gaze) {
            tgx = tgx > 0 ? -12 : 12;
            tgy = -3;
            s_next_gaze = now + 1300;
        }
    } else if (s_emotion == EMO_THINKING) {
        // D-065: a slow circling gaze instead of a frozen stare while thinking
        float a = now * 0.0025f;
        tgx = cosf(a) * 9;
        tgy = -4 + sinf(a) * 5;
    } else if (now >= s_next_gaze) {
        bool calm = s_emotion == EMO_NEUTRAL || s_emotion == EMO_LISTENING || s_emotion == EMO_HAPPY;
        tgx = calm ? (float)((int)(esp_random() % 21) - 10) : 0;
        tgy = calm ? (float)((int)(esp_random() % 11) - 5) : 0;
        if (esp_random() % 3 == 0) tgx = tgy = 0;
        s_next_gaze = now + 1800 + esp_random() % 3500;
    }
    // D-065: tiny eye movements while the gaze rests, like a living eye
    static float mx, my;
    static uint32_t next_micro;
    bool resting = s_emotion == EMO_NEUTRAL || s_emotion == EMO_LISTENING || s_emotion == EMO_HAPPY ||
                   s_emotion == EMO_CURIOUS;
    if (now >= next_micro) {
        mx = resting ? (float)((int)(esp_random() % 5) - 2) * 0.8f : 0;
        my = resting ? (float)((int)(esp_random() % 3) - 1) * 0.8f : 0;
        next_micro = now + 450 + esp_random() % 1100;
    }
    // A quick saccade with a slight overshoot; the thinking circle is followed smoothly
    bool smooth = s_emotion == EMO_THINKING || s_searching;
    spring(&s_gx, &s_gvx, tgx + mx, smooth ? 0.06f : 0.12f, smooth ? 0.70f : 0.60f);
    spring(&s_gy, &s_gvy, tgy + my, smooth ? 0.06f : 0.12f, smooth ? 0.70f : 0.60f);

    float old_talk = s_talk;
    s_talk = lerp(s_talk, (float)s_talk_target, 0.5f);

    bool animating = s_emotion == EMO_THINKING || s_emotion == EMO_LISTENING;
    if (animating || differs(&s_cur, &s_drawn) || fabsf(old_blink - s_blink) > 0.001f ||
        fabsf(ogx - s_gx) > 0.05f || fabsf(ogy - s_gy) > 0.05f || fabsf(old_talk - s_talk) > 0.5f) {
        lv_area_t a = {0, CY - 70, 239, CY + 96}; // includes the meter and dots under the eyes
        lv_obj_invalidate_area(s_obj, &a);
    }
}

void face_create(void *parent)
{
    s_style = settings_get_int("face_style", 0);
    if (s_style < 0 || s_style >= NSTYLES) s_style = 0;
    s_obj = lv_obj_create((lv_obj_t *)parent);
    lv_obj_remove_style_all(s_obj);
    lv_obj_set_size(s_obj, 240, 240);
    lv_obj_set_style_bg_color(s_obj, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_obj, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s_obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_obj, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(s_obj, draw_cb, LV_EVENT_DRAW_MAIN_END, NULL);
    make_target(EMO_NEUTRAL, &s_cur);
    s_next_blink = lv_tick_get() + 1500;
    lv_timer_create(tick_cb, 33, NULL);
}

void face_set_emotion(emotion_t e) { if (e < EMO_COUNT) s_emotion = e; }
void face_set_talk_level(int level) { s_talk_target = level; }
void face_set_searching(bool on) { s_searching = on; }
int face_get_style(void) { return s_style; }
int face_style_count(void) { return NSTYLES; }
uint32_t face_style_color(int style) { return STYLES[((style % NSTYLES) + NSTYLES) % NSTYLES].color; } // D-065 accent
const char *face_style_name(int style) { return STYLES[style % NSTYLES].name; }

void face_set_style(int style)
{
    s_style = ((style % NSTYLES) + NSTYLES) % NSTYLES;
    settings_set_int("face_style", s_style);
    if (s_obj) lv_obj_invalidate(s_obj);
}

emotion_t face_emotion_from_name(const char *n)
{
    static const char *names[EMO_COUNT] = {"neutral", "happy", "sad", "angry", "surprised",
                                           "curious", "thinking", "sleepy", "listening"};
    for (int i = 0; i < EMO_COUNT; i++)
        if (n && !strcmp(n, names[i])) return (emotion_t)i;
    return EMO_NEUTRAL;
}
