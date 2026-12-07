/**
 * @file im_time_internal.h
 * @brief Interfaces shared between the time-service translation units.
 *
 * Not a public header: it is only on the component's private include path.
 */
#ifndef IM_TIME_INTERNAL_H
#define IM_TIME_INTERNAL_H

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Apply the timezone stored in the configuration
 *
 * Defined in im_time.c and called once by im_time_service_init() after the
 * configuration has been loaded. An empty or unreadable saved zone leaves the
 * default offset in effect; local time works even without this call.
 */
void im_time_timezone_init(void);

/**
 * @brief Initialize the NTP query lock
 *
 * Called once from im_time_service_init() before the sync worker can start.
 */
void im_time_ntp_init(void);

/**
 * @brief Set one configuration field in RAM
 *
 * Defined in im_time_config.c. Unlike get()/edit/update(), the read and the
 * modify happen under the configuration module's lock, so two setters running
 * at the same time cannot lose each other's field.
 *
 * No file I/O: the caller is the service setter, which pairs this with
 * im_time_save_config() and reports the write result to its own caller.
 *
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when the value is NULL
 */
error_code_t im_time_set_config_server(const char *server);

#ifdef __cplusplus
}
#endif

#endif /* IM_TIME_INTERNAL_H */
