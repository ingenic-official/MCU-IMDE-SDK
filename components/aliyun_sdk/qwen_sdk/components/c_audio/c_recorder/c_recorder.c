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

#include "c_recorder.h"
#include "hal_recorder.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

typedef struct _recorder_info_t{
    uint8_t work;
} record_info_t;

static record_info_t _recorder_info = { 0 };

int32_t c_recorder_init(void)
{
    int32_t err;

    err = hal_recorder_init();
    if (err) {
        UTIL_LOG_E("recorder init failed");
        return err;
    }

    _recorder_info.work = 0;
    UTIL_LOG_D("done");

    return UTIL_SUCCESS;
}

int32_t c_recorder_deinit(void)
{
    hal_recorder_deinit();

    return UTIL_SUCCESS;
}

int32_t c_recorder_start(void)
{
    if (_recorder_info.work == 0) {
        hal_recorder_start();
        _recorder_info.work = 1;
        UTIL_LOG_I("done");
    } else {
        UTIL_LOG_I("already");
    }

    return UTIL_SUCCESS;
}

int32_t c_recorder_stop(void)
{
    if (_recorder_info.work) {
        hal_recorder_stop();
        _recorder_info.work = 0;
        UTIL_LOG_I("done");
    } else {
        UTIL_LOG_I("already");
    }
    return UTIL_SUCCESS;
}

uint8_t c_recorder_is_work(void)
{
    return _recorder_info.work;
}

