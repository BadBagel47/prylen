// Audio: ES7210 microphones in, ES8311 + NS4150B speaker out, 16 kHz mono 16-bit.
#include <math.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "bsp_codec.h"
#include "app.h"

static int s_volume = 70;
static SemaphoreHandle_t s_out_lock;

void audio_init(i2c_master_bus_handle_t bus)
{
    s_out_lock = xSemaphoreCreateMutex();
    bsp_codec_init(bus);
    s_volume = settings_get_int("volume", 70);
    bsp_codec_set_in_volume(30.0);
    bsp_codec_set_out_volume(0);
}

int audio_read(int16_t *buf, size_t bytes)
{
    return bsp_codec_recording((uint8_t *)buf, bytes);
}

int audio_write(const int16_t *buf, size_t bytes)
{
    xSemaphoreTake(s_out_lock, portMAX_DELAY);
    int r = bsp_codec_playing((uint8_t *)buf, bytes);
    xSemaphoreGive(s_out_lock);
    return r;
}

void audio_mic_enable(bool on)
{
    bsp_codec_set_in_volume(on ? 30.0 : 0.0);
}

void audio_speaker_enable(bool on)
{
    bsp_codec_set_out_volume(on ? s_volume : 0);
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
    // Map roughly 30..80 dBFS-ish range to 0..100
    double db = 20.0 * log10(rms);
    int lvl = (int)((db - 30.0) * 2.5);
    return lvl < 0 ? 0 : lvl > 100 ? 100 : lvl;
}

void audio_beep(int freq, int ms)
{
    int16_t buf[320]; // 20 ms
    int total = 16 * ms;
    audio_speaker_enable(true);
    for (int done = 0; done < total; done += 320) {
        for (int i = 0; i < 320; i++) {
            int n = done + i;
            float env = 1.0f;
            if (n < 160) env = n / 160.0f;
            if (total - n < 160) env = (total - n) / 160.0f;
            if (env < 0) env = 0;
            buf[i] = (int16_t)(sinf(2.0f * (float)M_PI * freq * n / 16000.0f) * 8000.0f * env);
        }
        audio_write(buf, sizeof(buf));
    }
    memset(buf, 0, sizeof(buf));
    audio_write(buf, sizeof(buf));
    audio_speaker_enable(false);
}
