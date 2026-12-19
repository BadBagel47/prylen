// Reminders and timers (F-053). Claude adds and removes them with a tool on the
// Worker; the Worker tells the device in the reply stream ('M' frames), and the
// device keeps them in NVS and fires them on its own clock, also without Wi-Fi.
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "mbedtls/base64.h"
#include "cJSON.h"
#include "app.h"

static reminder_t s_list[REMINDERS_MAX];
static int s_n;
static SemaphoreHandle_t s_mtx;

static int cmp(const void *a, const void *b)
{
    long long x = ((const reminder_t *)a)->at, y = ((const reminder_t *)b)->at;
    return x < y ? -1 : x > y;
}

static void save(void)
{
    cJSON *arr = cJSON_CreateArray();
    for (int i = 0; i < s_n; i++) {
        cJSON *r = cJSON_CreateArray();
        cJSON_AddItemToArray(r, cJSON_CreateNumber((double)s_list[i].at));
        cJSON_AddItemToArray(r, cJSON_CreateString(s_list[i].text));
        cJSON_AddItemToArray(arr, r);
    }
    char *js = cJSON_PrintUnformatted(arr);
    cJSON_Delete(arr);
    if (js) { settings_set_str("rmd", js); cJSON_free(js); }
}

static void load(void)
{
    static char buf[900];
    s_n = 0;
    if (!settings_get_str("rmd", buf, sizeof(buf))) return;
    cJSON *arr = cJSON_Parse(buf);
    for (int i = 0; cJSON_IsArray(arr) && i < cJSON_GetArraySize(arr) && s_n < REMINDERS_MAX; i++) {
        cJSON *r = cJSON_GetArrayItem(arr, i);
        cJSON *at = cJSON_GetArrayItem(r, 0), *tx = cJSON_GetArrayItem(r, 1);
        if (!cJSON_IsNumber(at) || !cJSON_IsString(tx)) continue;
        s_list[s_n].at = (long long)at->valuedouble;
        strlcpy(s_list[s_n].text, tx->valuestring, sizeof(s_list[0].text));
        s_n++;
    }
    cJSON_Delete(arr);
    qsort(s_list, s_n, sizeof(s_list[0]), cmp);
}

void reminders_init(void)
{
    s_mtx = xSemaphoreCreateMutex();
    load();
}

void reminders_add(long long at, const char *text)
{
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    if (s_n < REMINDERS_MAX) {
        s_list[s_n].at = at;
        strlcpy(s_list[s_n].text, text, sizeof(s_list[0].text));
        s_n++;
        qsort(s_list, s_n, sizeof(s_list[0]), cmp);
        save();
    }
    xSemaphoreGive(s_mtx);
}

// Removes the one with this time and text (the Worker names it exactly)
void reminders_remove(long long at, const char *text)
{
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    for (int i = 0; i < s_n; i++) {
        if (s_list[i].at == at && !strcmp(s_list[i].text, text)) {
            memmove(&s_list[i], &s_list[i + 1], sizeof(s_list[0]) * (s_n - i - 1));
            s_n--;
            save();
            break;
        }
    }
    xSemaphoreGive(s_mtx);
}

void reminders_remove_index(int i)
{
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    if (i >= 0 && i < s_n) {
        memmove(&s_list[i], &s_list[i + 1], sizeof(s_list[0]) * (s_n - i - 1));
        s_n--;
        save();
    }
    xSemaphoreGive(s_mtx);
}

int reminders_get(reminder_t *out, int max)
{
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    int n = s_n < max ? s_n : max;
    memcpy(out, s_list, sizeof(s_list[0]) * n);
    xSemaphoreGive(s_mtx);
    return n;
}

// The list for the Worker: base64(JSON [[at, text], ...]); caller frees
char *reminders_header(void)
{
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    cJSON *arr = cJSON_CreateArray();
    for (int i = 0; i < s_n; i++) {
        cJSON *r = cJSON_CreateArray();
        cJSON_AddItemToArray(r, cJSON_CreateNumber((double)s_list[i].at));
        cJSON_AddItemToArray(r, cJSON_CreateString(s_list[i].text));
        cJSON_AddItemToArray(arr, r);
    }
    xSemaphoreGive(s_mtx);
    char *js = cJSON_PrintUnformatted(arr);
    cJSON_Delete(arr);
    if (!js) return NULL;
    size_t olen = 0, jl = strlen(js), cap = 4 * ((jl + 2) / 3) + 1;
    char *b64 = malloc(cap);
    if (b64 && mbedtls_base64_encode((unsigned char *)b64, cap, &olen, (unsigned char *)js, jl) == 0) b64[olen] = 0;
    else { free(b64); b64 = NULL; }
    cJSON_free(js);
    return b64;
}

// A reminder that is due (and removes it), or false; needs the clock to be set
bool reminders_due(reminder_t *out)
{
    time_t now = time(NULL);
    if (now < 1700000000) return false;
    bool due = false;
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    if (s_n && s_list[0].at <= now) {
        *out = s_list[0];
        memmove(&s_list[0], &s_list[1], sizeof(s_list[0]) * (s_n - 1));
        s_n--;
        save();
        due = true;
    }
    xSemaphoreGive(s_mtx);
    return due;
}

// 'M' frame from the Worker: {"op":"add"|"remove","at":…,"text":"…"}
void reminders_apply(const char *json)
{
    cJSON *j = cJSON_Parse(json);
    const cJSON *op = cJSON_GetObjectItem(j, "op"), *at = cJSON_GetObjectItem(j, "at"), *tx = cJSON_GetObjectItem(j, "text");
    if (cJSON_IsString(op) && cJSON_IsNumber(at) && cJSON_IsString(tx)) {
        if (!strcmp(op->valuestring, "add")) reminders_add((long long)at->valuedouble, tx->valuestring);
        else if (!strcmp(op->valuestring, "remove")) reminders_remove((long long)at->valuedouble, tx->valuestring);
    }
    cJSON_Delete(j);
}
