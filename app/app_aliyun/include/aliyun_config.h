/** @file
 * @brief Load and apply the device configuration for Aliyun.
 */
#ifndef IM_ALIYUN_CONFIG_H
#define IM_ALIYUN_CONFIG_H

#include <stdbool.h>

#include "c_mmi.h"
#include "c_utils.h"

/** @brief Filesystem path to the private Aliyun configuration. */
#define ALIYUN_PRIVATE_CONFIG_PATH "/fs/aliyun/config.json"

/** @brief Aliyun application identifiers and credentials loaded from JSON. */
typedef struct {
    bool valid; /**< True after validation succeeds; false otherwise. */
    char app_id[C_MMI_APP_ID_STR_LEN + 1]; /**< Null-terminated application identifier. */
    char workspace_id[C_MMI_WORKSPACE_ID_LEN + 1]; /**< Null-terminated workspace identifier. */
    char api_key[C_MMI_API_KEY_LEN + 1]; /**< Null-terminated API key. */
} aliyun_private_config_t;

/**
 * @brief Load and validate the private Aliyun configuration.
 * @param[out] cfg Configuration to populate; its valid flag is set on success.
 * @return UTIL_SUCCESS on success; a utility error code on failure.
 */
int aliyun_private_config_load(aliyun_private_config_t *cfg);
/**
 * @brief Apply a validated Aliyun configuration to MMI storage.
 * @param[in] cfg Configuration to apply; its valid flag must be set.
 * @return UTIL_SUCCESS on success; a nonzero error code on failure.
 */
int aliyun_private_config_apply(const aliyun_private_config_t *cfg);

#endif
