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
/**
  *FileName:   c_camera.h
  *Date:       2025-07-11 16:52:18
  *Version:    1.0
  *Path:       qwen_sdk/internal/c_camera/c_camera.h
*/
#ifndef __C_CAMERA_H_
#define __C_CAMERA_H_

#include "c_utils.h"
#ifdef __cplusplus
extern "C" {
#endif

    
int32_t c_camera_init(void);
int32_t c_camera_open(void);
int32_t c_camera_deinit(void);
int32_t c_camera_close(void);
// int32_t c_camera_async_get(void);
// char* c_camera_get(void);

int32_t c_camera_get_image_buffer(uint8_t **image, uint32_t *size);
int32_t c_camera_unlock_buffer(void);

#ifdef __cplusplus
}
#endif
#endif