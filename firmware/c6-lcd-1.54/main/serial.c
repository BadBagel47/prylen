// USB serial protocol: Improv Wi-Fi (used by ESP Web Tools) plus simple
// "prylen ..." text commands used by the install page's settings panel.
// Values only travel between Chrome and the device over the USB cable.
#include <string.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_system.h"
#include "esp_log.h"
#include "mbedtls/base64.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "cJSON.h"
#include "app.h"

static const char *TAG = "serial";

// ---- output helpers ----
static void out(const void *data, size_t len)
{
    usb_serial_jtag_write_bytes(data, len, pdMS_TO_TICKS(200));
}

static void outln(const char *s)
{
    out(s, strlen(s));
    out("\r\n", 2);
}

// ---- Improv serial ----
enum { IMP_CURRENT_STATE = 1, IMP_ERROR_STATE = 2, IMP_RPC = 3, IMP_RPC_RESULT = 4 };
enum { IMP_STATE_AUTHORIZED = 2, IMP_STATE_PROVISIONING = 3, IMP_STATE_PROVISIONED = 4 };
enum { IMP_ERR_NONE = 0, IMP_ERR_INVALID = 1, IMP_ERR_UNKNOWN_CMD = 2, IMP_ERR_CONNECT = 3 };
enum { CMD_WIFI = 1, CMD_STATE = 2, CMD_INFO = 3, CMD_SCAN = 4 };

static void improv_send(uint8_t type, const uint8_t *data, uint8_t len)
{
    uint8_t buf[9 + 256 + 2];
    memcpy(buf, "IMPROV", 6);
    buf[6] = 1; // version
    buf[7] = type;
    buf[8] = len;
    memcpy(buf + 9, data, len);
    uint8_t sum = 0;
    for (int i = 0; i < 9 + len; i++) sum += buf[i];
    buf[9 + len] = sum;
    buf[10 + len] = '\n';
    out(buf, 11 + len);
}

static void improv_state(uint8_t st) { improv_send(IMP_CURRENT_STATE, &st, 1); }
static void improv_error(uint8_t e) { improv_send(IMP_ERROR_STATE, &e, 1); }

// RPC result: command, total length, then length-prefixed strings
static void improv_result(uint8_t cmd, const char **strs, int n)
{
    uint8_t data[250];
    int p = 2;
    for (int i = 0; i < n; i++) {
        int l = strlen(strs[i]);
        if (p + 1 + l > (int)sizeof(data)) break;
        data[p++] = l;
        memcpy(data + p, strs[i], l);
        p += l;
    }
    data[0] = cmd;
    data[1] = p - 2;
    improv_send(IMP_RPC_RESULT, data, p);
}

static void scan_cb(const char *ssid, int rssi, bool secure, void *arg)
{
    char r[8];
    snprintf(r, sizeof(r), "%d", rssi);
    const char *s[3] = {ssid, r, secure ? "YES" : "NO"};
    improv_result(CMD_SCAN, s, 3);
}

static void improv_handle(const uint8_t *d, int len)
{
    if (len < 2) { improv_error(IMP_ERR_INVALID); return; }
    uint8_t cmd = d[0];
    switch (cmd) {
    case CMD_WIFI: {
        int p = 2;
        if (p >= len) { improv_error(IMP_ERR_INVALID); return; }
        int sl = d[p++];
        if (p + sl >= len + 1 || sl > 32) { improv_error(IMP_ERR_INVALID); return; }
        char ssid[33] = {0}, pass[65] = {0};
        memcpy(ssid, d + p, sl); p += sl;
        int pl = p < len ? d[p++] : 0;
        if (pl > 64 || p + pl > len) { improv_error(IMP_ERR_INVALID); return; }
        memcpy(pass, d + p, pl);
        improv_state(IMP_STATE_PROVISIONING);
        ui_set_alert("Ansluter till wifi…");
        if (wifi_connect_new(ssid, pass, 20000)) {
            improv_state(IMP_STATE_PROVISIONED);
            improv_result(CMD_WIFI, NULL, 0);
            ui_set_alert("Wifi klart!");
        } else {
            improv_error(IMP_ERR_CONNECT);
            improv_state(IMP_STATE_AUTHORIZED);
            ui_set_alert("Kunde inte ansluta till wifi");
        }
        break;
    }
    case CMD_STATE:
        improv_state(wifi_get_state() == WIFI_ST_CONNECTED ? IMP_STATE_PROVISIONED : IMP_STATE_AUTHORIZED);
        if (wifi_get_state() == WIFI_ST_CONNECTED) improv_result(CMD_STATE, NULL, 0);
        break;
    case CMD_INFO: {
        const char *s[4] = {"Prylen", app_version(), "ESP32-C6", "Prylen"};
        improv_result(CMD_INFO, s, 4);
        break;
    }
    case CMD_SCAN:
        wifi_scan(scan_cb, NULL);
        improv_result(CMD_SCAN, NULL, 0);
        break;
    default:
        improv_error(IMP_ERR_UNKNOWN_CMD);
    }
}

// ---- prylen text commands ----
static bool b64dec(const char *in, char *out, size_t outlen)
{
    size_t n = 0;
    if (mbedtls_base64_decode((unsigned char *)out, outlen - 1, &n, (const unsigned char *)in, strlen(in)) != 0) return false;
    out[n] = 0;
    return true;
}

static void cmd_info(void)
{
    char ssid[33], ip[16], server[128], key[130];
    wifi_get_ssid(ssid, sizeof(ssid));
    wifi_get_ip(ip, sizeof(ip));
    settings_get_str("server_url", server, sizeof(server));
    bool has_key = settings_get_str("device_key", key, sizeof(key));
    memset(key, 0, sizeof(key));
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "name", "prylen");
    cJSON_AddStringToObject(j, "board", "c6-lcd-1.54");
    cJSON_AddStringToObject(j, "version", app_version());
    cJSON_AddStringToObject(j, "wifi", wifi_get_state() == WIFI_ST_CONNECTED ? "connected" :
                            wifi_get_state() == WIFI_ST_CONNECTING ? "connecting" : "none");
    cJSON_AddStringToObject(j, "ssid", ssid);
    cJSON_AddStringToObject(j, "ip", ip);
    cJSON_AddStringToObject(j, "server", server);
    cJSON_AddBoolToObject(j, "key", has_key);
    cJSON_AddNumberToObject(j, "battery", power_battery_level());
    cJSON_AddNumberToObject(j, "battery_v", (int)(power_voltage() * 1000) / 1000.0);
    cJSON_AddBoolToObject(j, "charging", !power_on_battery());
    cJSON_AddNumberToObject(j, "drain_per_hour", (int)(power_drain_per_hour() * 10) / 10.0);
    char nets[5][33];
    int nn = wifi_saved(nets, 5);
    cJSON *arr = cJSON_AddArrayToObject(j, "networks");
    for (int i = 0; i < nn; i++) cJSON_AddItemToArray(arr, cJSON_CreateString(nets[i]));
    cJSON_AddStringToObject(j, "restart", restart_reason());
    char *s = cJSON_PrintUnformatted(j);
    out("prylen ok ", 10);
    outln(s);
    cJSON_free(s);
    cJSON_Delete(j);
}

// D-065: "prylen check" asks the server whether it answers and accepts the device key.
// POST /say with an empty text costs nothing: the key is checked first, then the
// empty text is refused (400). Runs in its own task, TLS needs more stack.
static volatile bool s_checking;
static void check_task(void *arg)
{
    char server[128], key[130], url[160], auth[150];
    const char *res = "ok";
    if (wifi_get_state() != WIFI_ST_CONNECTED) res = "no-wifi";
    else if (!settings_get_str("server_url", server, sizeof(server))) res = "no-server";
    else if (!settings_get_str("device_key", key, sizeof(key))) res = "no-key";
    else if (voice_busy() || !net_take(true, 8000)) res = "busy";
    else {
        bricks_suspend(); // one TLS connection at a time
        snprintf(url, sizeof(url), "%s/say", server);
        snprintf(auth, sizeof(auth), "Bearer %s", key);
        esp_http_client_config_t cfg = {
            .url = url, .method = HTTP_METHOD_POST, .crt_bundle_attach = esp_crt_bundle_attach,
            .timeout_ms = 10000, .buffer_size = 1024, .buffer_size_tx = 1024, .keep_alive_enable = false,
        };
        esp_http_client_handle_t c = esp_http_client_init(&cfg);
        esp_http_client_set_header(c, "Authorization", auth);
        esp_http_client_set_header(c, "Content-Type", "application/json");
        memset(auth, 0, sizeof(auth));
        const char *body = "{\"text\":\"\"}";
        int status = -1;
        if (esp_http_client_open(c, strlen(body)) == ESP_OK && esp_http_client_write(c, body, strlen(body)) > 0) {
            esp_http_client_fetch_headers(c);
            status = esp_http_client_get_status_code(c);
        }
        esp_http_client_cleanup(c);
        net_give();
        res = status == 400 ? "ok" : status == 401 ? "bad-key" : status == 500 ? "server-keys" :
              status == 403 ? "blocked" : status < 0 ? "unreachable" : "server-error";
    }
    memset(key, 0, sizeof(key));
    char line[64];
    snprintf(line, sizeof(line), "prylen ok check %s", res);
    outln(line);
    s_checking = false;
    vTaskDelete(NULL);
}

static void handle_line(char *line)
{
    if (strncmp(line, "prylen ", 7) != 0) return;
    char *args = line + 7;
    char *cmd = strtok(args, " ");
    if (!cmd) return;
    if (!strcmp(cmd, "info")) {
        cmd_info();
    } else if (!strcmp(cmd, "wifi")) {
        char *a = strtok(NULL, " "), *b = strtok(NULL, " ");
        char ssid[33], pass[65] = "";
        if (!a || !b64dec(a, ssid, sizeof(ssid)) || (b && strcmp(b, "-") && !b64dec(b, pass, sizeof(pass)))) {
            outln("prylen err bad-args");
            return;
        }
        ui_set_alert("Ansluter till wifi…");
        if (wifi_connect_new(ssid, pass, 20000)) { outln("prylen ok wifi"); ui_set_alert("Wifi klart!"); }
        else { outln("prylen err wifi-connect"); ui_set_alert("Kunde inte ansluta till wifi"); }
    } else if (!strcmp(cmd, "wifidel")) {
        char *a = strtok(NULL, " ");
        char ssid[33];
        if (!a || !b64dec(a, ssid, sizeof(ssid))) { outln("prylen err bad-args"); return; }
        outln(wifi_forget(ssid) ? "prylen ok wifidel" : "prylen err not-found");
    } else if (!strcmp(cmd, "server")) {
        char *a = strtok(NULL, " ");
        if (!a || strncmp(a, "https://", 8) || strlen(a) > 120) { outln("prylen err bad-url"); return; }
        size_t l = strlen(a);
        while (l > 8 && a[l - 1] == '/') a[--l] = 0;
        settings_set_str("server_url", a);
        outln("prylen ok server");
    } else if (!strcmp(cmd, "key")) {
        char *a = strtok(NULL, " ");
        if (!a || strlen(a) < 32 || strlen(a) > 128) { outln("prylen err bad-key"); return; }
        settings_set_str("device_key", a);
        outln("prylen ok key");
    } else if (!strcmp(cmd, "check")) {
        if (s_checking) { outln("prylen err busy"); return; }
        s_checking = true;
        if (xTaskCreate(check_task, "check", 6144, NULL, 4, NULL) != pdPASS) { s_checking = false; outln("prylen err busy"); }
    } else if (!strcmp(cmd, "reboot")) {
        outln("prylen ok reboot");
        vTaskDelay(pdMS_TO_TICKS(300));
        esp_restart();
    } else {
        outln("prylen err unknown");
    }
}

static void serial_task(void *arg)
{
    static uint8_t rx[64];
    static uint8_t imp[9 + 256 + 1];
    static char line[400];
    int ip = 0, lp = 0;
    for (;;) {
        int n = usb_serial_jtag_read_bytes(rx, sizeof(rx), portMAX_DELAY);
        for (int i = 0; i < n; i++) {
            uint8_t c = rx[i];
            // Improv framing
            if (ip < 6) {
                if (c == "IMPROV"[ip]) imp[ip++] = c;
                else ip = (c == 'I') ? (imp[0] = c, 1) : 0;
            } else {
                imp[ip++] = c;
                if (ip >= 9 && ip == 9 + imp[8] + 1) {
                    uint8_t sum = 0;
                    for (int k = 0; k < ip - 1; k++) sum += imp[k];
                    if (imp[6] == 1 && imp[7] == IMP_RPC) {
                        if (sum == imp[ip - 1]) improv_handle(imp + 9, imp[8]);
                        else improv_error(IMP_ERR_INVALID);
                    }
                    ip = 0;
                } else if (ip >= (int)sizeof(imp)) ip = 0;
            }
            // Text lines
            if (c == '\n' || c == '\r') {
                if (lp > 0) { line[lp] = 0; handle_line(line); lp = 0; }
            } else if (lp < (int)sizeof(line) - 1 && c >= 0x20 && c < 0x7f) {
                line[lp++] = c;
            } else if (c >= 0x7f || (c < 0x20 && c != '\t')) {
                lp = 0; // binary data: drop the line
            }
        }
    }
}

void serial_start(void)
{
    usb_serial_jtag_driver_config_t cfg = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    cfg.rx_buffer_size = 1024;
    cfg.tx_buffer_size = 1024;
    if (usb_serial_jtag_driver_install(&cfg) != ESP_OK) {
        ESP_LOGE(TAG, "driver install failed");
        return;
    }
    usb_serial_jtag_vfs_use_driver();
    xTaskCreate(serial_task, "serial", 4096, NULL, 4, NULL);
}
