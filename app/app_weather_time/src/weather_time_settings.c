#include "weather_time_settings_internal.h"

#include <string.h>

#include "json_utils.h"

#define WEATHER_TIME_CONFIG_PATH "/data/weather_time.json"

static bool wt_valid_code(uint32_t code)
{
    return code >= 100000U && code <= 999999U;
}

static bool wt_single_line(const char *text, size_t capacity)
{
    return memchr(text, '\0', capacity) != NULL && strpbrk(text, "\r\n") == NULL;
}

static void wt_import_legacy_city(const cJSON *doc, weather_time_settings_t *out)
{
    static const struct {
        const char *key;
        uint32_t code;
        const char *name;
    } cities[] = {
        {"shenzhen", 440300U, "深圳市"},
        {"guangzhou", 440100U, "广州市"},
        {"beijing", 110000U, "北京市"},
        {"shanghai", 310000U, "上海市"},
        {"chengdu", 510100U, "成都市"},
        {"hangzhou", 330100U, "杭州市"},
    };
    const cJSON *city = cJSON_GetObjectItemCaseSensitive(doc, "city");

    if (!cJSON_IsString(city)) {
        return;
    }
    for (size_t i = 0; i < sizeof(cities) / sizeof(cities[0]); ++i) {
        if (strcmp(city->valuestring, cities[i].key) == 0) {
            out->area_code = cities[i].code;
            strcpy(out->area_name, cities[i].name);
            return;
        }
    }
}

bool weather_time_get_settings(weather_time_settings_t *out)
{
    if (out == NULL) {
        return false;
    }
    memset(out, 0, sizeof(*out));

    cJSON *doc = json_load(WEATHER_TIME_CONFIG_PATH);
    if (doc == NULL) {
        return false;
    }
    const cJSON *code = cJSON_GetObjectItemCaseSensitive(doc, "area_code");
    const cJSON *name = cJSON_GetObjectItemCaseSensitive(doc, "area_name");

    if (code == NULL) {
        wt_import_legacy_city(doc, out);
    } else if (cJSON_IsNumber(code) && code->valuedouble == code->valueint &&
               wt_valid_code((uint32_t)code->valueint) &&
               cJSON_IsString(name) && name->valuestring[0] != '\0' &&
               strlen(name->valuestring) < sizeof(out->area_name) &&
               strpbrk(name->valuestring, "\r\n") == NULL) {
        out->area_code = (uint32_t)code->valueint;
        strcpy(out->area_name, name->valuestring);
    }
    json_release(doc);
    return true;
}

bool weather_time_save_settings(const weather_time_settings_t *settings)
{
    if (settings == NULL ||
        !wt_single_line(settings->area_name, sizeof(settings->area_name)) ||
        (settings->area_code != 0U && (!wt_valid_code(settings->area_code) || settings->area_name[0] == '\0'))) {
        return false;
    }

    cJSON *doc = cJSON_CreateObject();
    bool ok = doc != NULL &&
              cJSON_AddNumberToObject(doc, "area_code", settings->area_code) != NULL &&
              cJSON_AddStringToObject(doc, "area_name", settings->area_code ? settings->area_name : "") != NULL &&
              json_save(WEATHER_TIME_CONFIG_PATH, doc) == 0;
    json_release(doc);
    return ok;
}
