/**
 * @file im_net_wifi_config.h
 * @brief Persisted Wi-Fi station configuration: switch and saved profiles.
 *
 * The configuration is a JSON document (default /data/net_config.json) holding
 * the persisted switch, the active profile index and the saved profiles.
 */
#ifndef IM_NET_WIFI_CONFIG_H
#define IM_NET_WIFI_CONFIG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Profile table capacity. The value matches the legacy configuration format,
 * which is kept unchanged. */
#ifndef IM_NET_WIFI_PROFILE_MAX
#define IM_NET_WIFI_PROFILE_MAX 5
#endif

/* Buffer capacities, including the terminating NUL. */
#define IM_NET_WIFI_SSID_MAX_LEN 33
#define IM_NET_WIFI_PWD_MAX_LEN 64

/** Application-visible configuration view: contains no password */
typedef struct {
    bool enabled;
    uint8_t active_profile;
    uint8_t profile_count;
    char ssid[IM_NET_WIFI_PROFILE_MAX][IM_NET_WIFI_SSID_MAX_LEN];
} im_net_wifi_config_view_t;

/* One profile with its credentials. Unlike the view above, this type carries
 * the password, so it is only ever an input: the module never returns it. */
typedef struct {
    char ssid[IM_NET_WIFI_SSID_MAX_LEN];
    char password[IM_NET_WIFI_PWD_MAX_LEN];
} im_net_wifi_profile_credentials_t;

/** Full configuration with credentials, accepted by
 *  im_net_wifi_update_config() */
typedef struct {
    bool enabled;
    uint8_t active_profile;
    uint8_t profile_count;
    im_net_wifi_profile_credentials_t profiles[IM_NET_WIFI_PROFILE_MAX];
} im_net_wifi_config_t;

/**
 * @brief Initialise the Wi-Fi configuration module from a file (idempotent)
 *
 * Loads the file and creates it with defaults when it does not exist yet. A
 * repeat call returns 0 without reading the file again, so the path is only
 * honoured by the first successful call.
 *
 * @param path Configuration file to load; NULL selects the default,
 *             /data/net_config.json
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for an unusable path,
 *         IM_ERR_IO when the file could not be read
 */
error_code_t im_net_wifi_config_init(const char *path);

/**
 * @brief Replace the whole in-memory Wi-Fi configuration
 *
 * No file I/O: the module counts as initialised afterwards (so the getters
 * work) and a later im_net_wifi_save_config() persists the value to the
 * current file path. Overwrites whatever was loaded or imported before, and
 * out-of-range indices are normalised the same way a loaded file is.
 *
 * This is how a configuration from another source (factory defaults, a test,
 * a value pushed by the application) is injected without a file; the field
 * setters (set_profile(), set_enabled(), ...) are for edits of the current
 * state.
 *
 * @param config The full configuration, credentials included
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when config is NULL
 */
error_code_t im_net_wifi_update_config(const im_net_wifi_config_t *config);

/**
 * @brief Get a read-only snapshot without passwords; safe from any thread
 * @param config Output
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when config is NULL,
 *         IM_ERR_NOT_READY when the module is not initialised
 */
error_code_t im_net_wifi_get_config(im_net_wifi_config_view_t *config);

/**
 * @brief Flush the configuration to the configured file
 *
 * The default path is /data/net_config.json.
 *
 * Blocking write, serialised by the module's own lock, so it may be called from
 * any thread except a driver callback (a driver-context callback must never
 * write to flash).
 *
 * @return IM_OK on success, IM_ERR_NOT_READY when the module is not
 *         initialised, IM_ERR_IO when the file could not be read or written
 */
error_code_t im_net_wifi_save_config(void);

/**
 * @brief Set the persisted Wi-Fi enable flag in RAM
 * @return IM_OK on success, IM_ERR_NOT_READY when the module is not
 *         initialised. Call im_net_wifi_save_config() to persist it.
 */
error_code_t im_net_wifi_set_enabled(bool enabled);

/**
 * @brief Add or update a profile and make it the active one
 *
 * A profile with the same SSID has its credentials replaced; otherwise a new
 * one is appended (or, when the table is full, the active slot is overwritten).
 * Either way the profile becomes the active one.
 *
 * The credentials are stored verbatim. Overlong input is rejected rather than
 * truncated: a truncated password would be accepted here and then silently
 * fail (or, worse, belong to a different network) at join time.
 *
 * Changes RAM only; im_net_wifi_save_config() persists them.
 *
 * @param ssid     Network name, 1..IM_NET_WIFI_SSID_MAX_LEN - 1 bytes
 * @param password Passphrase, at most IM_NET_WIFI_PWD_MAX_LEN - 1 bytes;
 *                 NULL or "" for an open network
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for a NULL/empty SSID or an
 *         overlong SSID or password, IM_ERR_NOT_READY when the module is not
 *         initialised
 */
error_code_t im_net_wifi_set_profile(const char *ssid,
                                            const char *password);

/**
 * @brief Select the active profile
 *
 * Explicitly selects the user's preferred profile. Automatic reconnection
 * failover does not call this: a fallback must not replace the preferred
 * network. The caller saves separately.
 *
 * @param index Profile index
 * @return IM_OK on success, IM_ERR_NOT_READY when the module is not
 *         initialised, IM_ERR_NOT_FOUND when the index holds no profile
 */
error_code_t im_net_wifi_set_active_profile(uint8_t index);

/** Number of stored profiles */
uint8_t im_net_wifi_get_profile_count(void);

/** Currently active profile index (0 when there is none) */
uint8_t im_net_wifi_get_active_profile(void);

/** Whether Wi-Fi is enabled in the persisted configuration */
bool im_net_wifi_is_enabled(void);

/**
 * @brief Get the credentials of one profile
 *
 * INTERNAL USE BY im_net_wifi_service.c ONLY. The result must never be logged, put
 * into an event or returned by a query interface.
 *
 * @param index          Profile index
 * @param ssid           Output SSID buffer (may be NULL)
 * @param ssid_size      Size of the SSID buffer
 * @param password       Output password buffer (may be NULL)
 * @param password_size  Size of the password buffer
 * @return IM_OK on success, IM_ERR_NOT_READY when the module is not
 *         initialised, IM_ERR_NOT_FOUND for an unknown index or an empty SSID
 */
error_code_t im_net_wifi_get_profile(uint8_t index, char *ssid,
                                            size_t ssid_size, char *password,
                                            size_t password_size);

#ifdef __cplusplus
}
#endif

#endif /* IM_NET_WIFI_CONFIG_H */
