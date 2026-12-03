// Wi-Fi station with up to 5 saved networks (F-034). Credentials live in NVS
// on the device only. On start and after a drop, the device scans and joins
// the saved network with the strongest signal.
#include <string.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_sntp.h"
#include "esp_log.h"
#include "app.h"

static const char *TAG = "wifi";
#define MAX_NETS 5

static EventGroupHandle_t s_events;
#define BIT_CONNECTED BIT0
#define BIT_FAILED    BIT1
#define BIT_RECONNECT BIT2
static volatile wifi_state_t s_state = WIFI_ST_NO_CONFIG;
static volatile bool s_manual;           // a wifi_connect_new() is in progress
static esp_netif_t *s_netif;
static SemaphoreHandle_t s_scan_lock;
static char s_current[33];
static volatile bool s_ap_on;           // F-048: the setup access point is running
static esp_netif_t *s_ap_netif;
static volatile int s_ap_clients;

// ---- saved networks: keys w<i>s (ssid), w<i>p (password), w<i>t (last used) ----
static void key(char *out, int i, char kind) { out[0] = 'w'; out[1] = (char)('0' + i); out[2] = kind; out[3] = 0; }

static bool net_get(int i, char *ssid, size_t sl, char *pass, size_t pl)
{
    char k[8];
    key(k, i, 's');
    if (!settings_get_str(k, ssid, sl)) return false;
    key(k, i, 'p');
    settings_get_str(k, pass, pl);
    return true;
}

static int net_find(const char *ssid)
{
    char s[33], p[65];
    for (int i = 0; i < MAX_NETS; i++)
        if (net_get(i, s, sizeof(s), p, sizeof(p)) && !strcmp(s, ssid)) return i;
    return -1;
}

static int net_count(void)
{
    char s[33], p[65];
    int n = 0;
    for (int i = 0; i < MAX_NETS; i++) if (net_get(i, s, sizeof(s), p, sizeof(p))) n++;
    return n;
}

static void net_touch(int i)
{
    char k[8];
    key(k, i, 't');
    int stamp = settings_get_int("w_clock", 0) + 1;
    settings_set_int("w_clock", stamp);
    settings_set_int(k, stamp);
}

static void net_save(const char *ssid, const char *pass)
{
    int i = net_find(ssid);
    if (i < 0) {
        char s[33], p[65], k[8];
        int oldest = 0, oldest_t = 0x7fffffff;
        for (int j = 0; j < MAX_NETS; j++) {
            if (!net_get(j, s, sizeof(s), p, sizeof(p))) { i = j; break; }
            key(k, j, 't');
            int t = settings_get_int(k, 0);
            if (t < oldest_t) { oldest_t = t; oldest = j; }
        }
        if (i < 0) i = oldest; // full: replace the least recently used
    }
    char k[8];
    key(k, i, 's'); settings_set_str(k, ssid);
    key(k, i, 'p'); settings_set_str(k, pass);
    net_touch(i);
}

static void migrate_single_network(void)
{
    char s[33], p[65];
    if (settings_get_str("wifi_ssid", s, sizeof(s))) {
        settings_get_str("wifi_pass", p, sizeof(p));
        if (net_find(s) < 0) net_save(s, p);
        settings_erase("wifi_ssid");
        settings_erase("wifi_pass");
    }
}

// ---- connection ----
static void apply_config(const char *ssid, const char *pass)
{
    wifi_config_t cfg = {0};
    strlcpy((char *)cfg.sta.ssid, ssid, sizeof(cfg.sta.ssid));
    strlcpy((char *)cfg.sta.password, pass, sizeof(cfg.sta.password));
    cfg.sta.threshold.authmode = pass[0] ? WIFI_AUTH_WPA_PSK : WIFI_AUTH_OPEN;
    cfg.sta.pmf_cfg.capable = true;
    esp_wifi_set_config(WIFI_IF_STA, &cfg);
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        xEventGroupSetBits(s_events, BIT_RECONNECT);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t *d = data;
        ESP_LOGW(TAG, "disconnected, reason %d", d->reason);
        xEventGroupClearBits(s_events, BIT_CONNECTED);
        xEventGroupSetBits(s_events, BIT_FAILED);
        s_current[0] = 0;
        if (s_state != WIFI_ST_NO_CONFIG) s_state = WIFI_ST_CONNECTING;
        if (!s_manual) xEventGroupSetBits(s_events, BIT_RECONNECT);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STACONNECTED) {
        s_ap_clients++;
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STADISCONNECTED) {
        if (s_ap_clients > 0) s_ap_clients--;
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *e = data;
        ESP_LOGI(TAG, "got ip " IPSTR, IP2STR(&e->ip_info.ip));
        wifi_ap_record_t ap;
        if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) strlcpy(s_current, (char *)ap.ssid, sizeof(s_current));
        s_state = WIFI_ST_CONNECTED;
        xEventGroupClearBits(s_events, BIT_FAILED);
        xEventGroupSetBits(s_events, BIT_CONNECTED);
    }
}

// Scan and join the strongest saved network; returns false if none is in range
static bool join_best(void)
{
    if (!net_count()) { s_state = WIFI_ST_NO_CONFIG; return false; }
    s_state = WIFI_ST_CONNECTING;
    xSemaphoreTake(s_scan_lock, portMAX_DELAY);
    wifi_scan_config_t sc = {.show_hidden = false};
    esp_err_t err = esp_wifi_scan_start(&sc, true);
    uint16_t count = 20;
    wifi_ap_record_t *recs = err == ESP_OK ? calloc(count, sizeof(*recs)) : NULL;
    int best = -1, best_rssi = -1000;
    if (recs && esp_wifi_scan_get_ap_records(&count, recs) == ESP_OK) {
        for (int i = 0; i < count; i++) {
            int n = net_find((char *)recs[i].ssid);
            if (n >= 0 && recs[i].rssi > best_rssi) { best = n; best_rssi = recs[i].rssi; }
        }
    } else if (err != ESP_OK) {
        ESP_LOGW(TAG, "scan failed: %s", esp_err_to_name(err));
    }
    free(recs);
    xSemaphoreGive(s_scan_lock);
    if (best < 0) return false;
    char s[33], p[65];
    net_get(best, s, sizeof(s), p, sizeof(p));
    ESP_LOGI(TAG, "joining %s (%d dBm)", s, best_rssi);
    apply_config(s, p);
    net_touch(best);
    esp_wifi_connect();
    return true;
}

static void wifi_task(void *arg)
{
    int backoff_ms = 3000;
    for (;;) {
        EventBits_t b = xEventGroupWaitBits(s_events, BIT_RECONNECT, pdTRUE, pdFALSE, portMAX_DELAY);
        if (!(b & BIT_RECONNECT) || s_manual || s_ap_on) continue; // scanning would disturb the setup AP
        if (s_state == WIFI_ST_CONNECTED) continue;
        if (join_best()) {
            b = xEventGroupWaitBits(s_events, BIT_CONNECTED | BIT_FAILED, pdFALSE, pdFALSE, pdMS_TO_TICKS(15000));
            if (b & BIT_CONNECTED) { backoff_ms = 3000; continue; }
        }
        // Nothing found or failed: try again a bit later
        vTaskDelay(pdMS_TO_TICKS(backoff_ms));
        if (backoff_ms < 30000) backoff_ms += 3000;
        if (!s_manual && !s_ap_on && s_state != WIFI_ST_CONNECTED) xEventGroupSetBits(s_events, BIT_RECONNECT);
    }
}

static void time_sync_start(void)
{
    // Swedish time for the clock app (D-035)
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
    tzset();
    esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "pool.ntp.org");
    esp_sntp_init();
}

void wifi_start(void)
{
    s_events = xEventGroupCreate();
    s_scan_lock = xSemaphoreCreateMutex();
    migrate_single_network();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    s_netif = esp_netif_create_default_wifi_sta();
    esp_netif_set_hostname(s_netif, "prylen");
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    esp_wifi_set_storage(WIFI_STORAGE_RAM);
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL);
    esp_wifi_set_mode(WIFI_MODE_STA);
    s_state = net_count() ? WIFI_ST_CONNECTING : WIFI_ST_NO_CONFIG;
    xTaskCreate(wifi_task, "wifi_join", 4096, NULL, 4, NULL);
    esp_wifi_start();
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
    time_sync_start();
}

wifi_state_t wifi_get_state(void) { return s_state; }

// Try a new network now; on success it is saved (or updated) in the list
bool wifi_connect_new(const char *ssid, const char *pass, int timeout_ms)
{
    s_manual = true;
    esp_wifi_disconnect();
    vTaskDelay(pdMS_TO_TICKS(200));
    apply_config(ssid, pass);
    xEventGroupClearBits(s_events, BIT_CONNECTED | BIT_FAILED);
    s_state = WIFI_ST_CONNECTING;
    esp_wifi_connect();
    EventBits_t b = xEventGroupWaitBits(s_events, BIT_CONNECTED, pdFALSE, pdFALSE, pdMS_TO_TICKS(timeout_ms));
    bool ok = b & BIT_CONNECTED;
    if (ok) net_save(ssid, pass);
    else esp_wifi_disconnect();
    s_manual = false;
    if (!ok) xEventGroupSetBits(s_events, BIT_RECONNECT); // back to the saved networks
    return ok;
}

bool wifi_forget(const char *ssid)
{
    int i = net_find(ssid);
    if (i < 0) return false;
    char k[8];
    key(k, i, 's'); settings_erase(k);
    key(k, i, 'p'); settings_erase(k);
    key(k, i, 't'); settings_erase(k);
    if (!strcmp(s_current, ssid)) esp_wifi_disconnect(); // joins another saved one
    if (!net_count()) s_state = WIFI_ST_NO_CONFIG;
    return true;
}

int wifi_saved(char names[][33], int max)
{
    char s[33], p[65];
    int n = 0;
    for (int i = 0; i < MAX_NETS && n < max; i++)
        if (net_get(i, s, sizeof(s), p, sizeof(p))) strlcpy(names[n++], s, 33);
    return n;
}

void wifi_get_ip(char *out, size_t len)
{
    esp_netif_ip_info_t ip;
    if (s_state == WIFI_ST_CONNECTED && esp_netif_get_ip_info(s_netif, &ip) == ESP_OK)
        snprintf(out, len, IPSTR, IP2STR(&ip.ip));
    else
        strlcpy(out, "-", len);
}

// The network in use, or "-"
void wifi_get_ssid(char *out, size_t len)
{
    strlcpy(out, s_current[0] ? s_current : "-", len);
}

int wifi_scan(wifi_scan_cb_t cb, void *arg)
{
    xSemaphoreTake(s_scan_lock, portMAX_DELAY);
    bool was_manual = s_manual;
    s_manual = true; // keep the join task quiet while Improv scans
    if (s_state == WIFI_ST_CONNECTING) esp_wifi_disconnect();
    wifi_scan_config_t sc = {.show_hidden = false};
    esp_err_t err = esp_wifi_scan_start(&sc, true);
    int n = 0;
    if (err == ESP_OK) {
        uint16_t count = 20;
        wifi_ap_record_t *recs = calloc(count, sizeof(*recs));
        if (recs && esp_wifi_scan_get_ap_records(&count, recs) == ESP_OK) {
            for (int i = 0; i < count; i++) {
                if (!recs[i].ssid[0]) continue;
                bool dup = false;
                for (int j = 0; j < i; j++)
                    if (!strcmp((char *)recs[i].ssid, (char *)recs[j].ssid)) dup = true;
                if (dup) continue;
                cb((char *)recs[i].ssid, recs[i].rssi, recs[i].authmode != WIFI_AUTH_OPEN, arg);
                n++;
            }
        }
        free(recs);
    } else {
        ESP_LOGW(TAG, "scan failed: %s", esp_err_to_name(err));
    }
    s_manual = was_manual;
    xSemaphoreGive(s_scan_lock);
    if (s_state != WIFI_ST_CONNECTED) xEventGroupSetBits(s_events, BIT_RECONNECT);
    return n;
}

// ---- setup access point (F-048) ----
// The device opens its own WPA2 network so a phone can add Wi-Fi without a cable.
// While it runs, the join loop is paused: its scans would make the phone drop off.
bool wifi_ap_start(const char *ssid, const char *pass)
{
    if (s_ap_on) return true;
    if (!s_ap_netif) s_ap_netif = esp_netif_create_default_wifi_ap();
    s_ap_on = true;
    s_ap_clients = 0;
    if (s_state == WIFI_ST_CONNECTING) esp_wifi_disconnect(); // stop a pending join
    wifi_config_t cfg = {0};
    strlcpy((char *)cfg.ap.ssid, ssid, sizeof(cfg.ap.ssid));
    cfg.ap.ssid_len = strlen(ssid);
    strlcpy((char *)cfg.ap.password, pass, sizeof(cfg.ap.password));
    cfg.ap.authmode = WIFI_AUTH_WPA2_PSK;
    cfg.ap.max_connection = 2;
    cfg.ap.channel = 1;
    cfg.ap.pmf_cfg.required = false;
    esp_err_t err = esp_wifi_set_mode(WIFI_MODE_APSTA);
    if (err == ESP_OK) err = esp_wifi_set_config(WIFI_IF_AP, &cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "AP start failed: %s", esp_err_to_name(err));
        esp_wifi_set_mode(WIFI_MODE_STA);
        s_ap_on = false;
        return false;
    }
    ESP_LOGI(TAG, "setup AP %s started", ssid);
    return true;
}

void wifi_ap_stop(void)
{
    if (!s_ap_on) return;
    esp_wifi_set_mode(WIFI_MODE_STA);
    s_ap_on = false;
    s_ap_clients = 0;
    ESP_LOGI(TAG, "setup AP stopped");
    if (s_state != WIFI_ST_CONNECTED) xEventGroupSetBits(s_events, BIT_RECONNECT);
}

int wifi_ap_clients(void) { return s_ap_clients; }
