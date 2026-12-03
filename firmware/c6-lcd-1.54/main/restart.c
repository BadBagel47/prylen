// F-038: remember why the device last restarted, and keep restarts quiet
// unless the owner switched the device on.
#include <stdio.h>
#include <string.h>
#include "esp_system.h"
#include "esp_log.h"
#include "app.h"

static char s_reason[64] = "-";
static bool s_quiet = true;
static int s_unexpected;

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
        case ESP_RST_BROWNOUT: strlcpy(s_reason, "strömavbrott", sizeof(s_reason)); unexpected = true; break;
        case ESP_RST_PANIC:
        case ESP_RST_INT_WDT:
        case ESP_RST_TASK_WDT:
        case ESP_RST_WDT: strlcpy(s_reason, "fel i programmet", sizeof(s_reason)); unexpected = true; break;
        default: snprintf(s_reason, sizeof(s_reason), "okänd (%d)", (int)r); break;
        }
        if (unexpected) settings_set_int("unexp_cnt", ++s_unexpected);
    }
    ESP_LOGI("restart", "reason: %s, unexpected so far: %d", s_reason, s_unexpected);
}

const char *restart_reason(void) { return s_reason; }
bool restart_quiet(void) { return s_quiet; }
int restart_unexpected_count(void) { return s_unexpected; }

// Called right before restarting into a freshly installed update
void restart_mark_update(const char *version) { settings_set_str("ota_mark", version); }
