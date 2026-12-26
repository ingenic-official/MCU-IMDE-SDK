/*
 * Copyright C 2024 Alibaba Group Holding Ltd.

 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at

 *     http://www.apache.org/licenses/LICENSE-2.0

 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/**
 * @file app_module.h
 * @brief Application interfaces for the Aliyun SDK integration.
 */

#ifndef __APP_MODULE_H__
#define __APP_MODULE_H__

#include "c_utils.h"
#include "c_https_task.h"

/** @brief Cloud connection status: disconnected (0) or connected (1). */
typedef enum { ALI_CLOUD_DISCONNECTED = 0, ALI_CLOUD_CONNECTED } ali_cloud_status;
/**
 * @brief Read the cloud connection status.
 * @return A value from @ref ali_cloud_status.
 */
int im_aliyun_cloud_get_status(void);

/**
 * @brief Configure the SDK, command handlers, and audio paths.
 * @retval UTIL_SUCCESS SDK configuration completed.
 * @retval UTIL_ERR_FAIL The audio queue could not be registered.
 */
int32_t app_mmi_init(void);
/**
 * @brief Start the cloud session once network identity and configuration are available.
 * @retval UTIL_SUCCESS The startup request was issued.
 * @retval UTIL_ERR_UNDEFINE Required configuration or network identity is unavailable.
 */
int32_t app_mmi_run(void);
/**
 * @brief Stop queued session playback.
 * @return UTIL_SUCCESS.
 */
int32_t app_mmi_stop(void);
/**
 * @brief Request disconnection of the cloud WebSocket.
 * @return UTIL_SUCCESS.
 */
int32_t app_mmi_disconnect(void);

/**
 * @brief Load JSON settings and apply them to the SDK.
 * @return UTIL_SUCCESS after applying the file, or a utility error code if it cannot be read.
 */
int32_t app_json_config_update(void);
/**
 * @brief Save the SDK configuration as JSON.
 * @retval UTIL_SUCCESS The configuration file was opened and processed.
 * @retval UTIL_ERR_FAIL The configuration file could not be opened.
 */
int32_t app_json_config_save(void);

/** @brief Start license handling when license support is enabled. */
int32_t app_license_run(void);
/**
 * @brief Prepare an HTTPS request for license registration.
 * @param[in,out] req HTTPS request for the registration.
 * @return The license registration request.
 */
https_req_t *app_license_register(https_req_t *req);

/**
 * @brief Register the enabled cloud command handlers.
 * @return UTIL_SUCCESS. Failed registrations are reported in the log and can be retried.
 */
int32_t app_cmd_init(void);

/** @brief Initialize the visual interaction module. */
int32_t app_visual_init(void);

/**
 * @brief Release the SDK WebSocket and audio queue resources.
 * @return 0.
 */
int32_t ali_mmi_deinit(void);


#endif
