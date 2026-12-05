// F-038: remember why the device last restarted, and keep restarts quiet
// unless the owner switched the device on.
#include <stdio.h>
#include <string.h>
#include "esp_system.h"
#include "esp_log.h"
#include <time.h>
#include "app.h"

static char s_reason[64] = "-";
static bool s_quiet = true;
static int s_unexpected;
static char s_info[96];

void restart_init(void)
{
    char ver[32];
    esp_reset_reason_t r = esp_reset_reason();
    s_unexpected = settings_get_int("unexp_cnt", 0);
    if (settings_get_str("ota_mark", ver, sizeof(ver))) {
        snprintf(s_reason, sizeof(s_reason), "uppdatering till %s", ver);
        settings_erase("ota_mark");
        s_quiet = true;
    } else {
        bool unexpected = false;
        switch (r) {
        case ESP_RST_POWERON: strlcpy(s_reason, "påslagning", sizeof(s_reason)); s_quiet = false; break;
        case ESP_RST_SW: strlcpy(s_reason, "omstart", sizeof(s_reason)); break;
        case ESP_RST_USB: strlcpy(s_reason, "via USB", sizeof(s_reason)); break;
        case ESP_RST_DEEPSLEEP: strlcpy(s_reason, "vaknade efter tomt batteri", sizeof(s_reason)); break;
        case ESP_RST_BROWNOUT: strlcpy(s_reason, "strömavbrott", sizeof(s_reason)); unexpected = true; break;
        case ESP_RST_PANIC:
        case ESP_RST_INT_WDT:
        case ESP_RST_TASK_WDT:
        case ESP_RST_WDT: strlcpy(s_reason, "fel i programmet", sizeof(s_reason)); unexpected = true; break;
        default: snprintf(s_reason, sizeof(s_reason), "okänd (%d)", (int)r); break;
        }
        if (unexpected) {
            settings_set_int("unexp_cnt", ++s_unexpected);
            // B-050: what the device knew just before (kept in memory that survives a restart)
            float v; bool usb; uint32_t up; int64_t when;
            char info[96];
            int n = snprintf(info, sizeof(info), "%s", s_reason);
            if (power_last_diag(&v, &usb, &up, &when)) {
                if (when > 0) {
                    time_t t = (time_t)when;
                    struct tm tm;
                    localtime_r(&t, &tm);
                    n += snprintf(info + n, sizeof(info) - n, " %04d-%02d-%02d %02d:%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min);
                }
                int mv = (int)(v * 1000 + 0.5f);
                n += snprintf(info + n, sizeof(info) - n, ", %d,%02d V, %s, efter ", mv / 1000, (mv % 1000) / 10,
                              usb ? "laddare" : "batteri");
                if (up >= 3600) snprintf(info + n, sizeof(info) - n, "%u h %u min", (unsigned)(up / 3600), (unsigned)(up / 60 % 60));
                else snprintf(info + n, sizeof(info) - n, "%u min", (unsigned)(up / 60));
            }
            settings_set_str("unexp_info", info);
        }
    }
    ESP_LOGI("restart", "reason: %s, unexpected so far: %d", s_reason, s_unexpected);
}

const char *restart_reason(void) { return s_reason; }

const char *restart_unexpected_info(void)
{
    if (!settings_get_str("unexp_info", s_info, sizeof(s_info))) s_info[0] = 0;
    return s_info;
}

void restart_reset_count(void)
{
    s_unexpected = 0;
    settings_set_int("unexp_cnt", 0);
    settings_erase("unexp_info");
}
bool restart_quiet(void) { return s_quiet; }
int restart_unexpected_count(void) { return s_unexpected; }

// Called right before restarting into a freshly installed update
void restart_mark_update(const char *version) { settings_set_str("ota_mark", version); }
