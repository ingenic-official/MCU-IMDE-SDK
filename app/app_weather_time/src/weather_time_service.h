#ifndef WEATHER_TIME_SERVICE_H
#define WEATHER_TIME_SERVICE_H

#include <stdbool.h>
#include <stdint.h>

#include "weather_time_settings.h"

#define WEATHER_TIME_FORECAST_MAX 3U
#define WEATHER_TIME_HOURLY_MAX   24U

typedef enum {
    WEATHER_ICON_UNKNOWN,
    WEATHER_ICON_CLEAR,
    WEATHER_ICON_PARTLY_CLOUDY,
    WEATHER_ICON_CLOUDY,
    WEATHER_ICON_RAIN,
    WEATHER_ICON_SNOW,
    WEATHER_ICON_FOG,
    WEATHER_ICON_STORM,
} weather_time_icon_t;

typedef struct {
    char temperature[8];  /* Signed decimal Celsius, without the unit. */
    char description[48]; /* UTF-8; NUL-terminated and single line. */
    char humidity[8];     /* Decimal relative humidity, without the percent sign. */
    char feels_like[8];   /* Signed decimal Celsius; empty if unavailable. */
    weather_time_icon_t icon;
} weather_time_conditions_t;

typedef struct {
    char date[11]; /* ISO calendar date (YYYY-MM-DD) at the selected location. */
    int16_t min_c;
    int16_t max_c;
    char text_day[48];
    weather_time_icon_t icon;
} weather_time_forecast_day_t;

typedef struct {
    weather_time_forecast_day_t days[WEATHER_TIME_FORECAST_MAX];
    uint8_t count;
} weather_time_forecast_t;

typedef struct {
    char date[11];
    uint16_t minute_of_day;
    int16_t temperature_c;
    weather_time_icon_t icon;
} weather_time_hour_t;

typedef struct {
    weather_time_hour_t hours[WEATHER_TIME_HOURLY_MAX];
    uint8_t count;
} weather_time_hourly_t;

typedef struct {
    uint32_t area_code;
    weather_time_conditions_t conditions; /* Empty temperature means no cached weather. */
    weather_time_forecast_t forecast;
    weather_time_hourly_t hourly;
    bool weather_fetch_in_progress;
} weather_time_snapshot_t;

typedef enum {
    WEATHER_REQUEST_STARTED,
    WEATHER_REQUEST_NO_CITY,
    WEATHER_REQUEST_NO_NETWORK,
    WEATHER_REQUEST_WAITING_FOR_NETWORK,
    WEATHER_REQUEST_BUSY,
    WEATHER_REQUEST_START_FAILED,
} weather_time_request_result_t;

typedef void (*weather_time_changed_cb_t)(void);

/**
 * @brief Start the background scheduler once, after Wi-Fi service initialization.
 *
 * Network readiness requires initialized lwIP. With Wi-Fi enabled, it also
 * requires Wi-Fi to be connected and IPv4 assignment to be complete (a non-zero
 * IPv4 address). It does not guarantee access to the weather server.
 *
 * Loads the saved city and subscribes to Wi-Fi IPv4 events, taking one initial
 * readiness sample for an already connected device. A shared RTOS timer task
 * handles the three-second settle delay and 30-minute refresh deadline. Only
 * in-flight queries have their own worker.
 *
 * @param on_changed Optional callback on the weather worker, outside the state
 *                   lock, when a fetch starts or finishes.
 */
void weather_time_service_start(weather_time_changed_cb_t on_changed);

/** Apply an already persisted city selection. NULL or an empty city clears it. */
void weather_time_service_set_city(const weather_time_settings_t *city);

/**
 * @brief Request a manual refresh without waiting for the worker or the server.
 *
 * Bypasses the automatic interval, but still requires a selected city, a stable
 * network and no active fetch. A rejected manual refresh is not queued.
 *
 * @return Whether a temporary worker was started, or why it was not.
 */
weather_time_request_result_t weather_time_service_refresh(void);

void weather_time_service_get_snapshot(weather_time_snapshot_t *snapshot);

#endif
