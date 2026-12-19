// Robot voice (F-055, the owner's choice C in the voice lab): a channel vocoder.
// The voice is split into 20 bands between 110 and 6500 Hz; the loudness of each
// band shapes the same band of a buzzing 110 Hz sawtooth, so the words are spoken
// by a flat, machine-like tone. Integer arithmetic only: the chip has no FPU.
//
// B-069: made light enough for the device. The carrier is always the same, so its
// filtered bands come from a table made with the lab's own filters
// (scripts/gen_vocoder_table.py); only the voice is filtered here, with 32-bit
// "high half" multiplies instead of 64-bit ones.
// Plain C without ESP-IDF, so it can be tried on a computer as well.
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "vocoder.h"
#include "vocoder_table.h"

#define FS 16000
#define LO_HZ 110.0
#define HI_HZ 6500.0
#define ENV_K 1626       // Q16: two one-pole smoothers at 64 Hz, about a 45 Hz second-order lowpass
#define GAIN_Q12 43400   // output level, set so the lab sentence comes out as loud as in the lab

typedef struct { int32_t b0, a1, a2; } coef_t;      // Q30; b1 = 0, b2 = -b0 (band-pass)
typedef struct { int32_t y1, y2; } hist_t;           // Q27 samples

static coef_t s_c[VOC_BANDS];
static hist_t s_mod[VOC_BANDS];
static int32_t s_env1[VOC_BANDS], s_env2[VOC_BANDS]; // Q15 levels
static int32_t s_x1, s_x2;                           // input history (shared by all bands)
static int s_pos;                                    // place in the carrier table
static bool s_ready;
static vocoder_stats_t s_stats;

static void init_coefs(void)
{
    double r = pow(HI_HZ / LO_HZ, 1.0 / VOC_BANDS);
    for (int i = 0; i < VOC_BANDS; i++) {
        double lo = LO_HZ * pow(r, i), hi = lo * r, fc = sqrt(lo * hi);
        double q = fc / (hi - lo), w = 2 * M_PI * fc / FS, alpha = sin(w) / (2 * q), a0 = 1 + alpha;
        s_c[i].b0 = (int32_t)llround(alpha / a0 * 1073741824.0);
        s_c[i].a1 = (int32_t)llround(-2 * cos(w) / a0 * 1073741824.0);
        s_c[i].a2 = (int32_t)llround((1 - alpha) / a0 * 1073741824.0);
    }
    s_ready = true;
}

void vocoder_reset(void)
{
    if (!s_ready) init_coefs();
    memset(s_mod, 0, sizeof(s_mod));
    memset(s_env1, 0, sizeof(s_env1));
    memset(s_env2, 0, sizeof(s_env2));
    s_x1 = s_x2 = 0;
    s_pos = 0;
    memset(&s_stats, 0, sizeof(s_stats));
}

// the upper 32 bits of a 32 x 32 bit product: one instruction (mulh) on the chip
static inline int32_t mulh(int32_t a, int32_t b) { return (int32_t)(((int64_t)a * b) >> 32); }

void vocoder_process(int16_t *buf, size_t samples)
{
    if (!s_ready) vocoder_reset();
    for (size_t n = 0; n < samples; n++) {
        int32_t in = buf[n];
        int32_t ain = in < 0 ? -in : in;
        if (ain > s_stats.peak_in) s_stats.peak_in = ain;
        int32_t x = in << 12;                              // Q27
        int32_t dx = x - s_x2;
        s_x2 = s_x1;
        s_x1 = x;
        int32_t out = 0;
        for (int i = 0; i < VOC_BANDS; i++) {
            const coef_t *c = &s_c[i];
            hist_t *h = &s_mod[i];
            // Q30 x Q27 >> 32 = Q25, times 4 back to Q27
            int32_t y = (mulh(c->b0, dx) - mulh(c->a1, h->y1) - mulh(c->a2, h->y2)) * 4;
            h->y2 = h->y1;
            h->y1 = y;
            int32_t a = (y < 0 ? -y : y) >> 12;               // Q15 level of the voice in this band
            s_env1[i] += ((a - s_env1[i]) * ENV_K) >> 16;
            s_env2[i] += ((s_env1[i] - s_env2[i]) * ENV_K) >> 16;
            out += (VOC_CARRIER[i][s_pos] * s_env2[i]) >> 8; // Q14 x Q15 >> 8 = Q21
        }
        if (++s_pos == VOC_TABLE_LEN) s_pos = 0;
        int32_t v = (int32_t)(((int64_t)out * GAIN_Q12) >> 18); // Q21 -> Q15 with the gain
        // a soft knee instead of hard clipping above about 80 % of full scale
        if (v > 26000) { v = 26000 + (v - 26000) / 4; s_stats.knee++; }
        if (v < -26000) { v = -26000 + (v + 26000) / 4; s_stats.knee++; }
        buf[n] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
    s_stats.samples += samples;
}

void vocoder_get_stats(vocoder_stats_t *out) { *out = s_stats; }
