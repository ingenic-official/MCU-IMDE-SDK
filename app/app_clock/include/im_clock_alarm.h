/**
 * @file
 * @brief Alarm service interfaces internal to the Clock app.
 */
#ifndef IM_CLOCK_ALARM_H
#define IM_CLOCK_ALARM_H

#include <stdbool.h>
#include <time.h>

#define CLOCK_ALARM_MAX 12U
#define CLOCK_ALARM_NAME_MAX 16U
#define CLOCK_ALARM_NAME_BYTES (CLOCK_ALARM_NAME_MAX * 4U + 1U)

typedef enum {
    CLOCK_REPEAT_ONCE = 0,
    CLOCK_REPEAT_DAILY,
    CLOCK_REPEAT_WORKDAYS,
    CLOCK_REPEAT_WEEKEND,
    CLOCK_REPEAT_COUNT,
} clock_repeat_t;

typedef struct {
    unsigned int hour;
    unsigned int minute;
    bool enabled;
    clock_repeat_t repeat;
    char name[CLOCK_ALARM_NAME_BYTES]; /**< Empty uses the localized default name. */
} clock_alarm_t;

typedef enum {
    CLOCK_ALARM_SAVE_OK = 0,
    CLOCK_ALARM_SAVE_ERROR,
    CLOCK_ALARM_TIME_NOT_READY,
} clock_alarm_result_t;

typedef struct {
    unsigned int days_away;
    unsigned int hour;
    unsigned int minute;
} clock_alarm_next_t;

typedef enum {
    CLOCK_ALARM_IDLE = 0,  /**< No active alarm; playback cleanup is complete. */
    CLOCK_ALARM_WAITING,   /**< Alarm requested; playback has not started. */
    CLOCK_ALARM_RINGING,   /**< Alarm requested and playback is active. */
    CLOCK_ALARM_STOPPING,  /**< Stop requested; the worker is still releasing audio. */
} clock_alarm_status_t;

/**
 * @brief Load the saved schedule and start the playback worker.
 * @note Call from the Clock UI task, which owns the schedule.
 * @return True if the playback worker was created.
 */
bool im_clock_alarm_start(void);
unsigned int im_clock_alarm_count(void);
bool im_clock_alarm_get(unsigned int index, clock_alarm_t *out);

/**
 * @brief Update an alarm or append one at the current alarm count.
 * @note Re-enabling a one-shot alarm re-arms it.
 * @param[in] index Alarm list index.
 * @param[in] alarm Settings to persist.
 * @return Result of the save operation.
 */
clock_alarm_result_t im_clock_alarm_save(unsigned int index, const clock_alarm_t *alarm);
bool im_clock_alarm_remove(unsigned int index);
bool im_clock_alarm_next(const struct tm *now, clock_alarm_next_t *out);

/**
 * @brief Read local time and check whether any alarms are due.
 * @param[out] now Current local calendar time on success.
 * @return True if local time was available, even if no alarms were due.
 */
bool im_clock_alarm_check(struct tm *now);

/** @brief Request an end to the current ringing round without changing saved alarms. */
void im_clock_alarm_stop(void);

/** @brief Check whether the current ringing round can be snoozed. */
bool im_clock_alarm_can_snooze(void);

/**
 * @brief End the current round and schedule a single repeat for eligible alarms.
 * @note Each repeat is due five minutes after the alarm's original scheduled time.
 * @return True if a repeat was scheduled.
 */
bool im_clock_alarm_snooze(void);
clock_alarm_status_t im_clock_alarm_status(void);

#endif
