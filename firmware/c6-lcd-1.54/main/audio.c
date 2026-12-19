// Audio: ES7210 microphones in, ES8311 + NS4150B speaker out, 16 kHz mono 16-bit.
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "bsp_codec.h"
#include "app.h"

#define MIC_GAIN_DB 36.0f   // ES7210 max is 37.5 dB; Waveshare's demo records at max
#define TONE_AMPLITUDE 3000 // about -21 dBFS: pure tones at higher levels overdrive the small speaker
#define TONE_FADE 320       // 20 ms fade in/out

static int s_volume = 70;
static SemaphoreHandle_t s_out_lock, s_spk_lock;
static int s_spk_users;
static QueueHandle_t s_tone_q;
static int16_t s_sine[256];

// A tone or a short motif of up to three notes (D-065: earcons). Soft notes get a
// quick attack, an exponential decay and a quiet octave on top for a rounder sound.
typedef struct { int16_t freq[3], ms[3]; uint8_t n, soft; } tone_t;

static void tone_task(void *arg)
{
    tone_t t;
    for (;;) {
        xQueueReceive(s_tone_q, &t, portMAX_DELAY);
        int n = 0;
        for (int k = 0; k < t.n; k++) { if (t.ms[k] > 500) t.ms[k] = 500; n += 16 * t.ms[k]; }
        int total = n + 320; // plus 20 ms silence
        int16_t *buf = calloc(total, sizeof(int16_t));
        if (!buf) continue;
        // The whole motif is generated first and written in one go: no gaps
        int pos = 0;
        for (int k = 0; k < t.n; k++) {
            int len = 16 * t.ms[k];
            uint32_t phase = 0, phase2 = 0, step = (uint32_t)(((uint64_t)t.freq[k] << 32) / 16000);
            int32_t env_q = 32767; // exponential decay in Q15
            // decay to about -30 dB over the note: per-sample factor in Q15
            int32_t decay = 32767 - (int32_t)(3.45f * 32768 / (len > 0 ? len : 1));
            for (int i = 0; i < len; i++, pos++) {
                int32_t v;
                if (t.soft) {
                    int att = i < 80 ? i * 32767 / 80 : 32767;   // 5 ms attack
                    int rel = len - i < 160 ? (len - i) * 32767 / 160 : 32767; // 10 ms release
                    int32_t e = (int32_t)(((int64_t)env_q * att >> 15) * rel >> 15);
                    v = s_sine[phase >> 24] + s_sine[phase2 >> 24] / 4;
                    v = (int32_t)((int64_t)v * e >> 15);
                    env_q = (int32_t)((int64_t)env_q * decay >> 15);
                    phase2 += step * 2;
                } else {
                    int env = TONE_FADE;
                    if (i < TONE_FADE) env = i;
                    if (len - i < TONE_FADE) env = len - i;
                    v = (int32_t)s_sine[phase >> 24] * env / TONE_FADE;
                }
                buf[pos] = (int16_t)v;
                phase += step;
            }
        }
        audio_speaker_enable(true);
        audio_write(buf, total * sizeof(int16_t));
        audio_speaker_enable(false);
        free(buf);
    }
}

void audio_init(i2c_master_bus_handle_t bus)
{
    s_out_lock = xSemaphoreCreateMutex();
    s_spk_lock = xSemaphoreCreateMutex();
    bsp_codec_init(bus);
    s_volume = settings_get_int("volume", 70);
    bsp_codec_set_in_volume(MIC_GAIN_DB);
    bsp_codec_set_out_volume(0);
    for (int i = 0; i < 256; i++) s_sine[i] = (int16_t)(sinf(2.0f * (float)M_PI * i / 256.0f) * TONE_AMPLITUDE);
    s_tone_q = xQueueCreate(6, sizeof(tone_t));
    xTaskCreate(tone_task, "tone", 2560, NULL, 6, NULL);
}

int audio_read(int16_t *buf, size_t bytes)
{
    return bsp_codec_recording((uint8_t *)buf, bytes);
}

// Note: esp_codec_dev may apply volume in place, so buf can be modified.
int audio_write(const int16_t *buf, size_t bytes)
{
    xSemaphoreTake(s_out_lock, portMAX_DELAY);
    int r = bsp_codec_playing((uint8_t *)buf, bytes);
    xSemaphoreGive(s_out_lock);
    return r;
}

void audio_mic_enable(bool on)
{
    bsp_codec_set_in_volume(on ? MIC_GAIN_DB : 0.0f);
}

// Reference counted so a beep never mutes speech that is playing
void audio_speaker_enable(bool on)
{
    xSemaphoreTake(s_spk_lock, portMAX_DELAY);
    s_spk_users += on ? 1 : -1;
    if (s_spk_users < 0) s_spk_users = 0;
    bsp_codec_set_out_volume(s_spk_users > 0 ? s_volume : 0);
    xSemaphoreGive(s_spk_lock);
}

void audio_set_volume(int vol)
{
    if (vol < 0) vol = 0;
    if (vol > 100) vol = 100;
    s_volume = vol;
    settings_set_int("volume", vol);
}

int audio_get_volume(void) { return s_volume; }

int audio_level(const int16_t *buf, size_t samples)
{
    if (!samples) return 0;
    double acc = 0;
    for (size_t i = 0; i < samples; i++) acc += (double)buf[i] * buf[i];
    double rms = sqrt(acc / samples);
    if (rms < 1) return 0;
    // Map roughly 30..70 dB (re 1 LSB) to 0..100
    double db = 20.0 * log10(rms);
    int lvl = (int)((db - 30.0) * 2.5);
    return lvl < 0 ? 0 : lvl > 100 ? 100 : lvl;
}

// Non-blocking: the tone is played by the tone task
void audio_beep(int freq, int ms)
{
    tone_t t = {{(int16_t)freq}, {(int16_t)ms}, 1, 0};
    if (s_tone_q) xQueueSend(s_tone_q, &t, 0);
}

// D-065: a small family of motifs instead of single beeps
void audio_earcon(earcon_t e)
{
    static const tone_t E[] = {
        [EARCON_LISTEN] = {{587, 880}, {55, 90}, 2, 1},       // rising: I am listening
        [EARCON_GOT] = {{880, 659}, {45, 80}, 2, 1},          // falling: got it
        [EARCON_ERROR] = {{440, 330}, {110, 220}, 2, 1},      // low and falling
        [EARCON_WIFI_OK] = {{659, 988}, {80, 150}, 2, 1},     // bright rise
        [EARCON_WIFI_LOST] = {{523, 392}, {110, 200}, 2, 1},  // falling
        [EARCON_TICK] = {{1319}, {25}, 1, 1},                 // volume and small confirmations
        [EARCON_SHAKE] = {{392, 523, 659}, {40, 40, 70}, 3, 1}, // the oracle stirs
        [EARCON_WARN] = {{523, 523}, {110, 160}, 2, 1},       // low battery
        [EARCON_REMIND] = {{784, 988, 1175}, {90, 90, 180}, 3, 1}, // a reminder is due (F-053)
    };
    if (e < 0 || e >= EARCON_COUNT || !s_tone_q) return;
    xQueueSend(s_tone_q, &E[e], 0);
}

// Bring a recording up to about the loudness of synthesized speech.
// 1) remove DC offset with a one-pole high-pass (about 60 Hz),
// 2) scale by RMS (target about -12 dBFS, at most about 28 dB of gain),
// 3) round off peaks with a soft limiter instead of hard clipping,
// 4) fade in and out over 20 ms so playback starts and ends without a click.
void audio_normalize(int16_t *buf, size_t samples)
{
    if (samples < 640) return;
    // High-pass: y[n] = a * (y[n-1] + x[n] - x[n-1]); start from the first sample to avoid a step
    const float a = 0.977f;
    float prev_x = buf[0], prev_y = 0;
    for (size_t i = 0; i < samples; i++) {
        float x = buf[i];
        float y = a * (prev_y + x - prev_x);
        prev_x = x;
        prev_y = y;
        buf[i] = (int16_t)y;
    }
    double acc = 0;
    for (size_t i = 0; i < samples; i++) acc += (double)buf[i] * buf[i];
    double rms = sqrt(acc / samples);
    if (rms < 1) rms = 1;
    float gain = 8200.0f / (float)rms;
    if (gain > 25.0f) gain = 25.0f;
    if (gain < 1.0f) gain = 1.0f;
    const float knee = 22000.0f, top = 32000.0f;
    const size_t fade = 320;
    for (size_t i = 0; i < samples; i++) {
        float v = buf[i] * gain, m = fabsf(v);
        if (m > knee) {
            float over = (m - knee) / (top - knee);
            m = knee + (top - knee) * (over / (1.0f + over));
            v = v < 0 ? -m : m;
        }
        if (i < fade) v *= (float)i / fade;
        if (samples - i < fade) v *= (float)(samples - i) / fade;
        buf[i] = (int16_t)v;
    }
}

// ---- Robot filter (F-030) ----
// Applied to Claude's voice only. Ring modulation with a low sine gives the
// classic machine timbre; a short comb filter adds a metallic edge.
// Levels: 0 off, 1 light, 2 strong. Stored in NVS as "robot".
static int s_robot = -1;
static uint32_t s_rm_phase;
static int16_t s_comb[64];
static int s_comb_pos;

int audio_robot_get(void)
{
    if (s_robot < 0) s_robot = settings_get_int("robot", 1);
    return s_robot;
}

void audio_robot_set(int level)
{
    s_robot = ((level % 3) + 3) % 3;
    settings_set_int("robot", s_robot);
}

void audio_robot_reset(void)
{
    s_rm_phase = 0;
    memset(s_comb, 0, sizeof(s_comb));
    s_comb_pos = 0;
}

void audio_robot_process(int16_t *buf, size_t samples)
{
    int lvl = audio_robot_get();
    if (!lvl) return;
    // light: 70 Hz, 40 % ring mix, 3 ms comb at 30 %; strong: 45 Hz, full ring, 4 ms comb at 45 %
    const uint32_t step = (uint32_t)(((uint64_t)(lvl == 1 ? 70 : 45) << 32) / 16000);
    const int wet = lvl == 1 ? 40 : 100;         // percent
    const int delay = lvl == 1 ? 48 : 64;        // samples
    const int fb = lvl == 1 ? 30 : 45;           // percent
    for (size_t i = 0; i < samples; i++) {
        int32_t x = buf[i];
        // sine in Q12 (-4096..4096) from the 256-entry tone table scaled to TONE_AMPLITUDE
        int32_t c = (int32_t)s_sine[s_rm_phase >> 24] * 4096 / TONE_AMPLITUDE;
        s_rm_phase += step;
        int32_t y = (x * (100 - wet) + ((x * c) >> 12) * wet) / 100;
        int idx = (s_comb_pos + 64 - delay) & 63;
        y += (int32_t)s_comb[idx] * fb / 100;
        y = y > 32767 ? 32767 : y < -32768 ? -32768 : y;
        s_comb[s_comb_pos] = (int16_t)y;
        s_comb_pos = (s_comb_pos + 1) & 63;
        buf[i] = (int16_t)y;
    }
}
