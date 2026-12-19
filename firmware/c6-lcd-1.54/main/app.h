// Shared declarations for the prylen firmware modules.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "driver/i2c_master.h"

#define PRYLEN_OTA_URL "https://badbagel47.github.io/prylen/firmware/c6-lcd-1.54/ota.json"

// settings.c – values stored in NVS on the device, never in the repo
void settings_init(void);
bool settings_get_str(const char *key, char *out, size_t len);
bool settings_set_str(const char *key, const char *value);
int settings_get_int(const char *key, int def);
void settings_set_int(const char *key, int value);
void settings_erase(const char *key);

// restart.c (F-038)
void restart_init(void);
const char *restart_reason(void);
bool restart_quiet(void);        // true unless the device was switched on
int restart_unexpected_count(void);
const char *restart_unexpected_info(void); // B-050: when and how, or ""
void restart_reset_count(void);
void restart_mark_update(const char *version);

// wifi.c
typedef enum { WIFI_ST_NO_CONFIG, WIFI_ST_CONNECTING, WIFI_ST_CONNECTED } wifi_state_t;
void wifi_start(void);
wifi_state_t wifi_get_state(void);
bool wifi_connect_new(const char *ssid, const char *pass, int timeout_ms);
void wifi_get_ip(char *out, size_t len);
void wifi_get_ssid(char *out, size_t len);   // network in use, or "-"
bool wifi_forget(const char *ssid);          // F-034
int wifi_saved(char names[][33], int max);   // F-034: saved network names
typedef void (*wifi_scan_cb_t)(const char *ssid, int rssi, bool secure, void *arg);
int wifi_scan(wifi_scan_cb_t cb, void *arg);
bool wifi_ap_start(const char *ssid, const char *pass); // F-048: setup access point
void wifi_ap_stop(void);
int wifi_ap_clients(void);

// setup.c (F-048): Wi-Fi setup from a phone
bool setup_start(void);              // opens the access point, DNS and web page
void setup_stop(void);
bool setup_active(void);
void setup_get_ap(char *ssid, size_t sl, char *pass, size_t pl);
const char *setup_message(bool *ok); // latest result for the screen, or NULL; ok = connected


// serial.c – Improv Wi-Fi + own settings commands over USB
void serial_start(void);

// audio.c
void audio_init(i2c_master_bus_handle_t bus);
int audio_read(int16_t *buf, size_t bytes);
int audio_write(const int16_t *buf, size_t bytes);
void audio_mic_enable(bool on);
void audio_mic_power(bool on);         // F-070: reference counted; the mic chip sleeps when unused
void audio_speaker_enable(bool on);
void audio_set_volume(int vol);   // 0..100
int audio_get_volume(void);
int audio_level(const int16_t *buf, size_t samples); // 0..100
void audio_beep(int freq, int ms);     // non-blocking
typedef enum { EARCON_LISTEN, EARCON_GOT, EARCON_ERROR, EARCON_WIFI_OK, EARCON_WIFI_LOST, EARCON_TICK,
               EARCON_SHAKE, EARCON_WARN, EARCON_REMIND, EARCON_COUNT } earcon_t;
void audio_earcon(earcon_t e);         // D-065: short motifs, non-blocking
void audio_normalize(int16_t *buf, size_t samples);
int audio_robot_get(void);              // F-055: 0 off, 1 on (vocoder)
void audio_robot_set(int level);
void audio_robot_reset(void);
void audio_robot_process(int16_t *buf, size_t samples);
void audio_robot_stats(int *peak_in, uint32_t *knee); // B-069: since the last reset

// face.c
typedef enum {
    EMO_NEUTRAL, EMO_HAPPY, EMO_SAD, EMO_ANGRY, EMO_SURPRISED, EMO_CURIOUS,
    EMO_THINKING, EMO_SLEEPY, EMO_LISTENING, EMO_COUNT
} emotion_t;
void face_create(void *parent);   // lv_obj_t *
void face_set_emotion(emotion_t e);
emotion_t face_emotion_from_name(const char *name);
void face_set_talk_level(int level); // 0..100
void face_set_searching(bool on);     // F-033
void face_set_style(int style);
int face_get_style(void);
int face_style_count(void);
uint32_t face_style_color(int style); // D-065: the accent colour follows the face
const char *face_style_name(int style);

// ui.c
void ui_init(void);
void ui_set_status(const char *text);      // thread safe; hidden when text is turned off
void ui_set_alert(const char *text);       // always shown, also when text is turned off (F-024)
void ui_next_screen(void);
bool ui_audio_test_active(void);
void ui_set_mic_level(int level);
void ui_activity(void);
bool ui_screen_dark(void);
void display_panel_sleep(bool sleep);  // F-070          // D-065: backlight off, nothing needs drawing
void ui_show_face(void);

// orient.c (F-023)
void orient_start(i2c_master_bus_handle_t bus);
void orient_set_auto(bool on);
bool orient_get_auto(void);
void orient_calibrate(void);
bool orient_calibrating(void);      // B-063
void orient_set_shake(bool on);      // F-057: detect shakes (oracle app)
int orient_shake_count(void);

// voice.c
void voice_init(void);
void voice_button(bool pressed);
bool voice_busy(void);
int voice_history_count(void);       // conversation memory for "Senaste svar" (F-046)
bool voice_history_item(int i, char *u, size_t un, char *b, size_t bn); // 0 = newest
float voice_speak_progress(void);
void voice_play_stats_text(char *out, size_t n); // B-069: gaps and robot-voice load in the last reply
bool voice_say(const char *text);    // F-057: read a short text aloud via the server
bool voice_get_compare(void);        // F-054: also send recordings to Whisper for comparison
void voice_set_compare(bool on);
bool voice_history_compare(int i, char *out, size_t n);    // 0..1 while speaking, -1 otherwise
int voice_get_choice(void);          // F-029: 0 manlig 1, 1 manlig 2, 2 kvinnlig
void voice_set_choice(int choice);
bool voice_get_web_search(void);     // F-031
void voice_set_web_search(bool on);

// audiotest.c
void audiotest_button(bool pressed);
void audiotest_start(void);
void audiotest_stop(void);

// ota.c
void ota_start(void);
void ota_check_now(void);
const char *app_version(void);

// usage.c (F-044)
void usage_add_claude(int micro_usd);
void usage_set_voice(const char *v);
void usage_text(char *buf, size_t n);

// power.c
void power_start(void);
int power_battery_level(void);
bool power_on_battery(void);
void power_boot_check(void);         // B-050: sleep again while the battery is empty
void power_sleep_empty(float volt, bool tell);
bool power_last_diag(float *volt, bool *usb, uint32_t *uptime_s, int64_t *when);
float power_voltage(void);           // smoothed battery voltage, 0 = unknown
float power_drain_per_hour(void);    // percent per hour on battery, 0 = not known yet
int power_estimate_wait_min(void);   // minutes until an estimate, 0 = ready, -1 = on USB

// bricks.c (F-014): game summaries from Bricks, forwarded by the Worker
#define BRICKS_MAX_PLAYERS 4
typedef enum { BRICKS_COUNTDOWN, BRICKS_PLAYING, BRICKS_PAUSED, BRICKS_OVER, BRICKS_LEFT } bricks_status_t;
typedef struct { char name[16]; int score, height; bool out, me, has_color; uint32_t color; } bricks_player_t;
typedef struct {
    bool match, duel;
    bricks_status_t status;
    int score, level, lines;           // solo
    char hold, next[3];                // solo: piece letters I O T S Z J L, 0 for none
    int nplayers, winner;              // match: winner index, -1 draw, -2 not decided
    long long at_ms;                   // when Bricks sent it (ms since epoch), 0 if unknown
    bool colors;                       // F-068: the game's piece colours, in the order I O T S Z J L
    uint32_t fill[7], ring[7];         // ring is used where ring_mask has the piece's bit
    uint8_t ring_mask;
    bricks_player_t players[BRICKS_MAX_PLAYERS];
} bricks_state_t;
void bricks_start(void);
void bricks_suspend(void);           // close the connection before a voice turn
bool bricks_enabled(void);
void bricks_set_enabled(bool on);
bool bricks_token(char *out, size_t n);
void bricks_link(char *out, size_t n);
void bricks_pair(void);
bool bricks_pairing(void);
void bricks_status_text(char *out, size_t n); // F-014: a line for "Om prylen"
const char *bricks_pair_message(void);
bool bricks_get(bricks_state_t *out, uint32_t *seq, int64_t *age_ms);
// bricks_ui.c (F-014)
void *bricks_view_create(void *scr);  // lv_obj_t *
void bricks_view_update(const bricks_state_t *v);
void bricks_view_forget(void);

// reminders.c (F-053): reminders and timers kept on the device
#define REMINDERS_MAX 8
typedef struct { long long at; char text[64]; } reminder_t; // unix seconds, what to say
void reminders_init(void);
void reminders_add(long long at, const char *text);
void reminders_remove(long long at, const char *text);
void reminders_remove_index(int i);
int reminders_get(reminder_t *out, int max);  // sorted by time
char *reminders_header(void);                // base64 JSON for the Worker; caller frees
bool reminders_due(reminder_t *out);         // pops one that is due
void reminders_apply(const char *json);      // 'M' frame from the Worker

// clips.c (D-065): pre-recorded lines in flash, and the shared network lock
void clips_start(void);
int clips_find(const char *text, int *len);   // slot for this text in the current voice, or -1
bool clips_read(int slot, int offset, void *buf, int n);
bool clips_busy(void);                       // a line is being downloaded
int clips_oracle_count(void);
const char *clips_oracle(int i);
bool net_take(bool urgent, int wait_ms);     // one TLS connection at a time
void net_give(void);
