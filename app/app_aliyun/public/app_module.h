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

#ifndef __APP_MODULE_H__
#define __APP_MODULE_H__

#include "c_utils.h"
#include "c_https_task.h"

typedef enum { ALI_CLOUD_DISCONNECTED = 0, ALI_CLOUD_CONNECTED } ali_cloud_status;
int im_aliyun_cloud_get_status(void);

int32_t app_mmi_init(void);
int32_t app_mmi_run(void);
int32_t app_mmi_stop(void);
int32_t app_mmi_disconnect(void);

int32_t app_json_config_update(void);
int32_t app_json_config_save(void);

// int32_t wy_music_app_init(void);
// int32_t wy_music_app_deinit(void);

// int32_t app_mm_cmd_init(void);
// int32_t app_tool_call_init(void);

// int32_t app_mm_vl_init(void);
// int32_t a2d_application_run(void);

int32_t app_license_run(void);
https_req_t *app_license_register(https_req_t *req);

int32_t app_cmd_init(void);

int32_t app_visual_init(void);

int32_t ali_mmi_deinit(void);


#endif
