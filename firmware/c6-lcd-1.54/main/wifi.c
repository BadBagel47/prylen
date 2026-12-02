// Wi-Fi station: credentials come from NVS (set over USB), never from the repo.
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/timers.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_log.h"
#include "app.h"

static const char *TAG = "wifi";
static EventGroupHandle_t s_events;
#define BIT_CONNECTED BIT0
#define BIT_FAILED    BIT1
static volatile wifi_state_t s_state = WIFI_ST_NO_CONFIG;
static volatile bool s_scanning;
static esp_netif_t *s_netif;
static TimerHandle_t s_retry_timer;

static void retry_cb(TimerHandle_t t)
{
    if (s_state != WIFI_ST_CONNECTED && !s_scanning) esp_wifi_connect();
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (s_state == WIFI_ST_CONNECTING) esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t *d = data;
        ESP_LOGW(TAG, "disconnected, reason %d", d->reason);
        xEventGroupClearBits(s_events, BIT_CONNECTED);
        xEventGroupSetBits(s_events, BIT_FAILED);
        if (s_state != WIFI_ST_NO_CONFIG) {
            s_state = WIFI_ST_CONNECTING;
            xTimerStart(s_retry_timer, 0);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *e = data;
        ESP_LOGI(TAG, "got ip " IPSTR, IP2STR(&e->ip_info.ip));
        s_state = WIFI_ST_CONNECTED;
        xEventGroupClearBits(s_events, BIT_FAILED);
        xEventGroupSetBits(s_events, BIT_CONNECTED);
    }
}

static void apply_config(const char *ssid, const char *pass)
{
    wifi_config_t cfg = {0};
    strlcpy((char *)cfg.sta.ssid, ssid, sizeof(cfg.sta.ssid));
    strlcpy((char *)cfg.sta.password, pass, sizeof(cfg.sta.password));
    cfg.sta.threshold.authmode = pass[0] ? WIFI_AUTH_WPA_PSK : WIFI_AUTH_OPEN;
    cfg.sta.pmf_cfg.capable = true;
    esp_wifi_set_config(WIFI_IF_STA, &cfg);
}

void wifi_start(void)
{
    s_events = xEventGroupCreate();
    s_retry_timer = xTimerCreate("wifi_retry", pdMS_TO_TICKS(5000), pdFALSE, NULL, retry_cb);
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
    char ssid[33], pass[65];
    settings_get_str("wifi_pass", pass, sizeof(pass));
    if (settings_get_str("wifi_ssid", ssid, sizeof(ssid))) {
        apply_config(ssid, pass);
        s_state = WIFI_ST_CONNECTING;
    }
    esp_wifi_start();
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
}

wifi_state_t wifi_get_state(void) { return s_state; }

bool wifi_connect_new(const char *ssid, const char *pass, int timeout_ms)
{
    xTimerStop(s_retry_timer, 0);
    s_state = WIFI_ST_NO_CONFIG; // suppress auto-retry while switching
    esp_wifi_disconnect();
    apply_config(ssid, pass);
    xEventGroupClearBits(s_events, BIT_CONNECTED | BIT_FAILED);
    s_state = WIFI_ST_CONNECTING;
    esp_wifi_connect();
    EventBits_t b = xEventGroupWaitBits(s_events, BIT_CONNECTED, pdFALSE, pdFALSE, pdMS_TO_TICKS(timeout_ms));
    if (b & BIT_CONNECTED) {
        settings_set_str("wifi_ssid", ssid);
        settings_set_str("wifi_pass", pass);
        return true;
    }
    // Back to the old network, if any
    char old[33], oldpass[65];
    settings_get_str("wifi_pass", oldpass, sizeof(oldpass));
    if (settings_get_str("wifi_ssid", old, sizeof(old))) {
        apply_config(old, oldpass);
        esp_wifi_disconnect();
        xTimerStart(s_retry_timer, 0);
    } else {
        s_state = WIFI_ST_NO_CONFIG;
        esp_wifi_disconnect();
    }
    return false;
}

void wifi_get_ip(char *out, size_t len)
{
    esp_netif_ip_info_t ip;
    if (s_state == WIFI_ST_CONNECTED && esp_netif_get_ip_info(s_netif, &ip) == ESP_OK)
        snprintf(out, len, IPSTR, IP2STR(&ip.ip));
    else
        strlcpy(out, "-", len);
}

void wifi_get_ssid(char *out, size_t len)
{
    if (!settings_get_str("wifi_ssid", out, len)) strlcpy(out, "-", len);
}

int wifi_scan(wifi_scan_cb_t cb, void *arg)
{
    s_scanning = true;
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
    s_scanning = false;
    if (s_state == WIFI_ST_CONNECTING) esp_wifi_connect();
    return n;
}
