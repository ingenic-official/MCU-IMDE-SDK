#ifndef WEATHER_TIME_PROVIDER_H
#define WEATHER_TIME_PROVIDER_H

#include "weather_time_service.h"

typedef struct {
    weather_time_conditions_t conditions;
    weather_time_forecast_t forecast;
    weather_time_hourly_t hourly;
} weather_time_provider_result_t;

/* Synchronous fetch for the service worker only. One call at a time.
 * area_code identifies the saved district; providers can also use its name.
 * On success, either conditions or forecast (or both) contain data.
 * An empty temperature or zero forecast count means that part is unavailable. */
bool weather_time_provider_fetch(uint32_t area_code, const char *area_name,
                                 weather_time_provider_result_t *result);

#endif
