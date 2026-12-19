// Bricks on Prylen (F-014). Bricks (a separate game) sends game summaries to the
// Worker; the Worker forwards each one to this device over a WebSocket. Pairing:
// the device makes a long random token, registers it with the Worker using the
// device key, and shows https://bricks.trythis.one/#screen=<token> as a QR code.
// The TLS WebSocket costs RAM, so it is closed while the device talks and reopened after.
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_websocket_client.h"
#include "cJSON.h"
#include "app.h"

static const char *TAG = "bricks";
#define TOKEN_LEN 32

static SemaphoreHandle_t s_mtx, s_ws_mtx;
static bricks_state_t s_state;
static volatile uint32_t s_seq;
static volatile int64_t s_last_us;
static esp_websocket_client_handle_t s_ws;
static char s_rx[1100];
static int s_rx_n;
static volatile bool s_pairing, s_connected;
static char s_pair_msg[64];

bool bricks_enabled(void) { return settings_get_int("bricks_on", 0) != 0; }
void bricks_set_enabled(bool on) { settings_set_int("bricks_on", on); }

bool bricks_token(char *out, size_t n) { return settings_get_str("bricks_tok", out, n); }

void bricks_link(char *out, size_t n)
{
    char tok[TOKEN_LEN + 1];
    if (bricks_token(tok, sizeof(tok))) snprintf(out, n, "https://bricks.trythis.one/#screen=%s", tok);
    else out[0] = 0;
}

// ---- summaries ----
static char piece(const cJSON *v)
{
    if (!cJSON_IsString(v) || !v->valuestring[0]) return 0;
    char c = v->valuestring[0];
    return strchr("IOTSZJL", c) ? c : 0;
}

// "#RRGGBB" -> 0xRRGGBB; false if it is not that form
static bool hex_color(const cJSON *v, uint32_t *out)
{
    if (!cJSON_IsString(v) || strlen(v->valuestring) != 7 || v->valuestring[0] != '#') return false;
    char *end;
    unsigned long c = strtoul(v->valuestring + 1, &end, 16);
    if (*end) return false;
    *out = (uint32_t)c;
    return true;
}

static void parse_summary(const char *json)
{
    cJSON *j = cJSON_Parse(json);
    if (!j) return;
    bricks_state_t st = {0};
    const cJSON *kind = cJSON_GetObjectItem(j, "kind"), *status = cJSON_GetObjectItem(j, "status");
    if (!cJSON_IsString(kind) || !cJSON_IsString(status)) { cJSON_Delete(j); return; }
    st.match = !strcmp(kind->valuestring, "match");
    const cJSON *at = cJSON_GetObjectItem(j, "at");
    st.at_ms = cJSON_IsNumber(at) ? (long long)at->valuedouble : 0;
    const char *s = status->valuestring;
    st.status = !strcmp(s, "countdown") ? BRICKS_COUNTDOWN : !strcmp(s, "playing") ? BRICKS_PLAYING :
                !strcmp(s, "paused") ? BRICKS_PAUSED : !strcmp(s, "over") ? BRICKS_OVER : BRICKS_LEFT;
    if (!st.match) {
        const cJSON *v;
        if (cJSON_IsNumber(v = cJSON_GetObjectItem(j, "score"))) st.score = v->valueint;
        if (cJSON_IsNumber(v = cJSON_GetObjectItem(j, "level"))) st.level = v->valueint;
        if (cJSON_IsNumber(v = cJSON_GetObjectItem(j, "lines"))) st.lines = v->valueint;
        st.hold = piece(cJSON_GetObjectItem(j, "hold"));
        // F-068: optional colours exactly as the game draws them; without them Prylen's own
        const cJSON *cols = cJSON_GetObjectItem(j, "colors");
        if (cJSON_IsObject(cols)) {
            static const char ORDER[] = "IOTSZJL";
            int found = 0;
            for (int i = 0; i < 7; i++) {
                char k[2] = {ORDER[i], 0};
                const cJSON *c = cJSON_GetObjectItem(cols, k);
                if (!cJSON_IsObject(c) || !hex_color(cJSON_GetObjectItem(c, "fill"), &st.fill[i])) continue;
                found++;
                if (hex_color(cJSON_GetObjectItem(c, "ring"), &st.ring[i])) st.ring_mask |= 1 << i;
            }
            st.colors = found == 7;
        }
        const cJSON *next = cJSON_GetObjectItem(j, "next");
        for (int i = 0; i < 3 && cJSON_IsArray(next) && i < cJSON_GetArraySize(next); i++)
            st.next[i] = piece(cJSON_GetArrayItem(next, i));
    } else {
        const cJSON *mode = cJSON_GetObjectItem(j, "mode"), *pl = cJSON_GetObjectItem(j, "players"), *w = cJSON_GetObjectItem(j, "winner");
        st.duel = cJSON_IsString(mode) && !strcmp(mode->valuestring, "score-duel");
        st.winner = cJSON_IsNumber(w) ? w->valueint : -2;
        for (int i = 0; cJSON_IsArray(pl) && i < cJSON_GetArraySize(pl) && i < BRICKS_MAX_PLAYERS; i++) {
            const cJSON *p = cJSON_GetArrayItem(pl, i), *v;
            bricks_player_t *bp = &st.players[st.nplayers++];
            if (cJSON_IsString(v = cJSON_GetObjectItem(p, "name"))) strlcpy(bp->name, v->valuestring, sizeof(bp->name));
            if (cJSON_IsNumber(v = cJSON_GetObjectItem(p, "score"))) bp->score = v->valueint;
            if (cJSON_IsNumber(v = cJSON_GetObjectItem(p, "height"))) bp->height = v->valueint;
            bp->out = cJSON_IsTrue(cJSON_GetObjectItem(p, "out"));
            bp->me = cJSON_IsTrue(cJSON_GetObjectItem(p, "me"));
            bp->has_color = hex_color(cJSON_GetObjectItem(p, "color"), &bp->color); // F-068
        }
    }
    cJSON_Delete(j);
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    s_state = st;
    xSemaphoreGive(s_mtx);
    s_last_us = esp_timer_get_time();
    s_seq++;
}

bool bricks_get(bricks_state_t *out, uint32_t *seq, int64_t *age_ms)
{
    if (!s_seq) return false;
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    *out = s_state;
    xSemaphoreGive(s_mtx);
    if (seq) *seq = s_seq;
    if (age_ms) *age_ms = (esp_timer_get_time() - s_last_us) / 1000;
    return true;
}

// ---- WebSocket ----
static void ws_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    esp_websocket_event_data_t *d = data;
    if (id == WEBSOCKET_EVENT_CONNECTED) { ESP_LOGI(TAG, "connected"); s_connected = true; }
    else if (id == WEBSOCKET_EVENT_DISCONNECTED || id == WEBSOCKET_EVENT_CLOSED) { ESP_LOGW(TAG, "disconnected"); s_connected = false; }
    else if (id == WEBSOCKET_EVENT_DATA && d->op_code == 0x1) {
        // text frames, possibly in pieces
        if (d->payload_offset == 0) s_rx_n = 0;
        int room = (int)sizeof(s_rx) - 1 - s_rx_n, n = d->data_len < room ? d->data_len : room;
        if (n > 0) { memcpy(s_rx + s_rx_n, d->data_ptr, n); s_rx_n += n; }
        if (d->payload_offset + d->data_len >= d->payload_len) {
            s_rx[s_rx_n] = 0;
            if (strcmp(s_rx, "pong")) parse_summary(s_rx);
            s_rx_n = 0;
        }
    }
}

static void ws_start(void)
{
    char server[128], key[130], tok[TOKEN_LEN + 1];
    if (!settings_get_str("server_url", server, sizeof(server)) || !settings_get_str("device_key", key, sizeof(key)) ||
        !bricks_token(tok, sizeof(tok))) return;
    // https://host -> wss://host/screen?token=...
    const char *host = strstr(server, "://") ? strstr(server, "://") + 3 : server;
    static char uri[200], hdr[180];
    snprintf(uri, sizeof(uri), "wss://%s/screen?token=%s", host, tok);
    snprintf(hdr, sizeof(hdr), "Authorization: Bearer %s\r\n", key);
    memset(key, 0, sizeof(key));
    esp_websocket_client_config_t cfg = {
        .uri = uri,
        .headers = hdr,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 1024,
        .task_stack = 5120,
        .ping_interval_sec = 30,
        .reconnect_timeout_ms = 10000,
        .network_timeout_ms = 10000,
    };
    s_ws = esp_websocket_client_init(&cfg);
    memset(hdr, 0, sizeof(hdr));
    if (!s_ws) return;
    esp_websocket_register_events(s_ws, WEBSOCKET_EVENT_ANY, ws_event, NULL);
    if (esp_websocket_client_start(s_ws) != ESP_OK) { esp_websocket_client_destroy(s_ws); s_ws = NULL; }
}

static void ws_stop(void)
{
    s_connected = false;
    if (!s_ws) return;
    esp_websocket_client_stop(s_ws);
    esp_websocket_client_destroy(s_ws);
    s_ws = NULL;
}

// ---- pairing: make a token and register it with the Worker ----
static bool register_token(const char *tok)
{
    char url[160], server[128], key[130], auth[150], body[64];
    if (!settings_get_str("server_url", server, sizeof(server)) || !settings_get_str("device_key", key, sizeof(key))) return false;
    snprintf(url, sizeof(url), "%s/screen/register", server);
    snprintf(auth, sizeof(auth), "Bearer %s", key);
    memset(key, 0, sizeof(key));
    snprintf(body, sizeof(body), "{\"token\":\"%s\"}", tok);
    esp_http_client_config_t cfg = {
        .url = url, .method = HTTP_METHOD_POST, .crt_bundle_attach = esp_crt_bundle_attach, .timeout_ms = 15000,
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    esp_http_client_set_header(c, "Authorization", auth);
    esp_http_client_set_header(c, "Content-Type", "application/json");
    memset(auth, 0, sizeof(auth));
    esp_http_client_set_post_field(c, body, strlen(body));
    esp_err_t err = esp_http_client_perform(c);
    int status = esp_http_client_get_status_code(c);
    esp_http_client_cleanup(c);
    ESP_LOGI(TAG, "register: %s %d", esp_err_to_name(err), status);
    return err == ESP_OK && status == 200;
}

static void pair_task(void *arg)
{
    char tok[TOKEN_LEN + 1];
    if (!bricks_token(tok, sizeof(tok))) {
        static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-";
        for (int i = 0; i < TOKEN_LEN; i++) tok[i] = abc[esp_random() % (sizeof(abc) - 1)];
        tok[TOKEN_LEN] = 0;
    }
    if (wifi_get_state() != WIFI_ST_CONNECTED) strlcpy(s_pair_msg, "Ingen wifi just nu", sizeof(s_pair_msg));
    else if (register_token(tok)) {
        settings_set_str("bricks_tok", tok);
        bricks_set_enabled(true);
        s_pair_msg[0] = 0;
    } else strlcpy(s_pair_msg, "Servern svarade inte – försök igen", sizeof(s_pair_msg));
    s_pairing = false;
    vTaskDelete(NULL);
}

void bricks_pair(void)
{
    if (s_pairing) return;
    s_pairing = true;
    strlcpy(s_pair_msg, "Kopplar…", sizeof(s_pair_msg));
    if (xTaskCreate(pair_task, "bricks_pair", 5120, NULL, 4, NULL) != pdPASS) s_pairing = false;
}

const char *bricks_pair_message(void) { return s_pair_msg[0] ? s_pair_msg : NULL; }
bool bricks_pairing(void) { return s_pairing; }

// Keeps the WebSocket open only when it is wanted and the device is not talking
static void bricks_task(void *arg)
{
    int64_t idle_since = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(500));
        char tok[TOKEN_LEN + 1];
        bool busy = voice_busy() || setup_active() || clips_busy(); // one TLS connection at a time
        bool want = bricks_enabled() && bricks_token(tok, sizeof(tok)) && wifi_get_state() == WIFI_ST_CONNECTED && !busy;
        if (busy) idle_since = 0;
        else if (!idle_since) idle_since = esp_timer_get_time();
        // after a voice turn, wait two seconds so the next turn can start without a reconnect in between
        if (want && esp_timer_get_time() - idle_since < 2000000LL) want = false;
        xSemaphoreTake(s_ws_mtx, portMAX_DELAY);
        if (want && !s_ws) ws_start();
        else if (!want && s_ws) ws_stop();
        xSemaphoreGive(s_ws_mtx);
    }
}

// Called by the voice task before it opens its own TLS connection: only one at a time fits in RAM
void bricks_suspend(void)
{
    if (!s_ws_mtx) return;
    xSemaphoreTake(s_ws_mtx, portMAX_DELAY);
    ws_stop();
    xSemaphoreGive(s_ws_mtx);
}

void bricks_start(void)
{
    s_mtx = xSemaphoreCreateMutex();
    s_ws_mtx = xSemaphoreCreateMutex();
    xTaskCreate(bricks_task, "bricks", 3072, NULL, 3, NULL);
}

// F-014: one line for "Om prylen", so the owner can see where the game feed stops
void bricks_status_text(char *out, size_t n)
{
    char tok[TOKEN_LEN + 1];
    if (!bricks_token(tok, sizeof(tok))) { snprintf(out, n, "Bricks: inte kopplad"); return; }
    if (!bricks_enabled()) { snprintf(out, n, "Bricks: av"); return; }
    int len = snprintf(out, n, "Bricks: %s", s_connected ? "ansluten" : "inte ansluten just nu");
    if (s_seq && len < (int)n) {
        int64_t min = (esp_timer_get_time() - s_last_us) / 60000000LL;
        if (min < 1) snprintf(out + len, n - len, ", spelläge nyss");
        else if (min < 120) snprintf(out + len, n - len, ", spelläge för %d min sedan", (int)min);
        else snprintf(out + len, n - len, ", spelläge för %d h sedan", (int)(min / 60));
    } else if (len < (int)n) snprintf(out + len, n - len, ", inget spelläge än");
}
