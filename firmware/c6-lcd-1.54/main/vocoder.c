// Robot voice (F-055, the owner's choice C in the voice lab): a channel vocoder.
// The voice is split into 20 bands between 110 and 6500 Hz; the loudness of each
// band shapes the same band of a buzzing 110 Hz sawtooth, so the words are spoken
// by a flat, machine-like tone. Integer arithmetic only: the chip has no FPU.
// Plain C without ESP-IDF, so it can be tried on a computer as well.
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "vocoder.h"

#define BANDS 20
#define FS 16000
#define LO_HZ 110.0
#define HI_HZ 6500.0
#define CARRIER_HZ 110
#define NOISE_Q15 1966   // 6 % noise on the carrier, like the lab recipe
#define ENV_K 1626       // Q16: two one-pole smoothers at 64 Hz, about a 45 Hz second-order lowpass
#define GAIN_Q12 19000   // output level: close to the lab recipe's loudness (measured on the lab sentence)

typedef struct { int32_t b0, a1, a2; } coef_t;      // Q28; b1 = 0, b2 = -b0 (band-pass)
typedef struct { int32_t y1, y2; } hist_t;           // Q23 samples

static coef_t s_c[BANDS];
static hist_t s_mod[BANDS], s_car[BANDS];
static int32_t s_env1[BANDS], s_env2[BANDS];         // Q15 levels
static int32_t s_mx1, s_mx2, s_cx1, s_cx2;           // input histories (shared by all bands)
static uint32_t s_phase, s_noise = 22222;
static bool s_ready;

static void init_coefs(void)
{
    double r = pow(HI_HZ / LO_HZ, 1.0 / BANDS);
    for (int i = 0; i < BANDS; i++) {
        double lo = LO_HZ * pow(r, i), hi = lo * r, fc = sqrt(lo * hi);
        double q = fc / (hi - lo), w = 2 * M_PI * fc / FS, alpha = sin(w) / (2 * q), a0 = 1 + alpha;
        s_c[i].b0 = (int32_t)llround(alpha / a0 * (1 << 28));
        s_c[i].a1 = (int32_t)llround(-2 * cos(w) / a0 * (1 << 28));
        s_c[i].a2 = (int32_t)llround((1 - alpha) / a0 * (1 << 28));
    }
    s_ready = true;
}

void vocoder_reset(void)
{
    if (!s_ready) init_coefs();
    memset(s_mod, 0, sizeof(s_mod));
    memset(s_car, 0, sizeof(s_car));
    memset(s_env1, 0, sizeof(s_env1));
    memset(s_env2, 0, sizeof(s_env2));
    s_mx1 = s_mx2 = s_cx1 = s_cx2 = 0;
    s_phase = 0;
}

static inline int32_t band(const coef_t *c, hist_t *h, int32_t dx)
{
    int64_t acc = (int64_t)c->b0 * dx - (int64_t)c->a1 * h->y1 - (int64_t)c->a2 * h->y2;
    int32_t y = (int32_t)(acc >> 28);
    h->y2 = h->y1;
    h->y1 = y;
    return y;
}

void vocoder_process(int16_t *buf, size_t samples)
{
    if (!s_ready) vocoder_reset();
    const uint32_t step = (uint32_t)(((uint64_t)CARRIER_HZ << 32) / FS);
    for (size_t n = 0; n < samples; n++) {
        // carrier: sawtooth plus a little noise, Q23
        s_noise = s_noise * 1664525u + 1013904223u;
        int32_t car = ((int32_t)(s_phase >> 16) - 32768) + (((int32_t)(s_noise >> 16) - 32768) * NOISE_Q15 >> 15);
        s_phase += step;
        int32_t cx = car << 8, mx = (int32_t)buf[n] << 8;
        int32_t cdx = cx - s_cx2, mdx = mx - s_mx2;
        s_cx2 = s_cx1; s_cx1 = cx;
        s_mx2 = s_mx1; s_mx1 = mx;
        int64_t out = 0;
        for (int i = 0; i < BANDS; i++) {
            int32_t m = band(&s_c[i], &s_mod[i], mdx);
            int32_t a = (m < 0 ? -m : m) >> 8;               // Q15 level of the voice in this band
            s_env1[i] += ((a - s_env1[i]) * ENV_K) >> 16;
            s_env2[i] += ((s_env1[i] - s_env2[i]) * ENV_K) >> 16;
            out += (int64_t)band(&s_c[i], &s_car[i], cdx) * s_env2[i];
        }
        int64_t y64 = (out >> 23) * GAIN_Q12 >> 12;            // Q23 * Q15 >> 23 = Q15
        int32_t y = y64 > 200000 ? 200000 : y64 < -200000 ? -200000 : (int32_t)y64;
        // a soft knee instead of hard clipping above about 80 % of full scale
        if (y > 26000) y = 26000 + (y - 26000) / 4;
        if (y < -26000) y = -26000 + (y + 26000) / 4;
        buf[n] = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
    }
}
