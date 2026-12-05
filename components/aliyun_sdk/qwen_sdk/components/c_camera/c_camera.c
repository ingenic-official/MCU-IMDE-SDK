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
#include "c_camera.h"
#include "hal_camera.h"

#include "util_double_buffer.h"
#include "hal_util_task.h"
#include "c_visual.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#define CAMERA_TASK_PRIORITY    (C_UTIL_TASK_PRIO_BASE + 3)
#define CAMERA_STACK_SIZE       (80 * 1024)
#define CAMERA_BUFFER_SIZE      (180 * 1024)
#define CAMERA_DROP_NUM         (4)

typedef struct {
    uint8_t camera_initd;
    uint8_t camera_work;

    util_task_t* task;
    uint8_t task_running;
    uint8_t drop_img_num;
} _camera_info_t;

static _camera_info_t _camera_info = { 0 };

static void _camera_task_entry(void* params)
{
    (void)params;
    int32_t err;
    uint8_t *buffer;
    uint32_t buffer_size;
    static uint8_t err_count = 0;

    while (_camera_info.task_running) {
        if (_camera_info.camera_work == 0) {
            util_msleep(20);
            continue;
        }

        buffer = c_visual_image_get_buffer(&buffer_size);
        if (buffer == NULL) {
            UTIL_LOG_D("get buffer fail");
            util_msleep(20);
            continue;
        }
        err = hal_camera_capture(buffer, &buffer_size);
        if (err) {
            if (err_count++ >= 5) {
                _camera_info.camera_work = 0;
                UTIL_LOG_D("disable camera when err >= 5");
                err_count = 0;
            }
            UTIL_LOG_D("capture fail");
            util_msleep(20);
            continue;
        }
        err_count = 0;

        // UTIL_LOG_I("capture success");
        if (_camera_info.drop_img_num) {
            UTIL_LOG_I("drop [%d]", _camera_info.drop_img_num);
            _camera_info.drop_img_num--;
            continue;
        }

        c_visual_image_action(buffer_size);

        c_visual_task_handle();
    }

    util_task_t* del_task = _camera_info.task;

    memset(&_camera_info, 0, sizeof(_camera_info));
    hal_camera_close();

    UTIL_LOG_I("task will exit");
    util_task_delete(del_task);
}

int32_t c_camera_init(void)
{
    if (_camera_info.camera_initd) {
        return UTIL_SUCCESS;
    }

    memset(&_camera_info, 0, sizeof(_camera_info));
    _camera_info.drop_img_num = CAMERA_DROP_NUM;

    hal_camera_open();
    _camera_info.task_running = 1;
    _camera_info.task = util_task_create("CAMERA", CAMERA_TASK_PRIORITY, CAMERA_STACK_SIZE, _camera_task_entry, NULL);

    _camera_info.camera_initd = 1;
    UTIL_LOG_I("done");

    return UTIL_SUCCESS;
}

int32_t c_camera_open(void)
{
    if (_camera_info.camera_initd == 0) {
        c_camera_init();
    }
    if (_camera_info.camera_work) {
        UTIL_LOG_D("already");
        return UTIL_SUCCESS;
    }

    c_visual_data_reset();
    hal_camera_open();
    _camera_info.drop_img_num = CAMERA_DROP_NUM;
    _camera_info.camera_work = 1;
    UTIL_LOG_I("done");

    return UTIL_SUCCESS;
}

int32_t c_camera_close(void)
{
    if (_camera_info.camera_initd == 0) {
        UTIL_LOG_E("no inited");
        return UTIL_ERR_NO_INIT;
    }
    if (_camera_info.camera_work == 0) {
        UTIL_LOG_D("already");
        return UTIL_SUCCESS;
    }

    _camera_info.camera_work = 0;
    hal_camera_close();
    UTIL_LOG_I("done");

    return UTIL_SUCCESS;
}

int32_t c_camera_deinit(void)
{
    if (_camera_info.camera_initd == 0) {
        UTIL_LOG_D("already");
        return UTIL_SUCCESS;
    }

    _camera_info.task_running = 0;
    UTIL_LOG_I("prepare");

    return UTIL_SUCCESS;
}
