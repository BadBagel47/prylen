// Voice chain (F-008): hold BOOT, talk, release. Audio is streamed to the
// prylen Worker as raw 16 kHz PCM; the reply comes back as raw PCM and is
// played while it arrives. One TLS connection at a time to save RAM.
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/stream_buffer.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "mbedtls/base64.h"
#include "cJSON.h"
#include "app.h"

static const char *TAG = "voice";

#define MAX_RECORD_MS 20000
#define MIN_RECORD_MS 400
#define MIC_BUF_BYTES (40 * 1024)   // 1.25 s, covers the TLS handshake
#define PLAY_BUF_BYTES (20 * 1024)
#define PLAY_PREFILL (6400)        // 200 ms
#define HISTORY_TURNS 6
#define HISTORY_TIMEOUT_US (5LL * 60 * 1000000)

typedef enum { V_IDLE, V_RECORDING, V_THINKING, V_SPEAKING } vstate_t;
static volatile vstate_t s_state = V_IDLE;
static volatile bool s_btn_down;
static TaskHandle_t s_task, s_mic_task, s_play_task;
static StreamBufferHandle_t s_mic_sb, s_play_sb;
static volatile bool s_mic_on, s_play_done_writing;
// F-040: a BOOT press while speaking stops playback; holding it then starts listening
static volatile bool s_stop;
static volatile int64_t s_press_us;
#define HOLD_TO_LISTEN_MS 400

// Conversation memory kept on the device (short, in RAM only)
static char *s_hist_user[HISTORY_TURNS], *s_hist_bot[HISTORY_TURNS];
static char *s_hist_cmp[HISTORY_TURNS]; // F-054: both transcripts with timings, or NULL
static int s_hist_n;
static int64_t s_hist_time;
static SemaphoreHandle_t s_hist_mtx; // the UI reads the history (F-046)

// Playback progress for scrolling the reply text (F-046)
static volatile uint32_t s_played, s_written, s_expect;
#define SPEECH_CHARS_PER_S 14

// Response headers
static char s_emotion[24];
static char *s_reply, *s_transcript;
static char *s_whisper, *s_whisper_err;
static volatile bool s_streamed; // F-052: the reply comes as frames (header X-Stream: 1)
static int s_stt_ms = -1, s_whisper_ms = -1;

static bool is_busy(void) { return s_state != V_IDLE; }

int voice_get_choice(void) { return settings_get_int("voice", 0); }
void voice_set_choice(int choice) { settings_set_int("voice", choice); }
bool voice_get_web_search(void) { return settings_get_int("web", 1) != 0; }
void voice_set_web_search(bool on) { settings_set_int("web", on); }
bool voice_busy(void) { return is_busy(); }
bool voice_get_compare(void) { return settings_get_int("stt_cmp", 0) != 0; }
void voice_set_compare(bool on) { settings_set_int("stt_cmp", on); }

static void hist_clear(void)
{
    for (int i = 0; i < s_hist_n; i++) { free(s_hist_user[i]); free(s_hist_bot[i]); free(s_hist_cmp[i]); }
    s_hist_n = 0;
}

// Copy at most max bytes without cutting a UTF-8 character in half
static char *utf8_dup(const char *s, size_t max)
{
    size_t n = strnlen(s, max);
    if (n == max) while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
    return strndup(s, n);
}

static void hist_add(const char *u, const char *b, char *cmp)
{
    if (!u || !b || !*u) { free(cmp); return; }
    xSemaphoreTake(s_hist_mtx, portMAX_DELAY);
    if (s_hist_n == HISTORY_TURNS) {
        free(s_hist_user[0]); free(s_hist_bot[0]); free(s_hist_cmp[0]);
        memmove(s_hist_user, s_hist_user + 1, sizeof(char *) * (HISTORY_TURNS - 1));
        memmove(s_hist_bot, s_hist_bot + 1, sizeof(char *) * (HISTORY_TURNS - 1));
        memmove(s_hist_cmp, s_hist_cmp + 1, sizeof(char *) * (HISTORY_TURNS - 1));
        s_hist_n--;
    }
    s_hist_user[s_hist_n] = utf8_dup(u, 600);
    s_hist_bot[s_hist_n] = utf8_dup(b, 1000);
    s_hist_cmp[s_hist_n] = cmp; // takes ownership
    s_hist_n++;
    s_hist_time = esp_timer_get_time();
    xSemaphoreGive(s_hist_mtx);
}

static bool hist_expired(void) { return esp_timer_get_time() - s_hist_time > HISTORY_TIMEOUT_US; }

int voice_history_count(void)
{
    if (!s_hist_mtx) return 0;
    xSemaphoreTake(s_hist_mtx, portMAX_DELAY);
    int n = hist_expired() ? 0 : s_hist_n;
    xSemaphoreGive(s_hist_mtx);
    return n;
}

// Entry i counted from the newest (0 = latest)
bool voice_history_item(int i, char *u, size_t un, char *b, size_t bn)
{
    bool ok = false;
    if (!s_hist_mtx) return false;
    xSemaphoreTake(s_hist_mtx, portMAX_DELAY);
    if (!hist_expired() && i >= 0 && i < s_hist_n) {
        strlcpy(u, s_hist_user[s_hist_n - 1 - i], un);
        strlcpy(b, s_hist_bot[s_hist_n - 1 - i], bn);
        ok = true;
    }
    xSemaphoreGive(s_hist_mtx);
    return ok;
}

// F-054: the compare text for entry i (0 = newest), if the comparison was on
bool voice_history_compare(int i, char *out, size_t n)
{
    bool ok = false;
    if (!s_hist_mtx) return false;
    xSemaphoreTake(s_hist_mtx, portMAX_DELAY);
    if (!hist_expired() && i >= 0 && i < s_hist_n && s_hist_cmp[s_hist_n - 1 - i]) {
        strlcpy(out, s_hist_cmp[s_hist_n - 1 - i], n);
        ok = true;
    }
    xSemaphoreGive(s_hist_mtx);
    return ok;
}

// 0..1 while speaking, -1 otherwise
float voice_speak_progress(void)
{
    if (s_state != V_SPEAKING) return -1;
    uint32_t total = s_play_done_writing ? s_written : (s_expect > s_written ? s_expect : s_written);
    if (!total) return 0;
    float p = (float)s_played / total;
    return p > 1 ? 1 : p;
}

// History as base64(JSON [[user, assistant], ...]), kept under ~2.5 kB
static char *hist_header(void)
{
    xSemaphoreTake(s_hist_mtx, portMAX_DELAY);
    if (hist_expired()) hist_clear();
    if (!s_hist_n) { xSemaphoreGive(s_hist_mtx); return NULL; }
    int start = 0;
    char *json = NULL;
    for (;;) {
        cJSON *arr = cJSON_CreateArray();
        for (int i = start; i < s_hist_n; i++) {
            cJSON *pair = cJSON_CreateArray();
            cJSON_AddItemToArray(pair, cJSON_CreateString(s_hist_user[i]));
            cJSON_AddItemToArray(pair, cJSON_CreateString(s_hist_bot[i]));
            cJSON_AddItemToArray(arr, pair);
        }
        json = cJSON_PrintUnformatted(arr);
        cJSON_Delete(arr);
        if (!json || strlen(json) < 1800 || start >= s_hist_n - 1) break;
        cJSON_free(json);
        json = NULL;
        start++;
    }
    xSemaphoreGive(s_hist_mtx);
    if (!json) return NULL;
    size_t olen = 0, jl = strlen(json);
    size_t cap = 4 * ((jl + 2) / 3) + 1;
    char *b64 = malloc(cap);
    if (b64 && mbedtls_base64_encode((unsigned char *)b64, cap, &olen, (unsigned char *)json, jl) == 0) b64[olen] = 0;
    else { free(b64); b64 = NULL; }
    cJSON_free(json);
    return b64;
}

static char *url_decode(const char *s)
{
    size_t n = strlen(s);
    char *o = malloc(n + 1), *p = o;
    if (!o) return NULL;
    for (size_t i = 0; i < n; i++) {
        if (s[i] == '%' && i + 2 < n + 1 && isxdigit((int)s[i + 1]) && isxdigit((int)s[i + 2])) {
            char h[3] = {s[i + 1], s[i + 2], 0};
            *p++ = (char)strtol(h, NULL, 16);
            i += 2;
        } else *p++ = s[i];
    }
    *p = 0;
    return o;
}

static esp_err_t http_event(esp_http_client_event_t *e)
{
    if (e->event_id == HTTP_EVENT_ON_HEADER) {
        if (!strcasecmp(e->header_key, "x-emotion")) strlcpy(s_emotion, e->header_value, sizeof(s_emotion));
        else if (!strcasecmp(e->header_key, "x-reply")) { free(s_reply); s_reply = url_decode(e->header_value); }
        else if (!strcasecmp(e->header_key, "x-transcript")) { free(s_transcript); s_transcript = url_decode(e->header_value); }
        else if (!strcasecmp(e->header_key, "x-cost-usd-micro")) usage_add_claude(atoi(e->header_value));
        else if (!strcasecmp(e->header_key, "x-voice-usage")) usage_set_voice(e->header_value);
        else if (!strcasecmp(e->header_key, "x-stream")) s_streamed = !strcmp(e->header_value, "1");
        else if (!strcasecmp(e->header_key, "x-stt-ms")) s_stt_ms = atoi(e->header_value);
        else if (!strcasecmp(e->header_key, "x-whisper-ms")) s_whisper_ms = atoi(e->header_value);
        else if (!strcasecmp(e->header_key, "x-whisper")) { free(s_whisper); s_whisper = url_decode(e->header_value); }
        else if (!strcasecmp(e->header_key, "x-whisper-error")) { free(s_whisper_err); s_whisper_err = url_decode(e->header_value); }
    }
    return ESP_OK;
}

// Microphone reader: keeps reading in its own task so I2S never overflows
static void mic_task(void *arg)
{
    int16_t frame[320];
    bool powered = false; // F-070: the mic chip is on only while recording
    for (;;) {
        if (!s_mic_on) {
            if (powered) { audio_mic_power(false); powered = false; }
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            continue;
        }
        if (!powered) { audio_mic_power(true); powered = true; }
        if (audio_read(frame, sizeof(frame)) == 0 && s_mic_on && s_mic_sb) {
            xStreamBufferSend(s_mic_sb, frame, sizeof(frame), 0);
            face_set_talk_level(audio_level(frame, 320) / 2);
        }
    }
}

// B-069: how the last reply played, for "Om prylen": time spent on the robot voice,
// gaps where the speaker ran dry (no new sound in time), and the loudest input
typedef struct { uint32_t audio_ms, robot_us, gaps, gap_ms; int peak_in; uint32_t knee; bool robot; } play_stats_t;
static play_stats_t s_pstats;

void voice_play_stats_text(char *out, size_t n)
{
    play_stats_t p = s_pstats;
    if (!p.audio_ms) { snprintf(out, n, "Uppspelning: inget svar än"); return; }
    int len = snprintf(out, n, "Senaste svar: %u luckor (%u ms)", (unsigned)p.gaps, (unsigned)p.gap_ms);
    if (p.robot && len < (int)n)
        snprintf(out + len, n - len, ", robotrösten %u %% av processorn, nivå in %d %%%s",
                 (unsigned)(p.robot_us / 10 / p.audio_ms), p.peak_in * 100 / 32768, p.knee > 100 ? ", toppar dämpade" : "");
}

// Player: drains the play buffer to the speaker
static void play_task(void *arg)
{
    static int16_t buf[512];
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        play_stats_t st = {.robot = audio_robot_get() != 0};
        int64_t play_end = 0; // when the sound already handed to the speaker runs out
        // Prefill a little to ride out network jitter
        while (xStreamBufferBytesAvailable(s_play_sb) < PLAY_PREFILL && !s_play_done_writing && !s_stop)
            vTaskDelay(pdMS_TO_TICKS(10));
        audio_speaker_enable(true);
        audio_robot_reset();
        size_t carry = 0;
        for (;;) {
            if (s_stop) break;
            size_t n = xStreamBufferReceive(s_play_sb, (uint8_t *)buf + carry, sizeof(buf) - carry, pdMS_TO_TICKS(50));
            n += carry;
            if (n == 0 || n < 2) {
                carry = n;
                if (s_play_done_writing && xStreamBufferIsEmpty(s_play_sb)) break;
                continue;
            }
            size_t even = n & ~1u;
            int64_t t0 = esp_timer_get_time();
            audio_robot_process(buf, even / 2);
            int64_t t1 = esp_timer_get_time();
            st.robot_us += (uint32_t)(t1 - t0);
            face_set_talk_level(audio_level(buf, even / 2));
            if (play_end && t1 > play_end + 3000) { st.gaps++; st.gap_ms += (uint32_t)((t1 - play_end) / 1000); }
            play_end = (play_end > t1 ? play_end : t1) + (int64_t)(even / 2) * 1000000 / 16000;
            st.audio_ms += (uint32_t)(even / 2 / 16);
            audio_write(buf, even);
            s_played += even;
            carry = n - even;
            if (carry) ((uint8_t *)buf)[0] = ((uint8_t *)buf)[even];
        }
        if (st.robot) audio_robot_stats(&st.peak_in, &st.knee);
        if (st.audio_ms > 300) s_pstats = st; // keep the last real reply, not a short chime
        memset(buf, 0, sizeof(buf));
        audio_write(buf, sizeof(buf));
        audio_speaker_enable(false);
        face_set_talk_level(0);
        xTaskNotifyGive(s_task);
    }
}

static int write_chunk(esp_http_client_handle_t c, const void *data, size_t len)
{
    char hdr[12];
    int hl = snprintf(hdr, sizeof(hdr), "%x\r\n", (unsigned)len);
    if (esp_http_client_write(c, hdr, hl) < 0) return -1;
    if (len && esp_http_client_write(c, data, len) < 0) return -1;
    if (esp_http_client_write(c, "\r\n", 2) < 0) return -1;
    return 0;
}

// "ElevenLabs (0,6 s): …\nWhisper (0,4 s): …" from the reply headers, or NULL (F-054)
static char *compare_text(void)
{
    if (s_stt_ms < 0 || !s_transcript) return NULL;
    size_t n = strlen(s_transcript) + (s_whisper ? strlen(s_whisper) : 0) + (s_whisper_err ? strlen(s_whisper_err) : 0) + 80;
    char *t = malloc(n);
    if (!t) return NULL;
    int len = snprintf(t, n, "ElevenLabs (%d,%d s): %s\n", s_stt_ms / 1000, s_stt_ms % 1000 / 100, s_transcript);
    if (s_whisper_err) snprintf(t + len, n - len, "%s", s_whisper_err);
    else snprintf(t + len, n - len, "Whisper (%d,%d s): %s", s_whisper_ms / 1000, s_whisper_ms % 1000 / 100,
                  s_whisper ? s_whisper : "");
    return t;
}

// D-065: play a pre-recorded line from flash; false if it is not stored yet
static bool play_clip(const char *text)
{
    int len, slot = clips_find(text, &len);
    if (slot < 0) return false;
    s_play_sb = xStreamBufferCreate(PLAY_BUF_BYTES, 1);
    if (!s_play_sb) return false;
    vstate_t prev = s_state;
    s_state = V_SPEAKING; // BOOT stops it like a reply
    s_play_done_writing = false;
    s_played = s_written = 0;
    s_expect = len;
    ulTaskNotifyTake(pdTRUE, 0);
    xTaskNotifyGive(s_play_task);
    static uint8_t chunk[1024];
    for (int off = 0; off < len && !s_stop;) {
        int n = len - off > (int)sizeof(chunk) ? (int)sizeof(chunk) : len - off;
        if (!clips_read(slot, off, chunk, n)) break;
        off += n;
        s_written += n;
        size_t w = 0;
        while (w < (size_t)n && !s_stop) w += xStreamBufferSend(s_play_sb, chunk + w, n - w, pdMS_TO_TICKS(1000));
    }
    s_play_done_writing = true;
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10000)); // wait for the player
    vStreamBufferDelete(s_play_sb);
    s_play_sb = NULL;
    s_state = prev;
    return true;
}

// The spoken form of an error shown on the screen, when one is recorded
static const char *spoken_for(const char *msg)
{
    if (!strcmp(msg, "Ingen wifi just nu")) return "Ingen wifi just nu.";
    if (!strcmp(msg, "Kommer inte åt servern") || !strcmp(msg, "Servern svarade inte")) return "Jag når inte servern just nu.";
    return NULL;
}

static void fail(const char *msg)
{
    ESP_LOGW(TAG, "%s", msg);
    face_set_emotion(EMO_SAD);
    ui_set_alert(msg);
    audio_earcon(EARCON_ERROR);
    const char *spoken = spoken_for(msg);
    vTaskDelay(pdMS_TO_TICKS(spoken ? 600 : 3000));
    if (spoken && play_clip(spoken)) vTaskDelay(pdMS_TO_TICKS(1200));
    else if (spoken) vTaskDelay(pdMS_TO_TICKS(2400));
    face_set_emotion(EMO_NEUTRAL);
}

// D-065: one TLS connection at a time; a voice turn makes the clip download give way
static bool s_net_held;
static void net_hold(void) { if (!s_net_held) s_net_held = net_take(true, 8000); }
static void net_release(void) { if (s_net_held) { net_give(); s_net_held = false; } }

// ---- F-052: the reply as frames: 1 byte type, 3 bytes length (big endian), payload ----
// E emotion, R reply text (appended), A audio PCM, C cost, V voice usage, K compare JSON,
// X error message, Z end. Audio starts playing while later sentences are still made.
static bool s_spk_started;
static char s_stream_err[160]; // an error before any audio, reported after the stream closes

static void stream_start_speaking(void)
{
    if (s_spk_started) return;
    s_play_sb = xStreamBufferCreate(PLAY_BUF_BYTES, 1);
    if (!s_play_sb) return;
    s_spk_started = true;
    s_state = V_SPEAKING;
    face_set_emotion(s_emotion[0] ? face_emotion_from_name(s_emotion) : EMO_HAPPY);
    s_play_done_writing = false;
    s_played = s_written = 0;
    ulTaskNotifyTake(pdTRUE, 0);
    xTaskNotifyGive(s_play_task);
}

static void stream_frame(int type, char *p, int n)
{
    p[n] = 0;
    switch (type) {
    case 'E':
        strlcpy(s_emotion, p, sizeof(s_emotion));
        face_set_emotion(face_emotion_from_name(s_emotion)); // the eyes change before the first word
        break;
    case 'R': {
        size_t old = s_reply ? strlen(s_reply) : 0;
        char *nr = realloc(s_reply, old + n + 1);
        if (!nr) break;
        memcpy(nr + old, p, n + 1);
        s_reply = nr;
        ui_set_status(s_reply);
        s_expect = strlen(s_reply) * 32000 / SPEECH_CHARS_PER_S;
        break;
    }
    case 'C': usage_add_claude(atoi(p)); break;
    case 'M': reminders_apply(p); break; // F-053
    case 'V': usage_set_voice(p); break;
    case 'K': {
        cJSON *j = cJSON_Parse(p);
        const cJSON *a = cJSON_GetObjectItem(j, "sttMs"), *b = cJSON_GetObjectItem(j, "whisperMs");
        const cJSON *w = cJSON_GetObjectItem(j, "whisper"), *e = cJSON_GetObjectItem(j, "error");
        if (cJSON_IsNumber(a)) s_stt_ms = a->valueint;
        if (cJSON_IsNumber(b)) s_whisper_ms = b->valueint;
        if (cJSON_IsString(w)) { free(s_whisper); s_whisper = strdup(w->valuestring); }
        if (cJSON_IsString(e)) { free(s_whisper_err); s_whisper_err = strdup(e->valuestring); }
        cJSON_Delete(j);
        break;
    }
    case 'X':
        if (s_spk_started) ui_set_alert(p);
        else strlcpy(s_stream_err, p, sizeof(s_stream_err));
        break;
    default: break;
    }
}

static void speak_stream(esp_http_client_handle_t c)
{
    static uint8_t buf[1280];
    static char small[1100];
    uint8_t hdr[4];
    int hn = 0, type = 0, sn = 0;
    uint32_t left = 0;
    bool in_frame = false;
    s_spk_started = false;
    s_stream_err[0] = 0;
    for (;;) {
        if (s_stop) break;
        int r = esp_http_client_read(c, (char *)buf, sizeof(buf));
        if (r <= 0) break;
        for (int i = 0; i < r;) {
            if (!in_frame) {
                hdr[hn++] = buf[i++];
                if (hn < 4) continue;
                hn = 0;
                type = hdr[0];
                left = ((uint32_t)hdr[1] << 16) | ((uint32_t)hdr[2] << 8) | hdr[3];
                sn = 0;
                in_frame = left > 0;
                if (!in_frame) stream_frame(type, small, 0);
                continue;
            }
            int take = (int)(left < (uint32_t)(r - i) ? left : (uint32_t)(r - i));
            if (type == 'A') {
                stream_start_speaking();
                if (s_play_sb) {
                    s_written += take;
                    size_t off = 0;
                    while (off < (size_t)take && !s_stop)
                        off += xStreamBufferSend(s_play_sb, buf + i + off, take - off, pdMS_TO_TICKS(1000));
                }
            } else {
                int room = (int)sizeof(small) - 1 - sn;
                int cp = take < room ? take : room;
                if (cp > 0) { memcpy(small + sn, buf + i, cp); sn += cp; }
            }
            i += take;
            left -= take;
            if (left == 0) {
                in_frame = false;
                if (type != 'A') stream_frame(type, small, sn);
            }
        }
    }
    esp_http_client_cleanup(c);
    if (s_spk_started) {
        s_play_done_writing = true;
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(60000)); // wait for the player
        vStreamBufferDelete(s_play_sb);
        s_play_sb = NULL;
    }
    if (s_reply) hist_add(s_transcript, s_reply, compare_text());
    s_state = V_IDLE;
    if (!s_spk_started && s_stream_err[0] && !s_stop) { fail(s_stream_err); return; }
    if (s_stop) { face_set_emotion(EMO_NEUTRAL); ui_set_status(NULL); return; }
    vTaskDelay(pdMS_TO_TICKS(1500));
    if (!is_busy()) { face_set_emotion(EMO_NEUTRAL); ui_set_status(NULL); }
}

static void run_once(void)
{
    char url[160], server[128], key[130], auth[150];
    if (wifi_get_state() != WIFI_ST_CONNECTED) { fail("Ingen wifi just nu"); return; }
    if (!settings_get_str("server_url", server, sizeof(server)) || !settings_get_str("device_key", key, sizeof(key))) {
        fail("Servern är inte inställd – se installationssidan");
        return;
    }
    snprintf(url, sizeof(url), "%s/talk", server);
    snprintf(auth, sizeof(auth), "Bearer %s", key);
    memset(key, 0, sizeof(key));

    // Start listening at once; the TLS handshake happens meanwhile
    bricks_suspend(); // F-014: free the Bricks connection's memory first
    s_state = V_RECORDING;
    face_set_emotion(EMO_LISTENING);
    ui_set_status("Lyssnar…");
    audio_earcon(EARCON_LISTEN); // D-065: I am listening
    s_streamed = false;
    s_mic_sb = xStreamBufferCreate(MIC_BUF_BYTES, 1);
    if (!s_mic_sb) { s_state = V_IDLE; fail("För lite minne"); return; }
    s_mic_on = true;
    xTaskNotifyGive(s_mic_task);
    int64_t t0 = esp_timer_get_time();

    s_emotion[0] = 0;
    free(s_reply); s_reply = NULL;
    free(s_transcript); s_transcript = NULL;
    free(s_whisper); s_whisper = NULL;
    free(s_whisper_err); s_whisper_err = NULL;
    s_stt_ms = s_whisper_ms = -1;
    char *hist = hist_header();
    esp_http_client_config_t cfg = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 30000,
        .buffer_size = 4096,
        .buffer_size_tx = 3072,
        .event_handler = http_event,
        .keep_alive_enable = false,
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    esp_http_client_set_header(c, "Authorization", auth);
    esp_http_client_set_header(c, "Content-Type", "audio/L16;rate=16000;channels=1");
    esp_http_client_set_header(c, "X-Prylen-Version", app_version());
    esp_http_client_set_header(c, "X-Stream", "1"); // F-052: speak sentence by sentence
    char vbuf[4];
    snprintf(vbuf, sizeof(vbuf), "%d", voice_get_choice());
    esp_http_client_set_header(c, "X-Voice", vbuf);
    esp_http_client_set_header(c, "X-Web-Search", voice_get_web_search() ? "1" : "0");
    if (voice_get_compare()) esp_http_client_set_header(c, "X-Compare-Stt", "1");
    if (hist) esp_http_client_set_header(c, "X-History", hist);
    char *rem = reminders_header(); // F-053: lets Claude see and change the reminders
    if (rem) esp_http_client_set_header(c, "X-Reminders", rem);
    memset(auth, 0, sizeof(auth));
    net_hold(); // the mic keeps recording while a clip download gives way
    esp_err_t err = esp_http_client_open(c, -1);
    free(hist);
    free(rem);
    bool ok = err == ESP_OK;
    static uint8_t chunk[1280];
    if (!ok) {
        // D-065: say so at once instead of recording until the button is released
        ESP_LOGW(TAG, "open failed: %s", esp_err_to_name(err));
        s_mic_on = false;
        vTaskDelay(pdMS_TO_TICKS(60));
        vStreamBufferDelete(s_mic_sb);
        s_mic_sb = NULL;
        face_set_talk_level(0);
        esp_http_client_cleanup(c);
        s_state = V_IDLE;
        fail("Kommer inte åt servern");
        return;
    }

    // Stream microphone audio while the button is held
    size_t sent = 0;
    for (;;) {
        bool limit = esp_timer_get_time() - t0 > MAX_RECORD_MS * 1000LL;
        if ((!s_btn_down || limit) && s_mic_on) s_mic_on = false;
        size_t n = xStreamBufferReceive(s_mic_sb, chunk, sizeof(chunk), pdMS_TO_TICKS(60));
        if (n && ok) {
            if (write_chunk(c, chunk, n) < 0) { ok = false; ESP_LOGW(TAG, "write failed"); }
            sent += n;
        }
        if (!s_mic_on && xStreamBufferIsEmpty(s_mic_sb)) break;
    }
    face_set_talk_level(0);
    vTaskDelay(pdMS_TO_TICKS(30)); // let the mic task leave the buffer
    vStreamBufferDelete(s_mic_sb);
    s_mic_sb = NULL;
    int64_t dur_ms = (esp_timer_get_time() - t0) / 1000;
    if (dur_ms < MIN_RECORD_MS || sent < 16 * MIN_RECORD_MS) {
        esp_http_client_cleanup(c);
        s_state = V_IDLE;
        face_set_emotion(EMO_NEUTRAL);
        ui_set_alert("Håll in knappen medan du pratar");
        play_clip("Håll in knappen medan du pratar.");
        return;
    }
    if (!ok) {
        esp_http_client_cleanup(c);
        s_state = V_IDLE;
        fail("Kommer inte åt servern");
        return;
    }
    write_chunk(c, NULL, 0); // final zero-length chunk ends the body: "0\r\n\r\n"
    audio_earcon(EARCON_GOT); // D-065: got it

    s_state = V_THINKING;
    face_set_emotion(EMO_THINKING);
    ui_set_status("Tänker…");
    int64_t cl = esp_http_client_fetch_headers(c);
    int status = esp_http_client_get_status_code(c);
    ESP_LOGI(TAG, "status %d, len %lld, heap %u", status, cl, (unsigned)esp_get_free_heap_size());
    if (s_stop) { // D-065: BOOT pressed while thinking cancels the turn
        esp_http_client_cleanup(c);
        s_state = V_IDLE;
        face_set_emotion(EMO_NEUTRAL);
        ui_set_status(NULL);
        return;
    }
    if (status != 200) {
        char body[200] = {0};
        esp_http_client_read(c, body, sizeof(body) - 1);
        esp_http_client_cleanup(c);
        s_state = V_IDLE;
        cJSON *j = cJSON_Parse(body);
        const cJSON *m = j ? cJSON_GetObjectItem(j, "message") : NULL;
        char msg[160];
        if (cJSON_IsString(m)) strlcpy(msg, m->valuestring, sizeof(msg));
        else if (status == 401) strlcpy(msg, "Prylnyckeln stämmer inte med servern", sizeof(msg));
        else if (status <= 0) strlcpy(msg, "Servern svarade inte", sizeof(msg));
        else snprintf(msg, sizeof(msg), "Serverfel (%d)", status);
        cJSON_Delete(j);
        fail(msg);
        return;
    }

    if (s_streamed) { speak_stream(c); return; }

    // Speak: stream body into the player (older servers)
    s_state = V_SPEAKING;
    face_set_emotion(s_emotion[0] ? face_emotion_from_name(s_emotion) : EMO_HAPPY);
    ui_set_status(s_reply ? s_reply : "");
    s_play_sb = xStreamBufferCreate(PLAY_BUF_BYTES, 1);
    if (!s_play_sb) { esp_http_client_cleanup(c); s_state = V_IDLE; fail("För lite minne"); return; }
    s_play_done_writing = false;
    s_played = s_written = 0;
    s_expect = s_reply ? strlen(s_reply) * 32000 / SPEECH_CHARS_PER_S : 0;
    ulTaskNotifyTake(pdTRUE, 0);
    xTaskNotifyGive(s_play_task);
    for (;;) {
        int r = esp_http_client_read(c, (char *)chunk, sizeof(chunk));
        if (r <= 0 || s_stop) break;
        s_written += r;
        size_t off = 0;
        while (off < (size_t)r && !s_stop) off += xStreamBufferSend(s_play_sb, chunk + off, r - off, pdMS_TO_TICKS(1000));
    }
    s_play_done_writing = true;
    esp_http_client_cleanup(c);
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(60000)); // wait for the player
    vStreamBufferDelete(s_play_sb);
    s_play_sb = NULL;
    hist_add(s_transcript, s_reply, compare_text());
    s_state = V_IDLE;
    if (s_stop) { face_set_emotion(EMO_NEUTRAL); ui_set_status(NULL); return; }
    vTaskDelay(pdMS_TO_TICKS(1500));
    if (!is_busy()) { face_set_emotion(EMO_NEUTRAL); ui_set_status(NULL); }
}

// ---- F-057: read a short text aloud (the oracle's answer) via POST /say ----
static char s_say[256];
static volatile bool s_say_pending;

static void say_once(void)
{
    char url[160], server[128], key[130], auth[150];
    if (play_clip(s_say)) return; // D-065: stored in flash, plays at once and without Wi-Fi
    if (wifi_get_state() != WIFI_ST_CONNECTED) return;
    if (!settings_get_str("server_url", server, sizeof(server)) || !settings_get_str("device_key", key, sizeof(key))) return;
    bricks_suspend(); // F-014: one TLS connection at a time
    net_hold();
    snprintf(url, sizeof(url), "%s/say", server);
    snprintf(auth, sizeof(auth), "Bearer %s", key);
    memset(key, 0, sizeof(key));
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "text", s_say);
    cJSON_AddNumberToObject(j, "voice", voice_get_choice());
    char *body = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    if (!body) return;
    esp_http_client_config_t cfg = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 15000,
        .buffer_size = 2048,
        .buffer_size_tx = 1024,
        .keep_alive_enable = false,
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    esp_http_client_set_header(c, "Authorization", auth);
    esp_http_client_set_header(c, "Content-Type", "application/json");
    memset(auth, 0, sizeof(auth));
    int len = strlen(body);
    bool ok = esp_http_client_open(c, len) == ESP_OK && esp_http_client_write(c, body, len) == len;
    cJSON_free(body);
    if (ok) { esp_http_client_fetch_headers(c); ok = esp_http_client_get_status_code(c) == 200; }
    if (!ok) { ESP_LOGW(TAG, "say failed"); esp_http_client_cleanup(c); return; }

    s_state = V_SPEAKING;
    s_play_sb = xStreamBufferCreate(PLAY_BUF_BYTES, 1);
    if (!s_play_sb) { esp_http_client_cleanup(c); s_state = V_IDLE; return; }
    s_play_done_writing = false;
    s_played = s_written = 0;
    s_expect = strlen(s_say) * 32000 / SPEECH_CHARS_PER_S;
    ulTaskNotifyTake(pdTRUE, 0);
    xTaskNotifyGive(s_play_task);
    static uint8_t chunk[1024];
    for (;;) {
        int r = esp_http_client_read(c, (char *)chunk, sizeof(chunk));
        if (r <= 0 || s_stop) break;
        s_written += r;
        size_t off = 0;
        while (off < (size_t)r && !s_stop) off += xStreamBufferSend(s_play_sb, chunk + off, r - off, pdMS_TO_TICKS(1000));
    }
    s_play_done_writing = true;
    esp_http_client_cleanup(c);
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(30000)); // wait for the player
    vStreamBufferDelete(s_play_sb);
    s_play_sb = NULL;
    s_state = V_IDLE;
}

bool voice_say(const char *text)
{
    if (!s_task || is_busy() || s_say_pending || !text || !*text) return false;
    strlcpy(s_say, text, sizeof(s_say));
    s_say_pending = true;
    xTaskNotifyGive(s_task);
    return true;
}

static void voice_task(void *arg)
{
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (s_say_pending) {
            s_say_pending = false;
            say_once(); // BOOT during the oracle's answer works like during a reply (B-062)
            net_release();
        } else {
            if (!s_btn_down) continue;
            run_once();
            net_release();
        }
        // Playback was stopped with BOOT: a quick press only stops it,
        // keeping the button held starts listening again.
        while (s_stop) {
            s_stop = false;
            while (s_btn_down && esp_timer_get_time() - s_press_us < HOLD_TO_LISTEN_MS * 1000LL)
                vTaskDelay(pdMS_TO_TICKS(20));
            if (!s_btn_down) break;
            run_once();
            net_release();
        }
    }
}

void voice_init(void)
{
    s_hist_mtx = xSemaphoreCreateMutex();
    xTaskCreate(voice_task, "voice", 6144, NULL, 5, &s_task);
    xTaskCreate(mic_task, "mic", 3072, NULL, 6, &s_mic_task);
    xTaskCreate(play_task, "play", 3072, NULL, 6, &s_play_task);
}

void voice_button(bool pressed)
{
    s_btn_down = pressed;
    if (!pressed) return;
    s_press_us = esp_timer_get_time();
    if (s_state == V_SPEAKING || s_state == V_THINKING) s_stop = true; // D-065: also while thinking
    else if (!is_busy()) xTaskNotifyGive(s_task);
}
