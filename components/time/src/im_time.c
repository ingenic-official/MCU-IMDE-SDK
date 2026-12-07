/**
 * @file im_time.c
 * @brief Time capability layer: the software clock, timezone and local time.
 *
 * There is no hardware RTC, so the clock implemented here is the only wall
 * clock (im_time_gettimeofday()/im_time_settimeofday()).
 * The timezone newlib sees and the local-time facade build on it, and the
 * persisted zone is applied by im_time_service_init(). The NTP wire format is
 * in im_time_ntp.c; the life cycle and the worker that drives it are in
 * im_time_service.c.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#include "im_time.h"
#include "im_time_service.h"
#include "im_time_internal.h"
#include "im_log.h"
#include "im_time_config.h"
#include "irqflags.h"

#define IM_TIME_USEC_PER_SEC 1000000LL
#define IM_TIME_NSEC_PER_SEC 1000000000L

/* IM_TIME_DEFAULT_TIME_ZONE is "Etc/GMT-8", i.e. UTC+8. */
#define IM_TIME_DEFAULT_OFFSET_SEC (8 * 3600)

/* ------------------------------------------------------------------- state */

/* The clock is a (wall, tick) pair sampled at one instant: `wall_us` is the UTC
 * time and `tick_us` the monotonic counter at the moment the clock was last
 * set. The current time is `wall_us + (now_tick - tick_us)`, so the clock
 * advances with sys_time_get_us() and is only as good as that timebase.
 *
 * The pair is read and written under a critical section: RV32 has no atomic
 * 64-bit access and the NTP worker sets the clock while other threads read it.
 */
static struct {
    int64_t wall_us;   /* UTC microseconds since 1970 at the anchor */
    uint64_t tick_us;  /* sys_time_get_us() at that instant */
    bool valid;
} g_time_anchor;

/* Offset east of UTC, in seconds. The default is in effect until a saved or
 * user-set zone replaces it, so local time is usable even before
 * im_time_service_init() has run. */
static int g_timezone_offset_sec = IM_TIME_DEFAULT_OFFSET_SEC;

/* --------------------------------------------------------- software clock */

static void im_time_clock_read(struct timespec *ts)
{
    irq_flags_t flags;
    uint64_t now_us;
    int64_t wall_us;

    now_us = sys_time_get_us();

    local_irq_save(flags);
    if (g_time_anchor.valid && (now_us < g_time_anchor.tick_us)) {
        g_time_anchor.valid = false;
    }

    if (g_time_anchor.valid) {
        wall_us = g_time_anchor.wall_us +
                  (int64_t)(now_us - g_time_anchor.tick_us);
    } else {
        wall_us = (int64_t)now_us;
    }
    local_irq_restore(flags);

    ts->tv_sec = (time_t)(wall_us / IM_TIME_USEC_PER_SEC);
    ts->tv_nsec = (long)((wall_us % IM_TIME_USEC_PER_SEC) * 1000);
}

static void im_time_clock_write(const struct timespec *ts)
{
    irq_flags_t flags;
    uint64_t now_us = sys_time_get_us();

    local_irq_save(flags);
    g_time_anchor.wall_us = (int64_t)ts->tv_sec * IM_TIME_USEC_PER_SEC +
                            (int64_t)(ts->tv_nsec / 1000);
    g_time_anchor.tick_us = now_us;
    g_time_anchor.valid = true;
    local_irq_restore(flags);
}

bool im_time_clock_is_valid(void)
{
    irq_flags_t flags;
    bool valid;

    local_irq_save(flags);
    valid = g_time_anchor.valid;
    local_irq_restore(flags);

    return valid && sys_time_is_initialized();
}

/* ------------------------------------------------------------ clock access */

error_code_t im_time_gettimeofday(struct timespec *tp)
{
    if (tp == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (!im_time_clock_is_valid()) {
        return IM_ERR_NOT_READY;
    }

    im_time_clock_read(tp);

    return IM_OK;
}

error_code_t im_time_settimeofday(const struct timespec *tp)
{
    if (tp == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if ((tp->tv_sec < 0) || (tp->tv_nsec < 0) ||
        (tp->tv_nsec >= IM_TIME_NSEC_PER_SEC)) {
        return IM_ERR_INVALID_PARAM;
    }

    if (!sys_time_is_initialized()) {
        return IM_ERR_INVALID_STATE;
    }

    im_time_clock_write(tp);

    return IM_OK;
}

/* --------------------------------------------------------------- time zone */

/* "8", "08", "8:30", "0:0": hours and optional minutes. */
static bool im_time_parse_hhmm(const char *text, int *hours, int *minutes)
{
    int h = 0;
    int m = 0;
    const char *p = text;

    if (p == NULL || *p < '0' || *p > '9') {
        return false;
    }

    while (*p >= '0' && *p <= '9') {
        h = h * 10 + (*p - '0');
        p++;
    }

    if (*p == ':') {
        p++;
        if (*p < '0' || *p > '9') {
            return false;
        }
        while (*p >= '0' && *p <= '9') {
            m = m * 10 + (*p - '0');
            p++;
        }
    }

    if (*p != '\0') {
        return false;
    }

    *hours = h;
    *minutes = m;
    return true;
}

/* Parse "UTC+8", "UTC-5:30", "GMT+0", "Etc/GMT-8" (POSIX sign inversion) and
 * returns the offset east of UTC in seconds. */
static bool im_time_parse_zone(const char *tz, int *offset_sec)
{
    const char *text;
    int sign = 1;
    int hours = 0;
    int minutes = 0;

    if (tz == NULL || offset_sec == NULL) {
        return false;
    }

    if (strncmp(tz, "Etc/GMT", 7) == 0) {
        text = tz + 7;
        if (*text == '-') {
            sign = 1; /* Etc/GMT-8 is UTC+8 */
        } else if (*text == '+') {
            sign = -1;
        } else {
            return false;
        }
        text++;
        if (!im_time_parse_hhmm(text, &hours, &minutes)) {
            return false;
        }
    } else {
        /* "UTC..." and "GMT..." share the rest of the parsing. */
        bool is_utc = strncmp(tz, "UTC", 3) == 0;
        bool is_gmt = strncmp(tz, "GMT", 3) == 0;

        if (!is_utc && !is_gmt) {
            return false;
        }

        text = tz + 3;
        if (*text == '\0') {
            hours = 0;
            minutes = 0;
        } else {
            if (*text == '-') {
                sign = -1;
            } else if (*text != '+') {
                return false;
            }
            text++;
            if (!im_time_parse_hhmm(text, &hours, &minutes)) {
                return false;
            }
        }
    }

    if (hours < 0 || hours > 14 || minutes < 0 || minutes > 59) {
        return false;
    }

    *offset_sec = sign * (hours * 3600 + minutes * 60);
    return true;
}

/* Apply the zone the configuration persisted. An empty zone -- or a file that
 * could not be read -- leaves the default offset in effect.
 *
 * Called once by im_time_service_init() in im_time_service.c: the service owns
 * the life cycle, this file owns what a zone means. */
void im_time_timezone_init(void)
{
    im_time_config_t config;
    int offset;

    if (im_time_get_config(&config) != IM_OK) {
        return; /* unreadable: the default offset stands */
    }

    if (config.time_zone[0] == '\0') {
        return;
    }

    if (im_time_parse_zone(config.time_zone, &offset)) {
        g_timezone_offset_sec = offset;
    } else {
        IM_LOGW("invalid time zone, use default %s", IM_TIME_DEFAULT_TIME_ZONE);
    }
}

/* ------------------------------------------------------------ local clock */

int im_time_get_timezone_offset(void)
{
    return g_timezone_offset_sec;
}

error_code_t im_time_get_local_tm(struct tm *out)
{
    struct timespec now_ts;
    time_t local;

    if (out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (!im_time_clock_is_valid()) {
        memset(out, 0, sizeof(*out));
        return IM_ERR_NOT_READY;
    }

    if (im_time_gettimeofday(&now_ts) != IM_OK) {
        memset(out, 0, sizeof(*out));
        return IM_ERR_UNKNOWN;
    }

    /* The zone is a fixed offset, so shifting the UTC epoch and breaking the
     * shifted value down as UTC is exactly the local time; no TZ involved. */
    local = (time_t)((int64_t)now_ts.tv_sec + g_timezone_offset_sec);
    if (gmtime_r(&local, out) == NULL) {
        memset(out, 0, sizeof(*out));
        return IM_ERR_UNKNOWN;
    }

    return IM_OK;
}

/* Days since 1970-01-01 for a proleptic Gregorian date (Howard Hinnant's
 * days_from_civil). This newlib has no timegm() and mktime() would apply TZ,
 * so the local -> UTC direction is computed here. */
static int64_t im_time_days_from_civil(int64_t year, int64_t month, int64_t day)
{
    int64_t era;
    int64_t yoe;
    int64_t doy;
    int64_t doe;

    year -= (month <= 2);
    era = (year >= 0 ? year : year - 399) / 400;
    yoe = year - era * 400;
    doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;

    return era * 146097 + doe - 719468;
}

error_code_t im_time_set_local_tm(const struct tm *tm)
{
    struct timespec ts;
    int64_t secs;
    int year;

    if (tm == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    /* Fixed offset, no DST: the fields are taken as given, and range-checked
     * here because mktime() no longer normalises them. */
    year = tm->tm_year + 1900;
    if ((year < 1970) || (year > 9999) ||
        (tm->tm_mon < 0) || (tm->tm_mon > 11) ||
        (tm->tm_mday < 1) || (tm->tm_mday > 31) ||
        (tm->tm_hour < 0) || (tm->tm_hour > 23) ||
        (tm->tm_min < 0) || (tm->tm_min > 59) ||
        (tm->tm_sec < 0) || (tm->tm_sec > 59)) {
        return IM_ERR_INVALID_PARAM;
    }

    secs = im_time_days_from_civil((int64_t)year, (int64_t)tm->tm_mon + 1,
                                   (int64_t)tm->tm_mday) * 86400 +
           tm->tm_hour * 3600 + tm->tm_min * 60 + tm->tm_sec;
    secs -= g_timezone_offset_sec;
    if (secs < 0) {
        return IM_ERR_INVALID_PARAM;
    }

    ts.tv_sec = (time_t)secs;
    ts.tv_nsec = 0;
    return im_time_settimeofday(&ts);
}

/* ------------------------------------------------------------ configuration */

error_code_t im_time_set_timezone(const char *tz)
{
    im_time_config_t config;
    int offset;

    if (!im_time_parse_zone(tz, &offset)) {
        IM_LOGW("invalid time zone, use default %s", IM_TIME_DEFAULT_TIME_ZONE);
        g_timezone_offset_sec = IM_TIME_DEFAULT_OFFSET_SEC;
        return IM_ERR_INVALID_PARAM;
    }

    g_timezone_offset_sec = offset;
    IM_LOGI("user set time zone %s", tz);

    /* The zone is in effect for this boot even when the write fails, but the
     * return value is the write result, so IM_OK always means "applied and
     * persisted". */
    if (im_time_get_config(&config) != IM_OK) {
        /* The getter still fills in the defaults, so the zone can be kept in
         * RAM for this boot; only the write below can fail. */
        IM_LOGW("read time config failed, use defaults");
    }

    strncpy(config.time_zone, tz, sizeof(config.time_zone) - 1);
    config.time_zone[sizeof(config.time_zone) - 1] = '\0';

    if (im_time_update_config(&config) != IM_OK) {
        IM_LOGE("set time zone failed");
        return IM_ERR_IO;
    }

    if (im_time_save_config() != IM_OK) {
        IM_LOGE("save time config failed");
        return IM_ERR_IO;
    }

    return IM_OK;
}

