// Pre-recorded voice lines (D-065 point 5). The oracle's answers and a few system
// lines are read once by the Worker (/say) in the chosen voice and kept in the
// unused "storage" flash partition, so they play at once and without Wi-Fi. The
// download runs in the background when the device is idle, one line at a time,
// and starts over when the voice is changed.
//
// Only one TLS connection fits in RAM, so network users take a shared lock; a
// voice turn marks itself urgent and the download gives way at once.
#include <string.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "cJSON.h"
#include "app.h"

static const char *TAG = "clips";
#define SLOT_SIZE (160 * 1024) // up to 5 s of 16 kHz 16-bit audio

// The oracle's own answers (F-057), then system lines. Changing a text re-records it.
static const char *const TEXTS[] = {
    "Ja. Utan tvekan.", "Mina beräkningar säger ja.", "Det ser lovande ut.",
    "Absolut. Till och med jag är övertygad.", "Ja, men låtsas inte att det var din idé.",
    "Allt tyder på det.", "Ja. Nästa fråga.",
    "Nej.", "Inte en chans.", "Mina beräkningar säger nej.", "Jag skulle inte räkna med det.",
    "Sannolikheten är försumbar.", "Nej. Och jag har räknat två gånger.",
    "Fråga igen när du menar allvar.", "Oklart. Försök igen.", "Det vill du inte veta just nu.",
    "Mina sensorer är osäkra.", "Kanske. Kanske inte.", "Skaka hårdare.", "Jag måste fundera på den. Länge.",
    // system lines
    "Jag når inte servern just nu.", "Ingen wifi just nu.", "Håll in knappen medan du pratar.",
    "Batteriet är snart slut. Ladda mig.", "Batteriet är tomt. Ladda mig.",
};
#define N_TEXTS (int)(sizeof(TEXTS) / sizeof(TEXTS[0]))
#define N_ORACLE 20

static const esp_partition_t *s_part;
static SemaphoreHandle_t s_net;
static volatile bool s_urgent, s_downloading;

int clips_oracle_count(void) { return N_ORACLE; }
const char *clips_oracle(int i) { return TEXTS[i % N_ORACLE]; }

static uint32_t hash(const char *s)
{
    uint32_t h = 2166136261u;
    while (*s) h = (h ^ (uint8_t)*s++) * 16777619u;
    return h & 0x7fffffff;
}

static void key(char *k, char kind, int i) { snprintf(k, 8, "c%c%d", kind, i); }

// ---- shared network lock ----
bool net_take(bool urgent, int wait_ms)
{
    if (!s_net) return true;
    if (urgent) s_urgent = true;
    bool ok = xSemaphoreTake(s_net, pdMS_TO_TICKS(wait_ms)) == pdTRUE;
    if (urgent) s_urgent = false;
    return ok;
}

void net_give(void) { if (s_net) xSemaphoreGive(s_net); }
bool clips_busy(void) { return s_downloading; }

// ---- lookup and playback ----
// The slot with this text in the current voice, its length in bytes, or -1
int clips_find(const char *text, int *len)
{
    if (!s_part || settings_get_int("cl_v", -1) != voice_get_choice()) return -1;
    for (int i = 0; i < N_TEXTS; i++) {
        if (strcmp(TEXTS[i], text)) continue;
        char k[8];
        key(k, 'l', i);
        int n = settings_get_int(k, 0);
        key(k, 'h', i);
        if (n <= 0 || settings_get_int(k, 0) != (int)hash(text)) return -1;
        *len = n;
        return i;
    }
    return -1;
}

bool clips_read(int slot, int offset, void *buf, int n)
{
    return s_part && esp_partition_read(s_part, (size_t)slot * SLOT_SIZE + offset, buf, n) == ESP_OK;
}

// ---- background download ----
static bool download(int i, int voice)
{
    char url[160], server[128], devkey[130], auth[150], k[8];
    if (!settings_get_str("server_url", server, sizeof(server)) || !settings_get_str("device_key", devkey, sizeof(devkey))) return false;
    snprintf(url, sizeof(url), "%s/say", server);
    snprintf(auth, sizeof(auth), "Bearer %s", devkey);
    memset(devkey, 0, sizeof(devkey));
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "text", TEXTS[i]);
    cJSON_AddNumberToObject(j, "voice", voice);
    char *body = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    if (!body) return false;

    // forget the old recording first, so a broken download is never played
    key(k, 'l', i);
    settings_set_int(k, 0);
    size_t base = (size_t)i * SLOT_SIZE;
    if (esp_partition_erase_range(s_part, base, SLOT_SIZE) != ESP_OK) { cJSON_free(body); return false; }

    esp_http_client_config_t cfg = {
        .url = url, .method = HTTP_METHOD_POST, .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 4000, .buffer_size = 2048, .buffer_size_tx = 1024, .keep_alive_enable = false,
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    esp_http_client_set_header(c, "Authorization", auth);
    esp_http_client_set_header(c, "Content-Type", "application/json");
    memset(auth, 0, sizeof(auth));
    int bl = strlen(body);
    bool ok = esp_http_client_open(c, bl) == ESP_OK && esp_http_client_write(c, body, bl) == bl;
    cJSON_free(body);
    if (ok) { esp_http_client_fetch_headers(c); ok = esp_http_client_get_status_code(c) == 200; }
    static uint8_t buf[1024];
    int total = 0;
    while (ok && !s_urgent) {
        int r = esp_http_client_read(c, (char *)buf, sizeof(buf));
        if (r < 0) { ok = false; break; }
        if (r == 0) break;
        int n = total + r > SLOT_SIZE ? SLOT_SIZE - total : r;
        if (n > 0 && esp_partition_write(s_part, base + total, buf, n) != ESP_OK) { ok = false; break; }
        total += n;
    }
    esp_http_client_cleanup(c);
    if (!ok || s_urgent || total < 3200) return false;
    key(k, 'h', i);
    settings_set_int(k, (int)hash(TEXTS[i]));
    key(k, 'l', i);
    settings_set_int(k, total & ~1);
    ESP_LOGI(TAG, "line %d stored (%d bytes)", i, total);
    return true;
}

static int missing(void)
{
    for (int i = 0; i < N_TEXTS; i++) {
        int len;
        if (clips_find(TEXTS[i], &len) < 0) return i;
    }
    return -1;
}

static void clips_task(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS(30000)); // let the device settle after start
    int fails = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(fails ? 60000 : 3000));
        if (wifi_get_state() != WIFI_ST_CONNECTED || voice_busy() || setup_active()) continue;
        int voice = voice_get_choice();
        if (settings_get_int("cl_v", -1) != voice) { // new voice: forget every line, then record them again
            char k[8];
            for (int j = 0; j < N_TEXTS; j++) { key(k, 'l', j); settings_set_int(k, 0); }
            settings_set_int("cl_v", voice);
        }
        int i = missing();
        if (i < 0) { fails = 0; continue; }
        if (!net_take(false, 0)) continue;
        s_downloading = true;
        bricks_suspend(); // one TLS connection at a time
        bool ok = download(i, voice);
        s_downloading = false;
        net_give();
        fails = ok ? 0 : fails + 1;
    }
}

void clips_start(void)
{
    s_net = xSemaphoreCreateMutex();
    s_part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "storage");
    if (!s_part || s_part->size < (size_t)N_TEXTS * SLOT_SIZE) { ESP_LOGW(TAG, "no storage partition"); s_part = NULL; return; }
    xTaskCreate(clips_task, "clips", 4096, NULL, 2, NULL);
}
