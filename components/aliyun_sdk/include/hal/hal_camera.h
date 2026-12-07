/*
* Copyright 2025 Alibaba Group Holding Ltd.
* Licensed under the Apache License, Version 2.0 (the "License");
* you may not use this file except in compliance with the License.
* You may obtain a copy of the License at
*     http: *www.apache.org/licenses/LICENSE-2.0
* Unless required by applicable law or agreed to in writing, software
* distributed under the License is distributed on an "AS IS" BASIS,
* WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
* See the License for the specific language governing permissions and
* limitations under the License.
*/
#ifndef __HAL_CAMERA_H_
#define __HAL_CAMERA_H_

#ifdef __cplusplus
extern "C" {
#endif

#include "c_utils.h"

// int32_t hal_camera_init(void);
// int32_t hal_camera_deinit(void);
int32_t hal_camera_open(void);
int32_t hal_camera_close(void);
// int32_t hal_camera_async_get(void);
// char* hal_camera_get(void);

int32_t hal_camera_capture(uint8_t *p_data, uint32_t *size);

#ifdef __cplusplus
}
#endif
#endif