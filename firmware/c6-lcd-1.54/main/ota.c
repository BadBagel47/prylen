// Over-the-air updates (F-006): the device checks ota.json on GitHub Pages and
// installs a newer build into the free app slot. A build that does not stay up
// for 30 s is rolled back automatically by the bootloader.
#include <string.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_app_desc.h"
#include "esp_ota_ops.h"
#include "esp_https_ota.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_system.h"
#include "esp_log.h"
#include "cJSON.h"
#include "app.h"

static const char *TAG = "ota";
static TaskHandle_t s_task;

const char *app_version(void) { return esp_app_get_description()->version; }

// Compare dotted versions like 0.1.23; returns >0 if a is newer than b
static int vercmp(const char *a, const char *b)
{
    while (*a || *b) {
        long x = strtol(a, (char **)&a, 10), y = strtol(b, (char **)&b, 10);
        if (x != y) return x > y ? 1 : -1;
        if (*a == '.') a++;
        if (*b == '.') b++;
        if ((*a && !(*a >= '0' && *a <= '9')) || (*b && !(*b >= '0' && *b <= '9'))) break;
    }
    return 0;
}

static bool fetch_manifest(char *ver, size_t vlen, char *url, size_t ulen)
{
    esp_http_client_config_t cfg = {
        .url = PRYLEN_OTA_URL, .crt_bundle_attach = esp_crt_bundle_attach, .timeout_ms = 15000,
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    bool ok = false;
    if (esp_http_client_open(c, 0) == ESP_OK) {
        esp_http_client_fetch_headers(c);
        if (esp_http_client_get_status_code(c) == 200) {
            char body[512] = {0};
            int n = esp_http_client_read(c, body, sizeof(body) - 1);
            cJSON *j = n > 0 ? cJSON_Parse(body) : NULL;
            const cJSON *v = j ? cJSON_GetObjectItem(j, "version") : NULL;
            const cJSON *u = j ? cJSON_GetObjectItem(j, "url") : NULL;
            if (cJSON_IsString(v) && cJSON_IsString(u)) {
                strlcpy(ver, v->valuestring, vlen);
                strlcpy(url, u->valuestring, ulen);
                ok = true;
            }
            cJSON_Delete(j);
        }
    }
    esp_http_client_cleanup(c);
    return ok;
}

static void check(bool manual)
{
    if (wifi_get_state() != WIFI_ST_CONNECTED) {
        if (manual) ui_set_alert("Ingen wifi – kan inte söka uppdatering");
        return;
    }
    if (manual) ui_set_alert("Söker uppdatering…");
    char ver[32], url[200];
    if (!fetch_manifest(ver, sizeof(ver), url, sizeof(url))) {
        if (manual) ui_set_alert("Kunde inte nå uppdateringssidan");
        return;
    }
    ESP_LOGI(TAG, "running %s, available %s", app_version(), ver);
    if (vercmp(ver, app_version()) <= 0) {
        if (manual) ui_set_alert("Senaste versionen finns redan");
        return;
    }
    while (voice_busy()) vTaskDelay(pdMS_TO_TICKS(1000));
    ui_show_face();
    face_set_emotion(EMO_CURIOUS);
    char msg[64];
    snprintf(msg, sizeof(msg), "Uppdaterar till %s…", ver);
    ui_set_alert(msg);
    esp_http_client_config_t http = {
        .url = url, .crt_bundle_attach = esp_crt_bundle_attach, .timeout_ms = 30000, .buffer_size = 2048,
    };
    esp_https_ota_config_t cfg = {.http_config = &http};
    esp_err_t err = esp_https_ota(&cfg);
    if (err == ESP_OK) {
        restart_mark_update(ver);
        ui_set_alert("Klart! Startar om…");
        vTaskDelay(pdMS_TO_TICKS(1500));
        esp_restart();
    }
    ESP_LOGE(TAG, "update failed: %s", esp_err_to_name(err));
    face_set_emotion(EMO_SAD);
    ui_set_alert("Uppdateringen misslyckades – försöker senare");
}

static void ota_task(void *arg)
{
    // Confirm this build after 30 s of normal running (otherwise rollback)
    vTaskDelay(pdMS_TO_TICKS(30000));
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t st;
    if (esp_ota_get_state_partition(running, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
        esp_ota_mark_app_valid_cancel_rollback();
        ESP_LOGI(TAG, "build confirmed");
    }
    bool manual = false;
    for (;;) {
        check(manual);
        // Next automatic check in 6 h, or when asked from the menu
        manual = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(6 * 3600 * 1000)) > 0;
    }
}

void ota_start(void) { xTaskCreate(ota_task, "ota", 6144, NULL, 3, &s_task); }
void ota_check_now(void) { if (s_task) xTaskNotifyGive(s_task); }
