/**
 * @file im_time_service.h
 * @brief Application time capability layer: NTP, timezone and the UTC clock.
 *
 * The wall clock is the software clock owned by this component. It is reached
 * through im_time_gettimeofday() / im_time_settimeofday(); the libc clock is
 * a separate, boot-relative timebase, and its TZ state is not touched. Local
 * time is derived from the configured fixed offset. This component is also
 * the NTP client and sync policy (the ntpd side).
 */
#ifndef IM_TIME_SERVICE_H
#define IM_TIME_SERVICE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#include "im_error.h"
#include "im_time_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/* -------------------------------------------------------------- life cycle */

/**
 * @brief Initialise the capability layer: set up concurrency protection, set
 *        up the configuration and apply the timezone
 *
 * Creates no thread and installs no handlers. Call it before
 * im_time_service_start().
 *
 * @param config Configuration for this boot, or NULL to use the persisted one
 *        (or the defaults when nothing is saved). A non-NULL value is copied
 *        into RAM and its timezone is applied; this call neither reads nor
 *        writes a file for it, which is the import path for an application
 *        that owns its configuration itself. Later setters still persist
 *        according to CONFIG_TIME_PERSIST.
 *
 * Idempotent: a second call returns IM_OK without doing anything, so a
 * non-NULL config only takes effect on the first call.
 *
 * @return IM_OK when the layer is ready to be started. A saved configuration
 *         that could not be read is logged and the defaults are applied -- the
 *         layer is fully usable then, so it is not reported as a failure
 *         (matching im_net_wifi_service_init())
 */
error_code_t im_time_service_init(const im_time_config_t *config);

/** @brief Callback receiving the clock-updated notification. */
typedef void (*im_time_updated_cb_t)(void);

/**
 * @brief Subscribe to the notification sent after the worker has set the clock
 *
 * The worker owns the sync policy (NTP query, retry and back-off), so the app
 * layer no longer needs to poll: this is how the UI learns that the clock has
 * moved. Subscribe before im_time_service_start() so the first attempt cannot
 * race the registration.
 *
 * Named and shaped like im_net_wifi_service_subscribe_result(): one callback
 * slot per subscriber, a repeat registration of the same callback is a no-op,
 * and there is no unsubscribe -- the registration lasts for the life of the
 * program.
 *
 * The callback runs on the thread that completed the sync -- the worker for an
 * automatic attempt, or the caller of im_time_service_sync_now() for a manual
 * one -- with no service lock held. It must not block and must not call back
 * into this service; a manual sync from a thread that already holds a UI lock
 * can therefore deadlock in its own callback.
 *
 * @param cb Callback; must not be NULL
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when cb is NULL,
 *         IM_ERR_NO_MEMORY when the table is full
 */
error_code_t im_time_service_subscribe_time_updated(im_time_updated_cb_t cb);

/**
 * @brief Start the synchronisation worker
 *
 * Runs the periodic NTP sync: immediately at start-up, every 5 s after a
 * failure (backing off to 30 min after repeated failures) and once a day after
 * a success. Register the callback before this call, so the first attempt
 * cannot race the registration.
 *
 * Idempotent: a call while the worker is already running returns IM_OK and
 * creates no second thread. The worker runs for the life of the program; there
 * is no stop. To stop syncing, clear auto_time_enable in the configuration.
 *
 * @return IM_OK when the worker is running. IM_ERR_NOT_READY when
 *         im_time_service_init() has not been called, IM_ERR_NO_MEMORY when
 *         the thread could not be created
 */
error_code_t im_time_service_start(void);

/* ------------------------------------------------------------ configuration */

/**
 * @brief Set the NTP server and persist it immediately
 *
 * A convenience wrapper over im_time_set_config_server() plus
 * im_time_save_config(): IM_OK means the new server is stored and on disk.
 *
 * Grouped with im_time_ntp_query(): the two are the NTP capability, while the
 * timezone lives directly under im_time_*.
 *
 * @param server Server address (IP or hostname)
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for a NULL or overlong
 *         address, IM_ERR_IO when the configuration could not be written
 */
error_code_t im_time_ntp_set_server(const char *server);

/**
 * @brief Set the timezone, persist it immediately and apply it
 *
 * Accepted forms are "UTC+8", "UTC-5", "UTC+5:30", "GMT+0" and the POSIX
 * "Etc/GMT-8" spelling (whose sign is inverted, so Etc/GMT-8 is UTC+8). An
 * invalid or NULL value falls back to the default timezone and returns
 * IM_ERR_INVALID_PARAM.
 *
 * The zone is kept inside the component as a fixed offset and used by
 * im_time_get_local_tm()/im_time_set_local_tm(); newlib's TZ is left untouched,
 * so application code calling localtime_r()/mktime() directly still sees UTC.
 * Only fixed offsets are supported (no DST, no zoneinfo database).
 *
 * The zone is applied even when the write fails -- it is in effect for this
 * boot either way -- but the return value is the write result, so IM_OK always
 * means "applied and on disk".
 *
 * @param tz Of the form "UTC+8"
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for an invalid value (the
 *         default zone is applied then), IM_ERR_IO when the configuration
 *         could not be written
 */
error_code_t im_time_set_timezone(const char *tz);

/* ----------------------------------------------------------- NTP capability */

/**
 * @brief Run one NTP query and return UTC seconds
 *
 * A blocking call: it returns within timeout_ms of entry. The timeout is an
 * end-to-end deadline covering the hostname lookup, the send and the receive.
 * The lookup itself cannot be interrupted, so a resolver that hangs is bounded
 * only by lwIP's DNS settings; the time it consumed is still charged against
 * the budget.
 *
 * The response is validated before its timestamp is used: packet length, source
 * address, mode/version, leap indicator, stratum and a non-zero transmit
 * timestamp must all be sane. It does not set the clock, does not retry and
 * does not sleep -- whether to accept the result is the caller's decision
 * (im_time_settimeofday() applies it). Only one query may be in flight at a
 * time; a re-entrant call returns -1 immediately.
 *
 * @param timeout_ms End-to-end timeout in milliseconds
 * @param utc_epoch  Out: UTC seconds since 1970-01-01
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when utc_epoch is NULL,
 *         IM_ERR_BUSY when another query is in flight, IM_ERR_NOT_READY when no
 *         server is configured, IM_ERR_IO when the lookup, send or receive
 *         failed
 */
error_code_t im_time_ntp_query(uint32_t timeout_ms, uint32_t *utc_epoch);

/* -------------------------------------------------------------- sync policy */

/**
 * @brief Run one NTP sync now (the settings page's sync button)
 *
 * Blocking: it runs the query on the calling thread, sets the clock and
 * notifies the clock-updated subscribers there. Call it from a task, not from
 * the UI thread -- a query takes up to the socket timeout, and longer while DNS
 * is stuck. The automatic schedule is untouched: the worker keeps its own next
 * attempt.
 *
 * The query lock admits one query at a time, so a call that races a worker
 * attempt returns IM_ERR_BUSY instead of running a second query.
 *
 * @return IM_OK on success, IM_ERR_NOT_READY when im_time_service_init() has
 *         not been called, IM_ERR_BUSY when another query is in flight,
 *         otherwise the query or clock-write error
 */
error_code_t im_time_service_sync_now(void);

/* ------------------------------------------------------------ clock queries */

/**
 * @brief Whether the clock carries a real date
 * @return true after a successful sync
 */
bool im_time_clock_is_valid(void);

/**
 * @brief Current time zone offset east of UTC, in seconds
 * @return Offset in seconds (e.g. 28800 for UTC+8)
 */
int im_time_get_timezone_offset(void);

/**
 * @brief Break down the current local time (UTC plus the configured zone)
 *
 * Positive-offset (east of UTC) zones are shifted before the breakdown, so the
 * result is the same as localtime_r() in that zone; there is no DST.
 *
 * @param out Receives the broken-down time (tm_year since 1900, tm_mon 0..11)
 * @return IM_OK on success, IM_ERR_NOT_READY when the clock is not valid,
 *         IM_ERR_INVALID_PARAM when out is NULL
 */
error_code_t im_time_get_local_tm(struct tm *out);

/**
 * @brief Set the clock from a local broken-down time
 *
 * The fields are local, not UTC, and use the usual struct tm conventions:
 * tm_year is the year minus 1900 and tm_mon is 0..11. The configured fixed
 * offset is subtracted to obtain UTC; there is no DST.
 *
 * @param tm Local time
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when tm is NULL or out of
 *         range, otherwise the clock write's error code
 */
error_code_t im_time_set_local_tm(const struct tm *tm);

/* ---------------------------------------------------------- clock access */

/**
 * @brief Read the software wall clock
 *
 * There is only one clock on this platform, so there is no clock id; the
 * monotonic timebase is the base layer's sys_time_get_us(). It reports "the
 * clock has not been set" as an error instead of returning a boot-relative
 * value the caller could mistake for a real date: 0 is a legal epoch
 * (1970-01-01), so a sentinel would be indistinguishable from a wrong answer.
 *
 * @param tp Receives the current time; must not be NULL
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when tp is NULL,
 *         IM_ERR_NOT_READY when the clock has not been set
 */
error_code_t im_time_gettimeofday(struct timespec *tp);

/**
 * @brief Set the software wall clock
 *
 * This is the call the NTP worker uses after a successful query. The wall clock
 * is anchored to the monotonic timebase, so the set fails while that timebase
 * is not running (the value could not advance) instead of being silently lost.
 *
 * @param tp New UTC time; must not be NULL
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when tp is NULL or out of
 *         range, IM_ERR_INVALID_STATE when the timebase is down
 */
error_code_t im_time_settimeofday(const struct timespec *tp);


#ifdef __cplusplus
}
#endif

#endif /* IM_TIME_SERVICE_H */
