// Sound faces without eyes (F-056): the device listens and shows its voice as
// light. Six styles: a green oscilloscope with graticule and afterglow, the same
// in X-Y mode, the oscilloscope in the emotion's colour, a line that dissolves
// into dots, a thin waveform line, and a swarm of dots. Original designs (D-016).
//
// face.c calls sound_tick() from its LVGL timer and sound_draw() from its draw
// callback. The mode comes from the face emotion (listening, thinking) and the
// voice state (speaking); the level is the same talk level the eyes use.
#include <math.h>
#include <string.h>
#include "esp_random.h"
#include "lvgl.h"
#include "app.h"
#include "face_sound.h"

#define TAU 6.2831853f
#define CX 120
#define CY 100
// oscilloscope screen: 10 x 9 divisions of 20 px
#define GX0 20
#define GY0 10
#define GDIV 20
#define GCOLS 10
#define GROWS 9
#define NPT 51       // points on a Y-T trace (every 4 px)
#define NXY 64       // points on an X-Y figure
#define NDOT 60      // dissolving line and swarm
#define TRAILS 2     // afterglow: earlier traces drawn fainter

// D-065: the chip has no floating-point unit, so sinf/cosf/expf are slow. The
// faces use a 256-step sine table with linear interpolation and a cheap
// exponential instead; the error is far below one pixel.
static const float SIN_TBL[257] = {
    0.000000f, 0.024541f, 0.049068f, 0.073565f, 0.098017f, 0.122411f, 0.146730f, 0.170962f,
    0.195090f, 0.219101f, 0.242980f, 0.266713f, 0.290285f, 0.313682f, 0.336890f, 0.359895f,
    0.382683f, 0.405241f, 0.427555f, 0.449611f, 0.471397f, 0.492898f, 0.514103f, 0.534998f,
    0.555570f, 0.575808f, 0.595699f, 0.615232f, 0.634393f, 0.653173f, 0.671559f, 0.689541f,
    0.707107f, 0.724247f, 0.740951f, 0.757209f, 0.773010f, 0.788346f, 0.803208f, 0.817585f,
    0.831470f, 0.844854f, 0.857729f, 0.870087f, 0.881921f, 0.893224f, 0.903989f, 0.914210f,
    0.923880f, 0.932993f, 0.941544f, 0.949528f, 0.956940f, 0.963776f, 0.970031f, 0.975702f,
    0.980785f, 0.985278f, 0.989177f, 0.992480f, 0.995185f, 0.997290f, 0.998795f, 0.999699f,
    1.000000f, 0.999699f, 0.998795f, 0.997290f, 0.995185f, 0.992480f, 0.989177f, 0.985278f,
    0.980785f, 0.975702f, 0.970031f, 0.963776f, 0.956940f, 0.949528f, 0.941544f, 0.932993f,
    0.923880f, 0.914210f, 0.903989f, 0.893224f, 0.881921f, 0.870087f, 0.857729f, 0.844854f,
    0.831470f, 0.817585f, 0.803208f, 0.788346f, 0.773010f, 0.757209f, 0.740951f, 0.724247f,
    0.707107f, 0.689541f, 0.671559f, 0.653173f, 0.634393f, 0.615232f, 0.595699f, 0.575808f,
    0.555570f, 0.534998f, 0.514103f, 0.492898f, 0.471397f, 0.449611f, 0.427555f, 0.405241f,
    0.382683f, 0.359895f, 0.336890f, 0.313682f, 0.290285f, 0.266713f, 0.242980f, 0.219101f,
    0.195090f, 0.170962f, 0.146730f, 0.122411f, 0.098017f, 0.073565f, 0.049068f, 0.024541f,
    0.000000f, -0.024541f, -0.049068f, -0.073565f, -0.098017f, -0.122411f, -0.146730f, -0.170962f,
    -0.195090f, -0.219101f, -0.242980f, -0.266713f, -0.290285f, -0.313682f, -0.336890f, -0.359895f,
    -0.382683f, -0.405241f, -0.427555f, -0.449611f, -0.471397f, -0.492898f, -0.514103f, -0.534998f,
    -0.555570f, -0.575808f, -0.595699f, -0.615232f, -0.634393f, -0.653173f, -0.671559f, -0.689541f,
    -0.707107f, -0.724247f, -0.740951f, -0.757209f, -0.773010f, -0.788346f, -0.803208f, -0.817585f,
    -0.831470f, -0.844854f, -0.857729f, -0.870087f, -0.881921f, -0.893224f, -0.903989f, -0.914210f,
    -0.923880f, -0.932993f, -0.941544f, -0.949528f, -0.956940f, -0.963776f, -0.970031f, -0.975702f,
    -0.980785f, -0.985278f, -0.989177f, -0.992480f, -0.995185f, -0.997290f, -0.998795f, -0.999699f,
    -1.000000f, -0.999699f, -0.998795f, -0.997290f, -0.995185f, -0.992480f, -0.989177f, -0.985278f,
    -0.980785f, -0.975702f, -0.970031f, -0.963776f, -0.956940f, -0.949528f, -0.941544f, -0.932993f,
    -0.923880f, -0.914210f, -0.903989f, -0.893224f, -0.881921f, -0.870087f, -0.857729f, -0.844854f,
    -0.831470f, -0.817585f, -0.803208f, -0.788346f, -0.773010f, -0.757209f, -0.740951f, -0.724247f,
    -0.707107f, -0.689541f, -0.671559f, -0.653173f, -0.634393f, -0.615232f, -0.595699f, -0.575808f,
    -0.555570f, -0.534998f, -0.514103f, -0.492898f, -0.471397f, -0.449611f, -0.427555f, -0.405241f,
    -0.382683f, -0.359895f, -0.336890f, -0.313682f, -0.290285f, -0.266713f, -0.242980f, -0.219101f,
    -0.195090f, -0.170962f, -0.146730f, -0.122411f, -0.098017f, -0.073565f, -0.049068f, -0.024541f,
    -0.000000f
};
static inline float fsin(float x)
{
    float t = x * (256.0f / TAU);
    if (t > 1e9f || t < -1e9f) t = fmodf(t, 256.0f);
    int32_t i = (int32_t)t;
    if (t < (float)i) i--; // floor for negative values
    float f = t - (float)i;
    int k = i & 255;
    return SIN_TBL[k] + (SIN_TBL[k + 1] - SIN_TBL[k]) * f;
}
static inline float fcos(float x) { return fsin(x + TAU / 4); }
// e^-x for x >= 0 as 1 / (1 + x/16)^16
static inline float fexpn(float x)
{
    if (x > 40) return 0;
    float y = 1 + x * (1.0f / 16);
    y *= y; y *= y; y *= y; y *= y;
    return 1 / y;
}

typedef struct { int16_t x, y; } pt_t;
typedef struct { float a, r, s; } particle_t;
typedef struct { float y, dx, s1, s2, r, e; } dot_t;

static float s_t;            // seconds, scaled by the emotion's tempo
static float s_lvl;          // 0..1
static int s_mode;
static emotion_t s_emo;
static pt_t s_trace[TRAILS + 1][NXY];
static int s_trace_n;
static particle_t s_swarm[NDOT];
static dot_t s_dots[NDOT];
static bool s_init;

// F-059: particle sphere, points spread evenly over a sphere (Fibonacci lattice)
#define NSPH 200
typedef struct { float x, y, z, th, ph; } sp_t;
typedef struct { int16_t x, y; uint8_t r, a; } spd_t;
static sp_t s_sph[NSPH];
static spd_t s_sphd[NSPH];
static float s_sph_r = 56, s_sph_bob;

static uint32_t emo_color(emotion_t e)
{
    switch (e) {
    case EMO_HAPPY: return 0xFFCF5A;
    case EMO_SAD: return 0x5D86E8;
    case EMO_ANGRY: return 0xFF4A42;
    case EMO_CURIOUS: return 0x5EF2B0;
    case EMO_SURPRISED: return 0xBFF6FF;
    case EMO_SLEEPY: return 0x6B7F95;
    default: return 0x35E0FF;
    }
}

static float emo_speed(emotion_t e)
{
    switch (e) {
    case EMO_HAPPY: return 1.15f;
    case EMO_SAD: return 0.55f;
    case EMO_ANGRY: return 1.5f;
    case EMO_CURIOUS: return 1.1f;
    case EMO_SURPRISED: return 1.6f;
    case EMO_SLEEPY: return 0.35f;
    default: return 1.0f;
    }
}

static float frand(void) { return (float)(esp_random() & 0xFFFF) / 65535.0f; }
static float jit(float a)
{
    float k = s_emo == EMO_ANGRY ? 1.0f : s_emo == EMO_CURIOUS ? 0.3f : s_emo == EMO_SURPRISED ? 0.2f : 0;
    return k ? (frand() - 0.5f) * a * k : 0;
}

// ---- drawing helpers ----
// The screen is drawn in strips; anything outside the strip being drawn is
// skipped here, so each strip only creates the draw tasks it needs.
static lv_area_t s_clip;
static bool visible(int x1, int y1, int x2, int y2)
{
    return x2 >= s_clip.x1 && x1 <= s_clip.x2 && y2 >= s_clip.y1 && y1 <= s_clip.y2;
}

static void rect(lv_layer_t *l, uint32_t c, lv_opa_t opa, int r, int x1, int y1, int x2, int y2)
{
    if (!visible(x1, y1, x2, y2)) return;
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = lv_color_hex(c);
    d.bg_opa = opa;
    d.radius = r;
    lv_area_t a = {x1, y1, x2, y2};
    lv_draw_rect(l, &d, &a);
}

static void dot(lv_layer_t *l, uint32_t c, lv_opa_t opa, int x, int y, int r)
{
    rect(l, c, opa, LV_RADIUS_CIRCLE, x - r, y - r, x + r, y + r);
}

static void polyline(lv_layer_t *l, const pt_t *p, int n, uint32_t c, lv_opa_t opa, int w)
{
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.color = lv_color_hex(c);
    d.opa = opa;
    d.width = w;
    d.round_start = 1;
    d.round_end = 1;
    int m = w / 2 + 2;
    for (int i = 1; i < n; i++) {
        int ya = p[i - 1].y < p[i].y ? p[i - 1].y : p[i].y, yb = p[i - 1].y < p[i].y ? p[i].y : p[i - 1].y;
        int xa = p[i - 1].x < p[i].x ? p[i - 1].x : p[i].x, xb = p[i - 1].x < p[i].x ? p[i].x : p[i - 1].x;
        if (!visible(xa - m, ya - m, xb + m, yb + m)) continue;
        d.p1.x = p[i - 1].x; d.p1.y = p[i - 1].y;
        d.p2.x = p[i].x; d.p2.y = p[i].y;
        lv_draw_line(l, &d);
    }
}

// A soft glow: a few concentric discs, faint outside, bright in the middle
static void glow(lv_layer_t *l, uint32_t c, int x, int y, int r)
{
    if (r < 3) r = 3;
    dot(l, c, LV_OPA_10, x, y, r);
    dot(l, c, LV_OPA_20, x, y, r * 2 / 3);
    dot(l, c, LV_OPA_50, x, y, r / 3);
    dot(l, 0xFFFFFF, LV_OPA_80, x, y, r / 6 + 1);
}

static void graticule(lv_layer_t *l, uint32_t c)
{
    rect(l, 0x07140D, LV_OPA_COVER, 6, GX0 - 4, GY0 - 4, GX0 + GCOLS * GDIV + 4, GY0 + GROWS * GDIV + 4);
    for (int i = 0; i <= GCOLS; i++) rect(l, c, LV_OPA_20, 0, GX0 + i * GDIV, GY0, GX0 + i * GDIV, GY0 + GROWS * GDIV);
    for (int j = 0; j <= GROWS; j++) rect(l, c, LV_OPA_20, 0, GX0, GY0 + j * GDIV, GX0 + GCOLS * GDIV, GY0 + j * GDIV);
    // finer ticks on the centre axes
    for (int k = 0; k <= GCOLS * 4; k++) {
        int x = GX0 + k * GDIV / 4;
        rect(l, c, LV_OPA_40, 0, x, CY - 2, x, CY + 2);
    }
    for (int k = 0; k <= GROWS * 4; k++) {
        int y = GY0 + k * GDIV / 4;
        rect(l, c, LV_OPA_40, 0, CX - 2, y, CX + 2, y);
    }
}

// ---- waveforms ----
// Y-T value in pixels at x for the current mode and emotion
static float yt(float x)
{
    float t = s_t;
    switch (s_mode) {
    case SOUND_IDLE: return (frand() - 0.5f) * 1.2f + fsin(t + x * 0.02f) * 1.2f;
    case SOUND_THINK: {
        float c = GX0 + fmodf(t * 0.45f, 1.0f) * GCOLS * GDIV;
        float d = (x - c) / 7.0f, d2 = (x - c - 9.0f) / 5.0f;
        return -fexpn(d * d) * 26.0f + fexpn(d2 * d2) * 10.0f;
    }
    case SOUND_LISTEN:
        return fsin(x * 0.55f + t * 31.0f) * (3.0f + s_lvl * 22.0f) * (0.5f + 0.5f * fsin(x * 0.05f + t * 4.0f)) +
               (frand() - 0.5f) * s_lvl * 5.0f;
    default: break;
    }
    float A = 8.0f + s_lvl * 72.0f, y;
    switch (s_emo) {
    case EMO_ANGRY: {
        float v = fsin(x * 0.11f + t * 13.0f) * 1.3f + fsin(x * 0.33f - t * 9.0f) * 0.4f;
        y = v > 0.55f ? 0.55f : v < -0.55f ? -0.55f : v;
        break;
    }
    case EMO_SAD: y = fsin(x * 0.045f + t * 3.0f) * 0.7f; break;
    case EMO_CURIOUS: y = fsin(x * (0.03f + x * 0.0006f) + t * 8.0f); break;
    case EMO_SLEEPY: y = fsin(x * 0.04f + t * 1.5f) * 0.5f; break;
    case EMO_SURPRISED: y = fsin(x * 0.08f + t * 10.0f) * 0.6f + (fsin(x * 0.5f) > 0.97f ? 1.2f : 0); break;
    default:
        y = fsin(x * 0.07f + t * 9.0f) * 0.55f + fsin(x * 0.16f - t * 12.0f) * 0.3f +
            (s_emo == EMO_HAPPY ? 0 : fsin(x * 0.29f + t * 5.0f) * 0.15f);
    }
    return y * A * (0.75f + 0.25f * fsin(x * 0.02f + t * 3.0f));
}

static void make_yt(pt_t *p)
{
    for (int i = 0; i < NPT; i++) {
        float x = GX0 + i * (GCOLS * GDIV) / (float)(NPT - 1);
        float y = yt(x) + jit(2);
        if (y > 88) y = 88;
        if (y < -88) y = -88;
        p[i].x = (int16_t)x;
        p[i].y = (int16_t)(CY - y);
    }
}

static void make_xy(pt_t *p)
{
    int a = 1, b = 1;
    if (s_mode == SOUND_SPEAK) {
        switch (s_emo) {
        case EMO_SAD: case EMO_SLEEPY: a = 1; b = 1; break;
        case EMO_ANGRY: a = 5; b = 4; break;
        case EMO_CURIOUS: a = 3; b = 4; break;
        case EMO_SURPRISED: a = 5; b = 3; break;
        default: a = 3; b = 2;
        }
    }
    float A = s_mode == SOUND_SPEAK ? 24 + s_lvl * 62 : s_mode == SOUND_LISTEN ? 30 + s_lvl * 12 :
              s_mode == SOUND_THINK ? 34 : 30 + fsin(s_t) * 2;
    float ph = s_t * (s_mode == SOUND_SPEAK ? 1.2f + s_lvl * 2.5f : s_mode == SOUND_THINK ? 2.4f : 0.5f);
    for (int i = 0; i < NXY; i++) {
        float s = i * TAU / (NXY - 1), rr = A;
        if (s_mode == SOUND_LISTEN) rr += fsin(s * 18 + s_t * 20) * s_lvl * 7;
        float yk = s_mode == SOUND_THINK ? 0.35f : 1.0f;
        if (s_mode == SOUND_IDLE || s_mode == SOUND_LISTEN) { // a calm ring
            p[i].x = (int16_t)(CX + fcos(s) * rr);
            p[i].y = (int16_t)(CY + fsin(s) * rr);
            continue;
        }
        p[i].x = (int16_t)(CX + fsin(a * s + ph) * rr + jit(2));
        p[i].y = (int16_t)(CY + fsin(b * s + (s_mode == SOUND_THINK ? ph * 0.5f : 0)) * rr * yk);
    }
}

// ---- per-style state ----
void sound_tick(int kind, float dt, int mode, int level, emotion_t emo)
{
    if (!s_init) {
        for (int i = 0; i < NDOT; i++) {
            s_swarm[i] = (particle_t){frand() * TAU, 20 + frand() * 80, frand()};
            s_dots[i] = (dot_t){0, 0, frand() * TAU, frand() * TAU, 0.6f + frand() * 0.8f, 0};
        }
        const float ga = 3.14159265f * (3 - sqrtf(5));
        for (int i = 0; i < NSPH; i++) {
            float y = 1 - 2 * (i + 0.5f) / NSPH, rr = sqrtf(1 - y * y), th = ga * i;
            sp_t *p = &s_sph[i];
            p->x = fcos(th) * rr; p->y = y; p->z = fsin(th) * rr;
            p->th = atan2f(p->z, p->x);   // fixed angles for the angry spikes
            p->ph = asinf(y);
        }
        s_init = true;
    }
    s_mode = mode;
    s_emo = emo;
    float target = level / 100.0f;
    s_lvl += (target - s_lvl) * (dt * 18 > 1 ? 1 : dt * 18);
    float sp = emo_speed(emo);
    s_t += dt * sp;

    if (kind == SOUND_SCOPE || kind == SOUND_SCOPE_COLOR || kind == SOUND_SCOPE_XY) {
        // shift the afterglow history and make a new trace
        memmove(s_trace[1], s_trace[0], sizeof(s_trace[0]) * TRAILS);
        if (kind == SOUND_SCOPE_XY) { make_xy(s_trace[0]); s_trace_n = NXY; }
        else { make_yt(s_trace[0]); s_trace_n = NPT; }
    } else if (kind == SOUND_SWARM) {
        for (int i = 0; i < NDOT; i++) {
            particle_t *p = &s_swarm[i];
            float vr = mode == SOUND_LISTEN ? -(30 + s_lvl * 90) * (0.5f + p->s)
                     : mode == SOUND_SPEAK ? (20 + s_lvl * 160) * (0.5f + p->s)
                     : mode == SOUND_THINK ? fsin(s_t * 2 + p->s * 6) * 10 : fsin(s_t * 0.8f + p->s * 9) * 4;
            p->r += vr * dt * sp;
            p->a += dt * (mode == SOUND_THINK ? 1.6f : 0.25f) * sp * (0.5f + p->s);
            if (p->r < 8) p->r = 86 + frand() * 10;
            if (p->r > 96) p->r = 8 + frand() * 8;
        }
    } else if (kind == SOUND_SPHERE) {
        float target = mode == SOUND_SPEAK ? 58 + s_lvl * 34 : mode == SOUND_LISTEN ? 56 + s_lvl * 20 :
                       mode == SOUND_THINK ? 58 : 56 + fsin(s_t * 1.3f) * 3;
        if (emo == EMO_SURPRISED) target += 10;
        if (emo == EMO_SLEEPY) target *= 0.85f;
        float k = dt * (mode == SOUND_SPEAK ? 14 : 6);
        s_sph_r += (target - s_sph_r) * (k > 1 ? 1 : k);
        // turns right to left (owner's choice); angry turns in jerks
        float yaw = -s_t * (mode == SOUND_THINK ? 1.6f : 0.45f);
        if (emo == EMO_ANGRY) yaw += 0.18f * fsin(s_t * 11) * fsin(s_t * 3.7f);
        float tilt = emo == EMO_CURIOUS ? 0.75f + 0.15f * fsin(s_t * 0.7f) : 0.35f;
        s_sph_bob = emo == EMO_HAPPY ? fsin(s_t * 2.2f) * 6 : 0;
        float cy = fcos(yaw), sy = fsin(yaw), ct = fcos(tilt), st = fsin(tilt);
        float band = fsin(s_t * 2.2f);
        for (int i = 0; i < NSPH; i++) {
            const sp_t *p = &s_sph[i];
            float x = p->x, y = p->y, z = p->z, rad = 1;
            if (emo == EMO_ANGRY) {
                float v = fsin(7 * p->th + s_t * 3) * fsin(6 * p->ph - s_t * 2);
                if (v > 0) rad += 0.62f * v * v * v;
                rad += (frand() - 0.5f) * 0.09f;
            }
            if (emo == EMO_SAD) y *= 0.82f;
            if (mode == SOUND_LISTEN) rad += fsin(y * 9 - s_t * 8) * s_lvl * 0.05f;
            float x1 = x * cy + z * sy, z1 = -x * sy + z * cy;
            float y2 = y * ct - z1 * st, z2 = y * st + z1 * ct;
            float depth = (z2 + 1) / 2;   // 0 back .. 1 front
            float a = 0.18f + 0.82f * depth, size = 0.8f + depth * 2.2f;
            if (mode == SOUND_THINK) {
                float q = (y - band) / 0.18f, kb = fexpn(q * q);
                a = a * 0.5f + kb;
                size += kb * 1.2f;
            }
            if (emo == EMO_SLEEPY) a *= 0.6f;
            if (a > 1) a = 1;
            spd_t *d = &s_sphd[i];
            d->x = (int16_t)(CX + x1 * s_sph_r * rad);
            d->y = (int16_t)(CY + s_sph_bob + y2 * s_sph_r * rad);
            d->r = (uint8_t)(size + 0.5f > 4 ? 4 : size + 0.5f); // radius 1..4 px, as in the sketch
            d->a = (uint8_t)(255 * a);
        }
    } else if (kind == SOUND_DISSOLVE) {
        float base = mode == SOUND_SPEAK ? s_lvl : mode == SOUND_LISTEN ? s_lvl * 0.55f : 0;
        float k = dt * 12 > 1 ? 1 : dt * 12;
        for (int i = 0; i < NDOT; i++) {
            dot_t *d = &s_dots[i];
            float x = 20 + i * 200.0f / (NDOT - 1);
            float e = base * (0.45f + 0.55f * fabsf(fsin(i * 0.21f + s_t * 2.2f)));
            if (mode == SOUND_THINK) {
                float c = 20 + fmodf(s_t * 0.35f, 1.0f) * 200, q = (x - c) / 18;
                e = 0.45f * fexpn(q * q);
            }
            if (emo == EMO_ANGRY) e *= 1.3f;
            float ty = fsin(d->s1 + s_t * 7 * d->r) * e * 64 + fsin(d->s2 + s_t * 13) * e * 20;
            float tx = fsin(d->s2 + s_t * 5 * d->r) * e * 10;
            d->y += (ty - d->y) * k;
            d->dx += (tx - d->dx) * k;
            d->e = e;
        }
    }
}

void sound_draw(lv_layer_t *l, int kind)
{
    s_clip = l->_clip_area;
    uint32_t c = kind == SOUND_SCOPE || kind == SOUND_SCOPE_XY ? 0x7DFF9A : emo_color(s_emo);
    if (s_emo == EMO_SLEEPY && kind != SOUND_SCOPE && kind != SOUND_SCOPE_XY) c = 0x6B7F95;

    if (kind == SOUND_SCOPE || kind == SOUND_SCOPE_COLOR || kind == SOUND_SCOPE_XY) {
        graticule(l, c);
        // afterglow: older traces fainter, then the beam with a soft halo
        for (int k = TRAILS; k >= 1; k--) polyline(l, s_trace[k], s_trace_n, c, k == 1 ? LV_OPA_30 : LV_OPA_10, 2);
        polyline(l, s_trace[0], s_trace_n, c, LV_OPA_20, 6);
        polyline(l, s_trace[0], s_trace_n, c, LV_OPA_COVER, 2);
        if (kind != SOUND_SCOPE_XY) {
            pt_t e = s_trace[0][s_trace_n - 1];
            dot(l, 0xFFFFFF, LV_OPA_80, e.x, e.y, 2);
        }
        return;
    }
    if (kind == SOUND_LINE) {
        pt_t p[NPT];
        rect(l, c, LV_OPA_10, 0, 16, CY, 224, CY);
        float amp = s_mode == SOUND_SPEAK ? 8 + s_lvl * 62 : s_mode == SOUND_LISTEN ? 3 + s_lvl * 14 :
                    s_mode == SOUND_THINK ? 2 : 1.5f + fsin(s_t);
        for (int i = 0; i < NPT; i++) {
            float x = 16 + i * 208.0f / (NPT - 1), u = (x - 16) / 208, win = fsin((float)M_PI * u), y;
            if (s_emo == EMO_ANGRY && s_mode == SOUND_SPEAK) {
                float sq = fsin(x * 0.09f + s_t * 7) > 0 ? 0.6f : -0.6f;
                y = sq + (fmodf(x * 0.11f + s_t * 9, 2.0f) - 1) * 0.4f;
            } else {
                y = fsin(x * 0.07f + s_t * 6) * 0.6f + fsin(x * 0.19f - s_t * 9) * 0.3f + fsin(x * 0.031f + s_t * 2) * 0.25f;
            }
            if (s_mode == SOUND_LISTEN) y = fsin(x * 0.35f + s_t * 14) * (0.3f + 0.7f * fabsf(fsin(u * 9 - s_t * 6)));
            p[i].x = (int16_t)x;
            p[i].y = (int16_t)(CY + y * amp * win + jit(3));
        }
        polyline(l, p, NPT, c, LV_OPA_20, 7);
        polyline(l, p, NPT, c, LV_OPA_COVER, 2);
        if (s_mode == SOUND_THINK) {
            float u = (fsin(s_t * 1.8f) + 1) / 2;
            dot(l, c, LV_OPA_COVER, (int)(16 + u * 208), CY, 4);
        }
        return;
    }
    if (kind == SOUND_DISSOLVE) {
        float maxe = 0;
        for (int i = 0; i < NDOT; i++) if (s_dots[i].e > maxe) maxe = s_dots[i].e;
        float la = 1 - maxe * 3.2f;
        if (la > 0.02f) {
            pt_t p[NDOT];
            for (int i = 0; i < NDOT; i++) {
                p[i].x = (int16_t)(20 + i * 200.0f / (NDOT - 1) + s_dots[i].dx);
                p[i].y = (int16_t)(CY + s_dots[i].y);
            }
            polyline(l, p, NDOT, c, (lv_opa_t)(LV_OPA_20 * la), 6);
            polyline(l, p, NDOT, c, (lv_opa_t)(LV_OPA_COVER * la), 2);
        }
        for (int i = 0; i < NDOT; i++) {
            const dot_t *d = &s_dots[i];
            if (la > 0.9f && d->e < 0.01f) continue;
            float a = 0.25f + d->e * 2.6f;
            if (a > 1) a = 1;
            dot(l, c, (lv_opa_t)(255 * a), (int)(20 + i * 200.0f / (NDOT - 1) + d->dx), (int)(CY + d->y), (int)(1 + d->e * 2.5f));
        }
        return;
    }
    if (kind == SOUND_SPHERE) {
        int gr0 = (int)(s_sph_r * 0.55f), gy0 = CY + (int)s_sph_bob;
        lv_opa_t go = s_mode == SOUND_SPEAK ? (lv_opa_t)(25 + s_lvl * 40) : 18;
        dot(l, c, go, CX, gy0, gr0);
        dot(l, c, go, CX, gy0, gr0 / 2);
        for (int i = 0; i < NSPH; i++) {
            const spd_t *d = &s_sphd[i];
            dot(l, c, d->a, d->x, d->y, d->r ? d->r : 1);
        }
        return;
    }
    if (kind == SOUND_SWARM) {
        for (int i = 0; i < NDOT; i++) {
            const particle_t *p = &s_swarm[i];
            int x = (int)(CX + fcos(p->a) * p->r + jit(3)), y = (int)(CY + fsin(p->a) * p->r + jit(3));
            float a = s_mode == SOUND_IDLE ? 0.5f : 0.9f * (1 - p->r / 110);
            dot(l, c, (lv_opa_t)(255 * a), x, y, p->s > 0.6f ? 2 : 1);
        }
        glow(l, c, CX, CY, s_mode == SOUND_SPEAK ? (int)(14 + s_lvl * 22) : 12);
    }
}
