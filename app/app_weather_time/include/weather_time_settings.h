#ifndef WEATHER_TIME_SETTINGS_H
#define WEATHER_TIME_SETTINGS_H

#include <stdbool.h>
#include <stdint.h>

#define WEATHER_TIME_AREA_NAME_MAX 63U

/** @brief Persisted city selection, independent of the UI and the weather provider. */
typedef struct {
    uint32_t area_code;                         /**< Six-digit administrative code; zero means unset. */
    char area_name[WEATHER_TIME_AREA_NAME_MAX + 1U]; /**< Official Chinese name, UTF-8. */
} weather_time_settings_t;

/**
 * @brief Read the saved city settings from `/data`.
 *
 * A missing file yields unset fields. This function uses file I/O and does
 * not access LVGL.
 *
 * @note Call from task context.
 * @param[out] out Destination for the city settings.
 * @return True if the settings were read or defaulted successfully; false if
 *         @p out is NULL or the configuration cannot be allocated.
 */
bool weather_time_get_settings(weather_time_settings_t *out);

#endif
