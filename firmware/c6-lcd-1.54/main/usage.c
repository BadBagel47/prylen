// Used quota (F-044). The Worker sends the estimated Claude cost of each turn
// (X-Cost-Usd-Micro) and the ElevenLabs subscription usage (X-Voice-Usage).
// The Claude cost is summed per calendar month on the device.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "app.h"

static const char *MONTHS[] = {"januari", "februari", "mars", "april", "maj", "juni",
                                "juli", "augusti", "september", "oktober", "november", "december"};

// Current month as yyyymm, or 0 before the clock is set
static int this_month(void)
{
    time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);
    if (t.tm_year + 1900 < 2026) return 0;
    return (t.tm_year + 1900) * 100 + t.tm_mon + 1;
}

void usage_add_claude(int micro_usd)
{
    if (micro_usd <= 0) return;
    int m = this_month();
    int stored = settings_get_int("cost_mon", 0);
    int sum = settings_get_int("cost_usd", 0);
    if (m && m != stored) { sum = 0; settings_set_int("cost_mon", m); }
    sum += micro_usd;
    settings_set_int("cost_usd", sum);
}

// "used/limit/reset_unix"
void usage_set_voice(const char *v)
{
    long used = 0, limit = 0, reset = 0;
    if (sscanf(v, "%ld/%ld/%ld", &used, &limit, &reset) < 2 || limit <= 0) return;
    // Only write what changed (saves flash wear)
    if (settings_get_int("el_used", -1) != (int)used) settings_set_int("el_used", (int)used);
    if (settings_get_int("el_limit", 0) != (int)limit) settings_set_int("el_limit", (int)limit);
    if (settings_get_int("el_reset", 0) != (int)reset) settings_set_int("el_reset", (int)reset);
}

static void thousands(char *out, size_t n, long v)
{
    if (v >= 1000000) snprintf(out, n, "%ld %03ld %03ld", v / 1000000, v / 1000 % 1000, v % 1000);
    else if (v >= 1000) snprintf(out, n, "%ld %03ld", v / 1000, v % 1000);
    else snprintf(out, n, "%ld", v);
}

void usage_text(char *buf, size_t n)
{
    int m = this_month();
    int stored = settings_get_int("cost_mon", 0);
    int micro = settings_get_int("cost_usd", 0);
    if (m && m != stored) micro = 0; // a new month has begun
    int shown = m ? m : stored;
    int cents = (micro + 5000) / 10000;
    int len;
    if (shown)
        len = snprintf(buf, n, "Claude: cirka %d,%02d $ i %s\n", cents / 100, cents % 100, MONTHS[(shown % 100 - 1) % 12]);
    else
        len = snprintf(buf, n, "Claude: cirka %d,%02d $\n", cents / 100, cents % 100);
    if (len < 0 || (size_t)len >= n) return;

    int used = settings_get_int("el_used", -1), limit = settings_get_int("el_limit", 0);
    if (used < 0 || limit <= 0) {
        snprintf(buf + len, n - len, "ElevenLabs: visas efter nästa samtal");
        return;
    }
    char u[16], l[16];
    thousands(u, sizeof(u), used);
    thousands(l, sizeof(l), limit);
    int pct = (int)((long long)used * 100 / limit);
    time_t reset = (time_t)settings_get_int("el_reset", 0);
    if (reset > 0) {
        struct tm t;
        localtime_r(&reset, &t);
        snprintf(buf + len, n - len, "ElevenLabs: %s av %s tecken (%d %%), nollställs %d %s",
                 u, l, pct, t.tm_mday, MONTHS[t.tm_mon % 12]);
    } else {
        snprintf(buf + len, n - len, "ElevenLabs: %s av %s tecken (%d %%)", u, l, pct);
    }
}
