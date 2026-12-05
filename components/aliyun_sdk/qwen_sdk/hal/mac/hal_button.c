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

#include "c_button.h"
#include "hal_util_task.h"

#include <ApplicationServices/ApplicationServices.h>

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;;

// #define SPACE_KEYCODE 49
#define BUTTON_TASK_PRIORITY    C_UTIL_TASK_PRIO_BASE
#define BUTTON_STACK_SIZE       (3 * 1024)

typedef struct _hal_button_info_t {
    util_task_t *task;
    uint32_t key[C_BUTTON_COUNT];
    uint8_t gpio_lv[C_BUTTON_COUNT];
} hal_button_info_t;

static hal_button_info_t _button_info = { 0 };

static void  _button_task_entry(void *param)
{
    UTIL_LOG_D("param %p", param);

    while (1) {
        for (uint8_t i = 0; i < C_BUTTON_COUNT; i++) {
            if (_button_info.key[i]) {
                uint8_t pressed;
                
                pressed = CGEventSourceKeyState(kCGEventSourceStateHIDSystemState, _button_info.key[i]);
                if (pressed) {
                    if (_button_info.gpio_lv[i] == C_BUTTON_GPIO_HIGH) {
                        c_button_irq_handle(i, C_BUTTON_GPIO_LOW);
                        _button_info.gpio_lv[i] = C_BUTTON_GPIO_LOW;
                    }
                } else {
                    if (_button_info.gpio_lv[i] == C_BUTTON_GPIO_LOW) {
                        c_button_irq_handle(i, C_BUTTON_GPIO_HIGH);
                        _button_info.gpio_lv[i] = C_BUTTON_GPIO_HIGH;
                    }
                }
            }
        }

        util_msleep(20);
        // UTIL_LOG_I("");
    }

    util_task_delete(_button_info.task);

    return;
}

int32_t hal_c_button_init(uint8_t button_id, uint32_t button_pin)
{
    // 启动键盘监听线程
    if (_button_info.task == NULL) {
        _button_info.task = util_task_create("hal_button", BUTTON_TASK_PRIORITY, BUTTON_STACK_SIZE, _button_task_entry, NULL);
        if (_button_info.task == NULL) {
            UTIL_LOG_E("Failed to create listener thread.");
            return UTIL_ERR_INIT_FAIL;
        }
        UTIL_LOG_I("Keyboard listener init Success.");
    }

    _button_info.key[button_id] = button_pin;
    _button_info.gpio_lv[button_id] = C_BUTTON_GPIO_HIGH;

    return UTIL_SUCCESS;
}