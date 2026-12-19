// Audio test (F-005): live microphone level, record while BOOT is held, play back on release.
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "app.h"

static const char *TAG = "audiotest";
static volatile bool s_active, s_recording, s_play_req;
static TaskHandle_t s_task;

static void test_task(void *arg)
{
    int16_t frame[320];
    uint8_t *rec = NULL;
    size_t cap = 0, len = 0;
    bool powered = false; // F-070
    for (;;) {
        if (!s_active) {
            if (rec) { free(rec); rec = NULL; }
            if (powered) { audio_mic_power(false); powered = false; }
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            continue;
        }
        if (!powered) { audio_mic_power(true); powered = true; }
        if (audio_read(frame, sizeof(frame)) != 0) { vTaskDelay(pdMS_TO_TICKS(20)); continue; }
        ui_set_mic_level(audio_level(frame, 320));
        if (s_recording) {
            if (!rec) {
                // Use what RAM allows, at most 4 s, keep 40 kB free for the rest
                size_t freeb = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
                cap = freeb > 40000 + 128000 ? 128000 : (freeb > 50000 ? freeb - 40000 : 0);
                rec = cap ? malloc(cap) : NULL;
                len = 0;
                ESP_LOGI(TAG, "recording into %u bytes", (unsigned)cap);
                ui_set_status(rec ? "Spelar in…" : "För lite minne för inspelning");
            }
            if (rec && len + sizeof(frame) <= cap) { memcpy(rec + len, frame, sizeof(frame)); len += sizeof(frame); }
        } else if (rec) {
            ui_set_status("Spelar upp…");
            // Skip the first 60 ms (button click and mic settling), then level the rest
            size_t skip = len > 3840 ? 1920 : 0;
            memmove(rec, rec + skip, len - skip);
            len -= skip;
            audio_normalize((int16_t *)rec, len / 2);
            audio_speaker_enable(true);
            for (size_t p = 0; p < len; p += 640) {
                size_t n = len - p < 640 ? len - p : 640;
                audio_write((int16_t *)(rec + p), n);
            }
            memset(frame, 0, sizeof(frame));
            audio_write(frame, sizeof(frame));
            audio_speaker_enable(false);
            free(rec);
            rec = NULL;
            ui_set_status(NULL);
        }
    }
}

void audiotest_start(void)
{
    if (!s_task) xTaskCreate(test_task, "audiotest", 4096, NULL, 5, &s_task);
    s_active = true;
    xTaskNotifyGive(s_task);
}

void audiotest_stop(void)
{
    s_active = false;
    s_recording = false;
}

void audiotest_button(bool pressed)
{
    if (s_active) s_recording = pressed;
}
