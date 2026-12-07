/**
 * @file im_time_config.h
 * @brief Persisted time-service configuration (sync switch, NTP server and
 *        timezone).
 *
 * The configuration is a small JSON document (default
 * /data/time_config.json). The module owns its state: callers take a snapshot
 * with im_time_get_config() and write a change back with
 * im_time_update_config(), so no caller ever holds a pointer into it.
 *
 * With CONFIG_TIME_PERSIST=n the module never touches the filesystem: every
 * value lives in RAM only, init() never reads a file, and save() is a successful
 * no-op. The defaults are auto sync on, no server and no timezone, so the
 * application must set the NTP server on every boot in that configuration.
 */
#ifndef IM_TIME_CONFIG_H
#define IM_TIME_CONFIG_H

#include <stdbool.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

#define IM_TIME_SERVER_MAX_LEN 256            /**< NTP server capacity. */
#define IM_TIME_ZONE_MAX_LEN 20               /**< Timezone string capacity. */
#define IM_TIME_DEFAULT_TIME_ZONE "Etc/GMT-8" /**< UTC+8 in POSIX form. */

/** @brief Time-service configuration. */
typedef struct {
    /**
     * Persisted sync switch. The worker runs a periodic sync only while this
     * is set; a manual im_time_service_sync_now() still runs with it off,
     * which is what a settings page's "sync now" button expects. Defaults to
     * true when the field is absent from the file, so an older configuration
     * keeps syncing. Same type as the Wi-Fi and BLE switches.
     */
    bool auto_time_enable;
    char server_ip[IM_TIME_SERVER_MAX_LEN]; /**< NTP server (IP or name). */
    char time_zone[IM_TIME_ZONE_MAX_LEN];   /**< Timezone, e.g. "Etc/GMT-8". */
} im_time_config_t;

/**
 * @brief Get a snapshot of the time configuration
 *
 * Loads the file on first use (lazy load) unless
 * im_time_config_init() has already been called. The module's lock is
 * held while the copy is taken, so
 * the caller edits its own structure: the service never sees the edit until
 * im_time_update_config() is called.
 *
 * @param out Receives the configuration. Filled even when an error is
 *            returned, with the defaults then (auto sync on, no server, no
 *            zone)
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when out is NULL, IM_ERR_IO
 *         when the saved file could not be read
 */
error_code_t im_time_get_config(im_time_config_t *out);

/**
 * @brief Replace the in-memory time configuration
 *
 * The normal settings-page flow is im_time_get_config(), edit, update, save.
 * No file I/O happens here: the new value is visible to im_time_get_config()
 * at once and is lost at the next boot unless im_time_save_config() follows,
 * which lets several fields be committed together.
 *
 * This is also how a configuration from another source (factory defaults, a
 * test, a value pushed by the application) is injected without a file: the
 * module counts as loaded afterwards, so im_time_get_config() returns the value
 * directly and im_time_config_init() becomes a no-op path.
 *
 * This only stores values: a new time_zone is applied at the next
 * im_time_service_init() -- call im_time_set_timezone() to apply it at once --
 * and auto_time_enable is honoured by the worker at its next attempt (within a
 * minute while the switch is off).
 *
 * @param config The configuration to apply
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when config is NULL
 */
error_code_t im_time_update_config(const im_time_config_t *config);

/**
 * @brief Persist the in-memory time configuration
 *
 * The one call that writes the file. The module's lock is held across the
 * read-modify-write and the write, so the persisted state always matches the
 * in-memory one and a concurrent update() cannot tear the document.
 *
 * @return IM_OK when the configuration is on disk (and always with
 *         CONFIG_TIME_PERSIST=n, where nothing is written), IM_ERR_IO when the
 *         file could not be read or written (the in-memory value is unaffected)
 */
error_code_t im_time_save_config(void);

/**
 * @brief Initialise the configuration from a file
 *
 * Loads the file immediately, so the return value says whether it could be
 * read. A later im_time_get_config() still loads on its own if this was never
 * called. With CONFIG_TIME_PERSIST=n no file is read, so the path has no
 * effect and the defaults are all that is loaded.
 *
 * @param path Configuration file to load; NULL selects the default,
 *             /data/time_config.json
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for an unusable path,
 *         IM_ERR_IO when the file could not be read
 */
error_code_t im_time_config_init(const char *path);

#ifdef __cplusplus
}
#endif

#endif /* IM_TIME_CONFIG_H */
