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

#include "hal_camera.h"
#include "photo.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

int32_t hal_camera_close(void)
{
    close_camera();
    return UTIL_SUCCESS;
}

int32_t hal_camera_open(void)
{
    int32_t err;

    err = open_camera();
    if (err) {
        UTIL_LOG_E("[HAL] open camera failed");
        return UTIL_ERR_FAIL;
    }
    return UTIL_SUCCESS;
}

int32_t hal_camera_capture(uint8_t *p_data, uint32_t *size)
{
    int32_t err;

    // UTIL_LOG_D("p_data/size [%p/%p][%d]", p_data, size, *size);
    err = take_photo((char *)p_data, size);

    if (err) {
        UTIL_LOG_E("[HAL] capture failed");
        return UTIL_ERR_FAIL;
    }
    return UTIL_SUCCESS;
}
