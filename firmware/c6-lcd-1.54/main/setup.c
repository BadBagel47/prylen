// Wi-Fi setup from a phone (F-048).
// The device opens its own WPA2 network "Prylen-XXXX" with a random password
// that is only shown (as a QR code) on the screen. A tiny DNS server answers
// every name with the device's address, so the phone opens the setup page by
// itself (captive portal). The page lists nearby and saved networks: add one
// with its password, or remove a saved one. Passwords stay on the device.
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "lwip/sockets.h"
#include "app.h"

static const char *TAG = "setup";
#define AP_IP "192.168.4.1"
#define SETUP_TIMEOUT_US (5LL * 60 * 1000000)
#define DONE_CLOSE_US (5LL * 1000000)
#define MAX_SCAN 15

static volatile bool s_active, s_stop_req, s_connecting;
static char s_ap_ssid[20], s_ap_pass[12];
static char s_msg[96];
static volatile bool s_msg_ok, s_has_msg;
static int64_t s_done_at;

typedef struct { char ssid[33]; int rssi; bool secure; } scan_t;
static scan_t s_scan[MAX_SCAN];
static int s_scan_n;

// ---- helpers ----
static void set_msg(bool ok, const char *fmt, const char *arg)
{
    snprintf(s_msg, sizeof(s_msg), fmt, arg);
    s_msg_ok = ok;
    s_has_msg = true;
}

static void scan_cb(const char *ssid, int rssi, bool secure, void *arg)
{
    if (s_scan_n >= MAX_SCAN) return;
    strlcpy(s_scan[s_scan_n].ssid, ssid, sizeof(s_scan[0].ssid));
    s_scan[s_scan_n].rssi = rssi;
    s_scan[s_scan_n].secure = secure;
    s_scan_n++;
}

static void rescan(void)
{
    s_scan_n = 0;
    wifi_scan(scan_cb, NULL);
    // strongest first
    for (int i = 1; i < s_scan_n; i++)
        for (int j = i; j > 0 && s_scan[j].rssi > s_scan[j - 1].rssi; j--) {
            scan_t t = s_scan[j]; s_scan[j] = s_scan[j - 1]; s_scan[j - 1] = t;
        }
}

static void url_decode_inplace(char *s)
{
    char *o = s;
    for (; *s; s++) {
        if (*s == '+') *o++ = ' ';
        else if (*s == '%' && isxdigit((unsigned char)s[1]) && isxdigit((unsigned char)s[2])) {
            char h[3] = {s[1], s[2], 0};
            *o++ = (char)strtol(h, NULL, 16);
            s += 2;
        } else *o++ = *s;
    }
    *o = 0;
}

static bool form_value(const char *body, const char *key, char *out, size_t len)
{
    char raw[200];
    if (httpd_query_key_value(body, key, raw, sizeof(raw)) != ESP_OK) return false;
    url_decode_inplace(raw);
    strlcpy(out, raw, len);
    return true;
}

static int read_body(httpd_req_t *req, char *buf, size_t len)
{
    if (req->content_len >= len) return -1;
    int got = 0;
    while (got < (int)req->content_len) {
        int r = httpd_req_recv(req, buf + got, req->content_len - got);
        if (r <= 0) return -1;
        got += r;
    }
    buf[got] = 0;
    return got;
}

// Send text with HTML escaping
static void send_esc(httpd_req_t *req, const char *s)
{
    char out[48];
    size_t n = 0;
    for (; *s; s++) {
        const char *rep = NULL;
        switch (*s) {
        case '&': rep = "&amp;"; break;
        case '<': rep = "&lt;"; break;
        case '>': rep = "&gt;"; break;
        case '"': rep = "&quot;"; break;
        case '\'': rep = "&#39;"; break;
        }
        size_t need = rep ? strlen(rep) : 1;
        if (n + need >= sizeof(out)) { httpd_resp_send_chunk(req, out, n); n = 0; }
        if (rep) { memcpy(out + n, rep, need); n += need; }
        else out[n++] = *s;
    }
    if (n) httpd_resp_send_chunk(req, out, n);
}

#define SEND(s) httpd_resp_sendstr_chunk(req, s)

static const char *HEAD =
    "<!doctype html><html lang=sv><meta charset=utf-8>"
    "<meta name=viewport content='width=device-width,initial-scale=1'>"
    "<title>Prylen – wifi</title><style>"
    "body{font:17px system-ui,sans-serif;margin:0 auto;max-width:28em;padding:1em;background:#0b1014;color:#d8e2e8}"
    "h1{color:#35e0ff;font-size:1.4em}h2{font-size:1.1em;margin-top:2em}"
    "label{display:block;margin:.9em 0 .3em}"
    "select,input,button{font:inherit;width:100%;box-sizing:border-box;padding:.6em;border-radius:.4em;border:1px solid #3a4a54;background:#1e2a32;color:inherit}"
    "button{background:#35e0ff;color:#002;border:0;margin-top:1em;font-weight:600}"
    ".row{display:flex;gap:.6em;align-items:center;margin:.5em 0}.row span{flex:1}"
    ".row button{width:auto;margin:0;background:#5a2a2a;color:#fff}"
    ".msg{padding:.7em;border-radius:.4em;background:#1e2a32}.ok{background:#164a2c}"
    "a{color:#35e0ff}small{color:#7a8a94}"
    ".chk{display:flex;gap:.5em;align-items:center}.chk input{width:auto;margin:0}"
    ".bad{background:#5a2a2a}</style>";

static void send_page_start(httpd_req_t *req, const char *title)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    SEND(HEAD);
    SEND("<h1>");
    SEND(title);
    SEND("</h1>");
}

// ---- pages ----
static esp_err_t page_root(httpd_req_t *req)
{
    send_page_start(req, "Lägg till wifi");
    if (s_has_msg) {
        SEND(s_msg_ok ? "<p class='msg ok'>" : "<p class=msg>");
        send_esc(req, s_msg);
        SEND("</p>");
    }
    SEND("<form method=post action=/add><label for=s>Nät</label><select id=s name=s>");
    for (int i = 0; i < s_scan_n; i++) {
        char extra[24];
        int r = s_scan[i].rssi;
        snprintf(extra, sizeof(extra), " (%s%s)", r > -60 ? "starkt" : r > -72 ? "bra" : "svagt",
                 s_scan[i].secure ? "" : ", öppet");
        SEND("<option value=\"");
        send_esc(req, s_scan[i].ssid);
        SEND("\">");
        send_esc(req, s_scan[i].ssid);
        SEND(extra);
        SEND("</option>");
    }
    SEND("<option value=''>Annat nät (skriv namnet nedan)</option></select>"
         "<label for=s2>Annat nät</label><input id=s2 name=s2 maxlength=32 autocapitalize=off autocomplete=off "
         "placeholder='Bara om nätet inte finns i listan'>"
         "<label for=p>Lösenord</label><input id=p name=p type=password maxlength=64 autocomplete=off>"
         "<label class=chk><input type=checkbox onclick=\"p.type=this.checked?'text':'password'\"> Visa lösenordet</label>"
         "<button>Anslut</button></form>"
         "<p><a href=/scan>Sök efter nät igen</a></p><h2>Sparade nät</h2>");
    char names[5][33];
    int n = wifi_saved(names, 5);
    if (!n) SEND("<p><small>Inga sparade nät än.</small></p>");
    for (int i = 0; i < n; i++) {
        SEND("<form method=post action=/del class=row><span>");
        send_esc(req, names[i]);
        SEND("</span><input type=hidden name=s value=\"");
        send_esc(req, names[i]);
        SEND("\"><button>Ta bort</button></form>");
    }
    SEND("<p><small>Prylen sparar upp till fem nät och använder det starkaste den hittar. "
         "Lösenorden sparas bara på prylen.</small></p></html>");
    return httpd_resp_send_chunk(req, NULL, 0);
}

static void connect_task(void *arg)
{
    static char ssid[33], pass[65];
    memcpy(ssid, ((char **)arg)[0], sizeof(ssid));
    memcpy(pass, ((char **)arg)[1], sizeof(pass));
    free(((char **)arg)[0]);
    free(((char **)arg)[1]);
    free(arg);
    set_msg(false, "Ansluter till %s…", ssid);
    bool ok = wifi_connect_new(ssid, pass, 20000);
    memset(pass, 0, sizeof(pass));
    if (ok) {
        set_msg(true, "Klart! Ansluten till %s", ssid);
        s_done_at = esp_timer_get_time();
    } else {
        set_msg(false, "%s", "Kunde inte ansluta. Stämmer lösenordet?");
    }
    s_connecting = false;
    vTaskDelete(NULL);
}

static esp_err_t page_add(httpd_req_t *req)
{
    char body[512], ssid[33] = "", pass[65] = "";
    if (read_body(req, body, sizeof(body)) < 0) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Fel");
    form_value(body, "s2", ssid, sizeof(ssid));
    if (!ssid[0]) form_value(body, "s", ssid, sizeof(ssid));
    form_value(body, "p", pass, sizeof(pass));
    memset(body, 0, sizeof(body));
    send_page_start(req, "Ansluter");
    if (!ssid[0]) {
        SEND("<p class=msg>Välj ett nät eller skriv dess namn.</p><p><a href=/>Tillbaka</a></p></html>");
    } else if (s_connecting) {
        SEND("<p class=msg>Prylen håller redan på att ansluta. Vänta en stund.</p><p><a href=/>Tillbaka</a></p></html>");
    } else {
        char **args = malloc(2 * sizeof(char *));
        if (args) { args[0] = calloc(1, 33); args[1] = calloc(1, 65); }
        if (args && args[0] && args[1]) {
            strlcpy(args[0], ssid, 33);
            strlcpy(args[1], pass, 65);
            s_connecting = true;
            if (xTaskCreate(connect_task, "setup_conn", 4096, args, 4, NULL) != pdPASS) {
                s_connecting = false;
                free(args[0]); free(args[1]); free(args);
            }
        }
        // D-065: the result shows up here by itself (the page asks /status every second)
        SEND("<p id=m class=msg>Prylen provar att ansluta till <b>");
        send_esc(req, ssid);
        SEND("</b>…</p><p id=n><small>Det tar upp till 20 sekunder.</small></p>"
             "<p><a href=/>Tillbaka</a></p><script>"
             "var t=setInterval(function(){fetch('/status').then(function(r){return r.json()}).then(function(j){"
             "var m=document.getElementById('m'),n=document.getElementById('n');"
             "if(j.state=='connecting')return;clearInterval(t);m.textContent=j.msg;"
             "if(j.state=='ok'){m.className='msg ok';n.innerHTML='<small>Prylen stänger sitt eget wifi om några sekunder, "
             "och mobilen går tillbaka till ditt vanliga nät. Du kan stänga sidan.</small>'}"
             "else{m.className='msg bad';n.innerHTML='<small>Kontrollera lösenordet och försök igen.</small>'}"
             "}).catch(function(){})},1000);</script></html>");
    }
    memset(pass, 0, sizeof(pass));
    return httpd_resp_send_chunk(req, NULL, 0);
}

static esp_err_t redirect_root(httpd_req_t *req)
{
    httpd_resp_set_status(req, "303 See Other");
    httpd_resp_set_hdr(req, "Location", "http://" AP_IP "/");
    return httpd_resp_send(req, NULL, 0);
}

static esp_err_t page_del(httpd_req_t *req)
{
    char body[200], ssid[33] = "";
    if (read_body(req, body, sizeof(body)) >= 0 && form_value(body, "s", ssid, sizeof(ssid)) && ssid[0]) {
        if (wifi_forget(ssid)) set_msg(true, "%s är borttaget.", ssid);
    }
    return redirect_root(req);
}

static esp_err_t page_scan(httpd_req_t *req)
{
    if (!s_connecting) rescan();
    return redirect_root(req);
}

// D-065: the connection result for the page that waits for it
static esp_err_t page_status(httpd_req_t *req)
{
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    SEND(s_connecting ? "{\"state\":\"connecting\",\"msg\":\"" : s_msg_ok ? "{\"state\":\"ok\",\"msg\":\"" : "{\"state\":\"fail\",\"msg\":\"");
    char out[2 * sizeof(s_msg)];
    size_t n = 0;
    for (const char *c = s_msg; *c && n < sizeof(out) - 2; c++) { // JSON string escaping
        if (*c == '"' || *c == '\\') out[n++] = '\\';
        if ((unsigned char)*c >= 0x20) out[n++] = *c;
    }
    out[n] = 0;
    SEND(out);
    SEND("\"}");
    return httpd_resp_send_chunk(req, NULL, 0);
}

// Every other address (the phone's captive-portal checks) goes to the setup page
static esp_err_t not_found(httpd_req_t *req, httpd_err_code_t err)
{
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://" AP_IP "/");
    return httpd_resp_send(req, NULL, 0);
}

// ---- captive DNS: every A query is answered with the device's address ----
static void dns_task(void *arg)
{
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_port = htons(53), .sin_addr.s_addr = htonl(INADDR_ANY)};
    struct timeval tv = {.tv_sec = 1};
    if (sock < 0 || bind(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        ESP_LOGE(TAG, "dns bind failed");
        if (sock >= 0) close(sock);
        vTaskDelete(NULL);
        return;
    }
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    static uint8_t buf[300];
    while (s_active && !s_stop_req) {
        struct sockaddr_in from;
        socklen_t fl = sizeof(from);
        int n = recvfrom(sock, buf, sizeof(buf) - 16, 0, (struct sockaddr *)&from, &fl);
        if (n < 12) continue;
        // find the end of the question (name, type, class)
        int p = 12;
        while (p < n && buf[p]) p += buf[p] + 1;
        if (p + 5 > n) continue;
        uint16_t qtype = (buf[p + 1] << 8) | buf[p + 2];
        int qend = p + 5;
        buf[2] = 0x81; buf[3] = 0x80;          // response, recursion available, no error
        buf[6] = 0; buf[7] = qtype == 1 ? 1 : 0; // one answer for A queries
        buf[8] = buf[9] = buf[10] = buf[11] = 0;
        int len = qend;
        if (qtype == 1) {
            const uint8_t ans[] = {0xC0, 0x0C, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4, 192, 168, 4, 1};
            memcpy(buf + qend, ans, sizeof(ans));
            len += sizeof(ans);
        }
        sendto(sock, buf, len, 0, (struct sockaddr *)&from, fl);
    }
    close(sock);
    vTaskDelete(NULL);
}

// ---- lifecycle ----
static void setup_task(void *arg)
{
    httpd_handle_t server = NULL;
    rescan(); // before the access point: scanning later would disturb the phone
    if (!wifi_ap_start(s_ap_ssid, s_ap_pass)) {
        set_msg(false, "%s", "Kunde inte starta prylens wifi");
        vTaskDelay(pdMS_TO_TICKS(3000));
        goto done;
    }
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.max_open_sockets = 4;
    cfg.lru_purge_enable = true;
    cfg.stack_size = 6144;
    if (httpd_start(&server, &cfg) == ESP_OK) {
        const httpd_uri_t uris[] = {
            {.uri = "/", .method = HTTP_GET, .handler = page_root},
            {.uri = "/add", .method = HTTP_POST, .handler = page_add},
            {.uri = "/del", .method = HTTP_POST, .handler = page_del},
            {.uri = "/scan", .method = HTTP_GET, .handler = page_scan},
            {.uri = "/status", .method = HTTP_GET, .handler = page_status},
        };
        for (int i = 0; i < 5; i++) httpd_register_uri_handler(server, &uris[i]);
        httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, not_found);
    } else {
        ESP_LOGE(TAG, "http server failed");
    }
    xTaskCreate(dns_task, "setup_dns", 3072, NULL, 4, NULL);

    int64_t start = esp_timer_get_time();
    bool had_wifi = wifi_get_state() == WIFI_ST_CONNECTED;
    while (!s_stop_req) {
        int64_t now = esp_timer_get_time();
        // Wi-Fi set up another way meanwhile (USB from the install page)
        if (!had_wifi && !s_done_at && !s_connecting && wifi_get_state() == WIFI_ST_CONNECTED) {
            set_msg(true, "%s", "Klart! Wifi är anslutet.");
            s_done_at = now;
        }
        if (s_done_at && now - s_done_at > DONE_CLOSE_US) break;
        if (!s_connecting && now - start > SETUP_TIMEOUT_US) break;
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    while (s_connecting) vTaskDelay(pdMS_TO_TICKS(200));
    s_stop_req = true; // ends the DNS task
    if (server) httpd_stop(server);
    vTaskDelay(pdMS_TO_TICKS(1200));
    wifi_ap_stop();
done:
    s_active = false;
    s_stop_req = false;
    vTaskDelete(NULL);
}

bool setup_start(void)
{
    if (s_active) return true;
    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
    snprintf(s_ap_ssid, sizeof(s_ap_ssid), "Prylen-%02X%02X", mac[4], mac[5]);
    static const char alphabet[] = "abcdefghjkmnpqrstuvwxyz23456789";
    for (int i = 0; i < 8; i++) s_ap_pass[i] = alphabet[esp_random() % (sizeof(alphabet) - 1)];
    s_ap_pass[8] = 0;
    s_has_msg = false;
    s_done_at = 0;
    s_stop_req = false;
    s_active = true;
    if (xTaskCreate(setup_task, "setup", 4096, NULL, 4, NULL) != pdPASS) {
        s_active = false;
        return false;
    }
    return true;
}

void setup_stop(void)
{
    if (s_active) s_stop_req = true;
}

bool setup_active(void) { return s_active; }

void setup_get_ap(char *ssid, size_t sl, char *pass, size_t pl)
{
    strlcpy(ssid, s_ap_ssid, sl);
    strlcpy(pass, s_ap_pass, pl);
}

const char *setup_message(bool *ok)
{
    if (!s_has_msg) return NULL;
    if (ok) *ok = s_msg_ok;
    return s_msg;
}
