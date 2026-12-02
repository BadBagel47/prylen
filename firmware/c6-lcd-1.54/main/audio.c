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

typedef struct { int freq, ms; } tone_t;

static void tone_task(void *arg)
{
    tone_t t;
    for (;;) {
        xQueueReceive(s_tone_q, &t, portMAX_DELAY);
        if (t.ms > 500) t.ms = 500;
        int n = 16 * t.ms, total = n + 320; // plus 20 ms silence
        int16_t *buf = calloc(total, sizeof(int16_t));
        if (!buf) continue;
        // Whole tone is generated first and written in one go: no gaps
        uint32_t phase = 0, step = (uint32_t)(((uint64_t)t.freq << 32) / 16000);
        for (int i = 0; i < n; i++) {
            int env = TONE_FADE;
            if (i < TONE_FADE) env = i;
            if (n - i < TONE_FADE) env = n - i;
            buf[i] = (int16_t)((int32_t)s_sine[phase >> 24] * env / TONE_FADE);
            phase += step;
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
    s_tone_q = xQueueCreate(4, sizeof(tone_t));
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
    tone_t t = {freq, ms};
    if (s_tone_q) xQueueSend(s_tone_q, &t, 0);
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
