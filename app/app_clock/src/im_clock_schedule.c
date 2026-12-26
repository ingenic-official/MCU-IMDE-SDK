#include "im_config.h"
#include "im_clock_schedule.h"

#include <string.h>

#include "im_log.h"
#include "im_time_service.h"
#include "json_utils.h"

#define CLOCK_CONFIG_PATH "/data/clock_alarm.json"
#define CLOCK_MINUTES_PER_DAY (24U * 60U)
#define CLOCK_SNOOZE_MINUTES 5U

typedef struct {
    clock_alarm_t alarm;
    unsigned int once_date; /* YYYYMMDD, only set while a one-shot is armed. */
    unsigned int last_date; /* Most recent trigger since boot. */
    unsigned int snooze_date; /* Temporary; 0 means no snooze pending. */
    unsigned int snooze_minute;
} clock_alarm_slot_t;

/* Read, modified and checked by the UI task, never the playback worker. */
static clock_alarm_slot_t s_slots[CLOCK_ALARM_MAX];
static unsigned int s_count;

static unsigned int clock_date(const struct tm *now)
{
    return (unsigned int)(now->tm_year + 1900) * 10000U +
           (unsigned int)(now->tm_mon + 1) * 100U + (unsigned int)now->tm_mday;
}

static unsigned int clock_tomorrow(unsigned int date)
{
    static const unsigned char days_in_month[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    unsigned int year = date / 10000U;
    unsigned int month = date / 100U % 100U;
    unsigned int day = date % 100U;
    unsigned int days = days_in_month[month - 1U];

    if (month == 2U && year % 4U == 0U && (year % 100U != 0U || year % 400U == 0U)) {
        ++days;
    }
    if (day < days) {
        return date + 1U;
    }
    return month < 12U ? date - day + 101U : (year + 1U) * 10000U + 101U;
}

static unsigned int clock_minute(unsigned int hour, unsigned int minute)
{
    return 60U * hour + minute;
}

static bool clock_matches_day(const clock_alarm_slot_t *slot, unsigned int date, int weekday)
{
    bool workday = weekday >= 1 && weekday <= 5;

    switch (slot->alarm.repeat) {
    case CLOCK_REPEAT_ONCE:
        return slot->once_date == date;
    case CLOCK_REPEAT_DAILY:
        return true;
    case CLOCK_REPEAT_WORKDAYS:
        return workday;
    case CLOCK_REPEAT_WEEKEND:
        return !workday;
    default:
        return false;
    }
}

static bool clock_read_uint(const cJSON *object, const char *key, unsigned int max, unsigned int *out)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
    if (!cJSON_IsNumber(item) || item->valuedouble < 0 ||
        item->valuedouble > max || item->valuedouble != item->valueint) {
        return false;
    }
    *out = (unsigned int)item->valueint;
    return true;
}

static void clock_load_slot(const cJSON *object, bool legacy)
{
    clock_alarm_slot_t slot = {0};
    const cJSON *enabled = cJSON_GetObjectItemCaseSensitive(object, "enabled");
    const cJSON *name = cJSON_GetObjectItemCaseSensitive(object, "name");
    unsigned int repeat = CLOCK_REPEAT_DAILY;

    if (!clock_read_uint(object, "hour", 23U, &slot.alarm.hour) ||
        !clock_read_uint(object, "minute", 59U, &slot.alarm.minute) || !cJSON_IsBool(enabled)) {
        return;
    }
    if (!legacy && !clock_read_uint(object, "repeat", CLOCK_REPEAT_COUNT - 1U, &repeat)) {
        return;
    }
    slot.alarm.repeat = (clock_repeat_t)repeat;
    slot.alarm.enabled = cJSON_IsTrue(enabled);
    if (cJSON_IsString(name) && strlen(name->valuestring) < sizeof(slot.alarm.name)) {
        strcpy(slot.alarm.name, name->valuestring);
    }
    if (slot.alarm.repeat == CLOCK_REPEAT_ONCE && slot.alarm.enabled &&
        (!clock_read_uint(object, "once_date", 99991231U, &slot.once_date) || slot.once_date == 0U)) {
        slot.alarm.enabled = false;
    }
    s_slots[s_count++] = slot;
}

void clock_schedule_load(void)
{
    cJSON *root = json_load(CLOCK_CONFIG_PATH);
    const cJSON *alarms = cJSON_GetObjectItemCaseSensitive(root, "alarms");
    const cJSON *item;

    s_count = 0U;
    if (cJSON_IsArray(alarms)) {
        cJSON_ArrayForEach(item, alarms) {
            if (s_count == CLOCK_ALARM_MAX) {
                break;
            }
            clock_load_slot(item, false);
        }
    } else if (alarms == NULL) {
        /* The original file stored one daily alarm directly at the root. */
        clock_load_slot(root, true);
    }
    json_release(root);
}

static bool clock_write_slot(cJSON *alarms, const clock_alarm_slot_t *slot)
{
    cJSON *item = cJSON_CreateObject();
    if (item == NULL || !cJSON_AddItemToArray(alarms, item)) {
        json_release(item);
        return false;
    }
    return cJSON_AddNumberToObject(item, "hour", slot->alarm.hour) != NULL &&
           cJSON_AddNumberToObject(item, "minute", slot->alarm.minute) != NULL &&
           cJSON_AddBoolToObject(item, "enabled", slot->alarm.enabled) != NULL &&
           cJSON_AddNumberToObject(item, "repeat", slot->alarm.repeat) != NULL &&
           cJSON_AddStringToObject(item, "name", slot->alarm.name) != NULL &&
           cJSON_AddNumberToObject(item, "once_date", slot->once_date) != NULL;
}

/* Write the prospective list before committing an edit to RAM. A NULL
 * replacement drops index if it exists, or saves the current list at count. */
static bool clock_store(unsigned int index, const clock_alarm_slot_t *replacement)
{
    cJSON *root = cJSON_CreateObject();
    cJSON *alarms = root != NULL ? cJSON_AddArrayToObject(root, "alarms") : NULL;
    bool ok = alarms != NULL;
    unsigned int count = s_count + (index == s_count && replacement != NULL ? 1U : 0U);

    for (unsigned int i = 0U; ok && i < count; ++i) {
        const clock_alarm_slot_t *slot = i == index ? replacement : &s_slots[i];
        if (slot != NULL) {
            ok = clock_write_slot(alarms, slot);
        }
    }
    ok = ok && json_save(CLOCK_CONFIG_PATH, root) == 0;
    json_release(root);
    return ok;
}

unsigned int im_clock_alarm_count(void)
{
    return s_count;
}

bool im_clock_alarm_get(unsigned int index, clock_alarm_t *out)
{
    if (index >= s_count || out == NULL) {
        return false;
    }
    *out = s_slots[index].alarm;
    return true;
}

clock_alarm_result_t im_clock_alarm_save(unsigned int index, const clock_alarm_t *alarm)
{
    clock_alarm_slot_t slot = {0};
    const clock_alarm_slot_t *old = index < s_count ? &s_slots[index] : NULL;

    if (alarm == NULL || index > s_count || index >= CLOCK_ALARM_MAX ||
        alarm->hour >= 24U || alarm->minute >= 60U || (unsigned int)alarm->repeat >= CLOCK_REPEAT_COUNT ||
        memchr(alarm->name, '\0', sizeof(alarm->name)) == NULL) {
        return CLOCK_ALARM_SAVE_ERROR;
    }
    slot.alarm = *alarm;
    if (old != NULL && old->alarm.hour == alarm->hour && old->alarm.minute == alarm->minute &&
        old->alarm.repeat == alarm->repeat) {
        slot.last_date = old->last_date;
        if (alarm->enabled) {
            slot.once_date = old->once_date;
        }
    }
    if (alarm->enabled && alarm->repeat == CLOCK_REPEAT_ONCE && slot.once_date == 0U) {
        struct tm now;
        if (im_time_get_local_tm(&now) != IM_OK) {
            return CLOCK_ALARM_TIME_NOT_READY;
        }
        slot.once_date = clock_date(&now);
        if (clock_minute(alarm->hour, alarm->minute) <=
            clock_minute((unsigned int)now.tm_hour, (unsigned int)now.tm_min)) {
            slot.once_date = clock_tomorrow(slot.once_date);
        }
        slot.last_date = 0U;
    }
    if (!clock_store(index, &slot)) {
        return CLOCK_ALARM_SAVE_ERROR;
    }
    s_slots[index] = slot;
    if (index == s_count) {
        ++s_count;
    }
    return CLOCK_ALARM_SAVE_OK;
}

bool im_clock_alarm_remove(unsigned int index)
{
    if (index >= s_count || !clock_store(index, NULL)) {
        return false;
    }
    --s_count;
    memmove(&s_slots[index], &s_slots[index + 1U], (s_count - index) * sizeof(s_slots[0]));
    return true;
}

bool clock_schedule_poll(const struct tm *now, unsigned int *regular_due)
{
    unsigned int date = clock_date(now);
    unsigned int minute = clock_minute((unsigned int)now->tm_hour, (unsigned int)now->tm_min);
    bool due = false;
    bool changed = false;

    *regular_due = 0U;
    for (unsigned int i = 0U; i < s_count; ++i) {
        clock_alarm_slot_t *slot = &s_slots[i];
        clock_alarm_t *alarm = &slot->alarm;
        unsigned int at = clock_minute(alarm->hour, alarm->minute);

        /* A one-shot is already disabled by the time the user can snooze it. */
        if (slot->snooze_date != 0U &&
            (date > slot->snooze_date || (date == slot->snooze_date && minute >= slot->snooze_minute))) {
            if (date == slot->snooze_date && minute == slot->snooze_minute) {
                due = true;
            }
            slot->snooze_date = 0U;
        }
        if (!alarm->enabled) {
            continue;
        }
        bool match = minute == at && date > slot->last_date && clock_matches_day(slot, date, now->tm_wday);
        if (match) {
            slot->last_date = date;
            *regular_due |= 1U << i;
            due = true;
        }
        if (alarm->repeat == CLOCK_REPEAT_ONCE && (date > slot->once_date ||
            (date == slot->once_date && minute >= at))) {
            alarm->enabled = false;
            slot->once_date = 0U;
            changed = true;
        }
    }
    if (changed && !clock_store(s_count, NULL)) {
        IM_LOGW("clock: could not persist expired one-shot alarms");
    }
    return due;
}

void clock_schedule_snooze(unsigned int regular_due)
{
    for (unsigned int i = 0U; i < s_count; ++i) {
        if ((regular_due & (1U << i)) != 0U) {
            clock_alarm_slot_t *slot = &s_slots[i];
            unsigned int at = clock_minute(slot->alarm.hour, slot->alarm.minute) + CLOCK_SNOOZE_MINUTES;

            slot->snooze_date = at >= CLOCK_MINUTES_PER_DAY ? clock_tomorrow(slot->last_date) : slot->last_date;
            slot->snooze_minute = at % CLOCK_MINUTES_PER_DAY;
        }
    }
}

bool im_clock_alarm_next(const struct tm *now, clock_alarm_next_t *out)
{
    unsigned int date = clock_date(now);
    unsigned int minute = clock_minute((unsigned int)now->tm_hour, (unsigned int)now->tm_min);

    for (unsigned int day = 0U; day <= 7U; ++day, date = clock_tomorrow(date)) {
        unsigned int best = CLOCK_MINUTES_PER_DAY;
        int weekday = (now->tm_wday + (int)day) % 7;
        for (unsigned int i = 0U; i < s_count; ++i) {
            const clock_alarm_slot_t *slot = &s_slots[i];
            unsigned int at = clock_minute(slot->alarm.hour, slot->alarm.minute);
            if (slot->snooze_date == date && (day != 0U || slot->snooze_minute > minute) &&
                slot->snooze_minute < best) {
                best = slot->snooze_minute;
            }
            if (slot->alarm.enabled && date > slot->last_date && clock_matches_day(slot, date, weekday) &&
                (day != 0U || at > minute) && at < best) {
                best = at;
            }
        }
        if (best < CLOCK_MINUTES_PER_DAY) {
            *out = (clock_alarm_next_t){ .days_away = day, .hour = best / 60U, .minute = best % 60U };
            return true;
        }
    }
    return false;
}
