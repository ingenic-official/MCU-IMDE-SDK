#include "weather_time_provider.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>

#include "cJSON.h"
#include "im_config.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"

/* Full JSON commonly exceeds 40 KiB. Only the full request needs the larger buffer. */
#define PROVIDER_RESPONSE_MAX       8192U
#define PROVIDER_FULL_RESPONSE_MAX  (64U * 1024U)
#define PROVIDER_SOCKET_TIMEOUT_SEC 12
#define PROVIDER_JSON_DEPTH_MAX     16U

/* Shared by provider fetches; the service worker calls them serially. */
static char s_http_response[PROVIDER_RESPONSE_MAX];

static bool wttr_fetch(const char *area_name, weather_time_provider_result_t *result);

/* Shared parsing and HTTP helpers. */

static bool parse_measurement(const char *field, const char *unit,
                              bool allow_sign, char *out, size_t out_size)
{
    if (allow_sign && *field == '+') {
        ++field;
        allow_sign = false;
    }

    const char *digits = field + (allow_sign && *field == '-' ? 1U : 0U);
    size_t digit_count = strspn(digits, "0123456789");
    const char *unit_start = digits + digit_count;
    size_t length = (size_t)(unit_start - field);

    if (digit_count == 0U || length >= out_size || strcmp(unit_start, unit) != 0) {
        return false;
    }
    memcpy(out, field, length);
    out[length] = '\0';
    return true;
}

static char *trim_whitespace(char *text)
{
    text += strspn(text, " \t\r\n");
    char *end = text + strlen(text);
    while (end > text && strchr(" \t\r\n", end[-1]) != NULL) {
        *--end = '\0';
    }
    return text;
}

static char *parse_http_body(char *response)
{
    char *header_end = strstr(response, "\r\n\r\n");
    int status = 0;
    if (header_end == NULL || strncmp(response, "HTTP/", 5U) != 0 ||
        sscanf(response, "HTTP/%*u.%*u %d", &status) != 1 ||
        status < 200 || status >= 300) {
        return NULL;
    }
    *header_end = '\0';
    return header_end + 4;
}

static bool encode_url_component(const char *text, char *out, size_t out_size)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t used = 0U;

    if (out_size == 0U) {
        return false;
    }
    for (const unsigned char *p = (const unsigned char *)text; *p != '\0'; ++p) {
        unsigned char c = *p;
        bool safe = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                    (c >= '0' && c <= '9') || c == '-' || c == '_' ||
                    c == '.' || c == '~';
        size_t need = safe ? 1U : 3U;
        if (need >= out_size - used) {
            return false;
        }
        if (safe) {
            out[used++] = (char)c;
        } else {
            out[used++] = '%';
            out[used++] = hex[c >> 4];
            out[used++] = hex[c & 0x0fU];
        }
    }
    out[used] = '\0';
    return true;
}

/* Return a mutable body in the supplied response buffer. */
static char *http_get_body_into(const char *host, const char *port, const char *path,
                                const char *accept,
                                char *response, size_t capacity)
{
    struct addrinfo hints = {0};
    struct addrinfo *addresses = NULL;
    struct addrinfo *address;
    struct timeval timeout = {
        .tv_sec = PROVIDER_SOCKET_TIMEOUT_SEC,
        .tv_usec = 0,
    };
    char request[640];
    size_t request_len;
    size_t received = 0U;
    int fd = -1;
    char *body = NULL;

    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, port, &hints, &addresses) != 0) {
        return NULL;
    }

    for (address = addresses; address != NULL; address = address->ai_next) {
        fd = socket(address->ai_family, address->ai_socktype, address->ai_protocol);
        if (fd < 0) {
            continue;
        }
        (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        (void)setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
        if (connect(fd, address->ai_addr, address->ai_addrlen) == 0) {
            break;
        }
        close(fd);
        fd = -1;
    }
    freeaddrinfo(addresses);
    if (fd < 0) {
        return NULL;
    }

    int formatted = snprintf(request, sizeof(request),
                             "GET %s HTTP/1.0\r\n"
                             "Host: %s\r\n"
                             "User-Agent: weather-time/1.0\r\n"
                             "Accept: %s\r\n"
                             "Accept-Encoding: identity\r\n"
                             "Connection: close\r\n\r\n",
                             path, host, accept);
    if (formatted < 0 || (size_t)formatted >= sizeof(request)) {
        goto done;
    }
    request_len = (size_t)formatted;
    for (size_t sent = 0U; sent < request_len;) {
        int count = send(fd, request + sent, request_len - sent, 0);
        if (count <= 0) {
            goto done;
        }
        sent += (size_t)count;
    }

    while (received + 1U < capacity) {
        const size_t remaining = capacity - received - 1U;
        int count = recv(fd, response + received, remaining, 0);
        if (count == 0) {
            break;
        }
        if (count < 0) {
            if (errno == EINTR) {
                continue;
            }
            goto done;
        }
        received += (size_t)count;
    }
    if (received + 1U >= capacity) {
        goto done;
    }
    response[received] = '\0';
    body = parse_http_body(response);

done:
    close(fd);
    return body;
}

static char *http_get_body(const char *host, const char *port, const char *path,
                           const char *accept)
{
    return http_get_body_into(host, port, path, accept,
                              s_http_response, sizeof(s_http_response));
}

bool weather_time_provider_fetch(uint32_t area_code, const char *area_name,
                                 weather_time_provider_result_t *result)
{
    (void)area_code; /* Locations are looked up by name. */
    *result = (weather_time_provider_result_t){0};
    return wttr_fetch(area_name, result);
}

/* wttr.in source adapter. */

#define WTTR_HOST  "wttr.in"
#define WTTR_PORT  "80"
#if defined(CONFIG_APPLICATION_LANGUAGE_EN)
#define WTTR_LANGUAGE "&lang=en"
#else
#define WTTR_LANGUAGE "&lang=zh-cn"
#endif
#define WTTR_FULL_QUERY "?format=j1&m" WTTR_LANGUAGE
#define WTTR_JSON_QUERY "?format=j2&m" WTTR_LANGUAGE
/* URL-encoded %t|%h|%C, with metric units. */
#define WTTR_TEXT_QUERY "?format=%25t%7C%25h%7C%25C&m" WTTR_LANGUAGE

static bool wttr_build_path(const char *area_name, const char *query,
                            char *path, size_t path_size)
{
    const size_t query_size = strlen(query) + 1U;
    if (area_name == NULL || area_name[0] == '\0' ||
        path_size <= query_size) {
        return false;
    }
    path[0] = '/';
    /* Leave room for the leading slash and the query (replacing the NUL). */
    if (!encode_url_component(area_name, path + 1, path_size - query_size)) {
        return false;
    }
    memcpy(path + strlen(path), query, query_size);
    return true;
}

/* Decode wttr.in's temperature|humidity|description response. */
static bool wttr_parse_body(char *body, weather_time_conditions_t *result)
{
    body = trim_whitespace(body);

    char *humidity = strchr(body, '|');
    if (humidity == NULL) {
        return false;
    }
    *humidity++ = '\0';

    char *description = strchr(humidity, '|');
    if (description == NULL) {
        return false;
    }
    *description++ = '\0';
    size_t description_length = strlen(description);
    if (description_length == 0U || description_length >= sizeof(result->description) ||
        strpbrk(description, "|\r\n") != NULL ||
        !parse_measurement(body, "°C", true, result->temperature, sizeof(result->temperature)) ||
        !parse_measurement(humidity, "%", false, result->humidity, sizeof(result->humidity)) ||
        strtoul(result->humidity, NULL, 10) > 100U) {
        return false;
    }

    memcpy(result->description, description, description_length + 1U);
    return true;
}

static const char *wttr_string(const cJSON *object, const char *key)
{
    return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(object, key));
}

static const char *wttr_description(const cJSON *current, const char *key)
{
    return wttr_string(cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(current, key), 0),
                       "value");
}

static const char *wttr_condition_text(const cJSON *entry)
{
#if !defined(CONFIG_APPLICATION_LANGUAGE_EN)
    const char *text = wttr_description(entry, "lang_zh-cn");
    if (text == NULL || text[0] == '\0') {
        text = wttr_description(entry, "lang_xx");
    }
    if (text != NULL && text[0] != '\0') {
        return text;
    }
#endif
    return wttr_description(entry, "weatherDesc");
}

static int weather_code_value(const cJSON *entry, const char *key)
{
    const char *code = wttr_string(entry, key);
    if (code == NULL || code[0] == '\0' || strlen(code) > 3U ||
        code[strspn(code, "0123456789")] != '\0') {
        return -1;
    }
    return atoi(code);
}

static weather_time_icon_t wttr_icon(const cJSON *entry)
{
    switch (weather_code_value(entry, "weatherCode")) {
    case 113: return WEATHER_ICON_CLEAR;
    case 116: return WEATHER_ICON_PARTLY_CLOUDY;
    case 119: case 122: return WEATHER_ICON_CLOUDY;
    case 143: case 248: case 260: return WEATHER_ICON_FOG;
    case 200: case 386: case 389: case 392: case 395: return WEATHER_ICON_STORM;
    case 179: case 182: case 227: case 230: case 317: case 320:
    case 323: case 326: case 329: case 332: case 335: case 338:
    case 350: case 362: case 365: case 368: case 371: case 374: case 377:
        return WEATHER_ICON_SNOW;
    case 176: case 185: case 263: case 266: case 281: case 284: case 293:
    case 296: case 299: case 302: case 305: case 308: case 311: case 314:
    case 353: case 356: case 359:
        return WEATHER_ICON_RAIN;
    default: return WEATHER_ICON_UNKNOWN;
    }
}

static bool wttr_parse_current(const cJSON *root, weather_time_conditions_t *result)
{
    const cJSON *current = cJSON_GetArrayItem(
        cJSON_GetObjectItemCaseSensitive(root, "current_condition"), 0);
    const char *temperature = wttr_string(current, "temp_C");
    const char *humidity = wttr_string(current, "humidity");
    const char *description = wttr_condition_text(current);
    const char *feels_like = wttr_string(current, "FeelsLikeC");
    weather_time_conditions_t conditions = {0};

    if (temperature == NULL || humidity == NULL || description == NULL ||
        description[0] == '\0' || strlen(description) >= sizeof(conditions.description) ||
        strpbrk(description, "\r\n") != NULL ||
        !parse_measurement(temperature, "", true, conditions.temperature, sizeof(conditions.temperature)) ||
        !parse_measurement(humidity, "", false, conditions.humidity, sizeof(conditions.humidity)) ||
        strtoul(conditions.humidity, NULL, 10) > 100U) {
        return false;
    }
    strcpy(conditions.description, description);
    if (feels_like != NULL &&
        !parse_measurement(feels_like, "", true, conditions.feels_like, sizeof(conditions.feels_like))) {
        conditions.feels_like[0] = '\0';
    }
    conditions.icon = wttr_icon(current);
    *result = conditions;
    return true;
}

static bool wttr_valid_date(const char *date)
{
    static const unsigned int month_days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    unsigned int year, month, day;

    if (date == NULL || strlen(date) != 10U || strspn(date, "0123456789") != 4U ||
        date[4] != '-' || strspn(date + 5, "0123456789") != 2U ||
        date[7] != '-' || strspn(date + 8, "0123456789") != 2U ||
        sscanf(date, "%4u-%2u-%2u", &year, &month, &day) != 3 ||
        year == 0U || month < 1U || month > 12U || day < 1U) {
        return false;
    }
    const bool leap = year % 4U == 0U && (year % 100U != 0U || year % 400U == 0U);
    return day <= month_days[month - 1U] + (month == 2U && leap ? 1U : 0U);
}

static bool wttr_parse_daily_temperature(const cJSON *entry, const char *key, int16_t *result)
{
    const char *value = wttr_string(entry, key);
    char number[6];
    if (value == NULL || !parse_measurement(value, "", true, number, sizeof(number))) {
        return false;
    }
    const long temperature = strtol(number, NULL, 10);
    if (temperature < -100L || temperature > 100L) {
        return false;
    }
    *result = (int16_t)temperature;
    return true;
}

static bool copy_description(const char *text, char *out, size_t capacity)
{
    if (text == NULL || text[0] == '\0' || strlen(text) >= capacity ||
        strpbrk(text, "\r\n") != NULL) {
        return false;
    }
    strcpy(out, text);
    return true;
}

static bool wttr_parse_hour(const cJSON *entry, weather_time_hour_t *hour)
{
    const char *value = wttr_string(entry, "time");
    if (value == NULL || value[0] == '\0' || strlen(value) > 4U ||
        value[strspn(value, "0123456789")] != '\0') {
        return false;
    }
    const unsigned long hhmm = strtoul(value, NULL, 10);
    if (hhmm >= 2400U || hhmm % 100U >= 60U ||
        !wttr_parse_daily_temperature(entry, "tempC", &hour->temperature_c)) {
        return false;
    }
    hour->minute_of_day = (uint16_t)((hhmm / 100U) * 60U + hhmm % 100U);
    hour->icon = wttr_icon(entry);
    return true;
}

static void wttr_parse_forecast(const cJSON *root, weather_time_forecast_t *forecast,
                                weather_time_hourly_t *hourly)
{
    const cJSON *weather = cJSON_GetObjectItemCaseSensitive(root, "weather");
    const cJSON *entry = cJSON_GetArrayItem(weather, 0);
    /* The three-day forecast includes today. */
    const char *previous_date = "";

    for (; entry != NULL && forecast->count < WEATHER_TIME_FORECAST_MAX; entry = entry->next) {
        weather_time_forecast_day_t day = {0};
        const char *date = wttr_string(entry, "date");
        if (!wttr_valid_date(date) || strcmp(date, previous_date) <= 0) {
            continue;
        }
        previous_date = date;
        const cJSON *hours = cJSON_GetObjectItemCaseSensitive(entry, "hourly");
        const cJSON *slot = cJSON_GetArrayItem(hours, 0);
        int last_minute = -1;
        int best_distance = 24 * 60;
        for (; slot != NULL; slot = slot->next) {
            weather_time_hour_t hour = {0};
            if (!wttr_parse_hour(slot, &hour) || (int)hour.minute_of_day <= last_minute) {
                continue;
            }
            last_minute = hour.minute_of_day;
            const int distance = abs(last_minute - 12 * 60);
            if (distance < best_distance) {
                best_distance = distance;
                day.icon = hour.icon;
                day.text_day[0] = '\0';
                (void)copy_description(wttr_condition_text(slot), day.text_day, sizeof(day.text_day));
            }
            if (hourly->count < WEATHER_TIME_HOURLY_MAX) {
                memcpy(hour.date, date, sizeof(hour.date));
                hourly->hours[hourly->count++] = hour;
            }
        }
        if (wttr_parse_daily_temperature(entry, "mintempC", &day.min_c) &&
            wttr_parse_daily_temperature(entry, "maxtempC", &day.max_c) && day.min_c <= day.max_c) {
            memcpy(day.date, date, sizeof(day.date));
            forecast->days[forecast->count++] = day;
        }
    }
}

/* cJSON parses recursively. Bound the nesting from the network for the RTOS
 * worker's stack; cJSON still performs the full syntax check. */
static bool wttr_check_json_depth(const char *body)
{
    unsigned int depth = 0U;
    bool quoted = false;
    bool escaped = false;

    for (const char *p = body; *p != '\0'; ++p) {
        if (quoted) {
            if (escaped) {
                escaped = false;
            } else if (*p == '\\') {
                escaped = true;
            } else if (*p == '"') {
                quoted = false;
            }
        } else if (*p == '"') {
            quoted = true;
        } else if (*p == '{' || *p == '[') {
            if (++depth > PROVIDER_JSON_DEPTH_MAX) {
                return false;
            }
        } else if (*p == '}' || *p == ']') {
            if (depth == 0U) {
                return false;
            }
            --depth;
        }
    }
    return depth == 0U && !quoted;
}

static void wttr_parse_json(const char *body, weather_time_provider_result_t *result)
{
    if (!wttr_check_json_depth(body)) {
        return;
    }
    cJSON *root = cJSON_ParseWithOpts(body, NULL, true);
    if (root == NULL) {
        return;
    }
    (void)wttr_parse_current(root, &result->conditions);
    wttr_parse_forecast(root, &result->forecast, &result->hourly);
    cJSON_Delete(root);
}

static bool wttr_fetch(const char *area_name, weather_time_provider_result_t *result)
{
    char path[512];
    char *body;
    if (wttr_build_path(area_name, WTTR_FULL_QUERY, path, sizeof(path))) {
        char *response = malloc(PROVIDER_FULL_RESPONSE_MAX);
        if (response != NULL) {
            body = http_get_body_into(WTTR_HOST, WTTR_PORT, path, "application/json",
                                      response, PROVIDER_FULL_RESPONSE_MAX);
            if (body != NULL) {
                wttr_parse_json(body, result);
            }
            free(response);
        }
    }

    if (result->conditions.temperature[0] == '\0' && result->forecast.count == 0U &&
        wttr_build_path(area_name, WTTR_JSON_QUERY, path, sizeof(path))) {
        body = http_get_body(WTTR_HOST, WTTR_PORT, path, "application/json");
        if (body != NULL) {
            wttr_parse_json(body, result);
        }
    }

    /* Fall back to plain text if neither JSON response supplied current conditions. */
    if (result->conditions.temperature[0] == '\0' &&
        wttr_build_path(area_name, WTTR_TEXT_QUERY, path, sizeof(path))) {
        weather_time_conditions_t conditions = {0};
        body = http_get_body(WTTR_HOST, WTTR_PORT, path, "text/plain");
        if (body != NULL && wttr_parse_body(body, &conditions)) {
            result->conditions = conditions;
        }
    }
    return result->conditions.temperature[0] != '\0' || result->forecast.count != 0U ||
           result->hourly.count != 0U;
}
