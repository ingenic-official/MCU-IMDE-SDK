/*
 * Copyright C 2024 Alibaba Group Holding Ltd.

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

#ifndef _C_BUTTON_H_
#define _C_BUTTON_H_

#include "c_utils.h"

#include "hal_button.h"

#define C_BUTTON_DEFAULT_TIME_DEBOUNCE      50
#define C_BUTTON_DEFAULT_TIME_CLICK         200
#define C_BUTTON_DEFAULT_TIME_LONG_PRESS    2000
#define C_BUTTON_DEFAULT_TIME_REPEAT        1000

#define BUTTON_PIN_INVALID                  0xFFFFFFFF

enum {
    C_BUTTON1,
    C_BUTTON2,
    C_BUTTON3,
    C_BUTTON4,
    C_BUTTON5,
    C_BUTTON6,
    C_BUTTON_COUNT,
};

enum {
    C_BUTTON_GPIO_LOW,
    C_BUTTON_GPIO_HIGH,
};

enum {
    C_BUTTON_GPIO_DOWN,
    C_BUTTON_GPIO_UP,

    C_BUTTON_EVENT_DOWN,
    C_BUTTON_EVENT_UP,
    C_BUTTON_EVENT_CLICK,
    C_BUTTON_EVENT_LONGPRESS,
};

typedef int32_t (*c_button_down_func)(uint8_t count);
typedef int32_t (*c_button_up_func)(void);
typedef int32_t (*c_button_click_func)(uint8_t count);
typedef int32_t (*c_button_longpress_func)(void);

int32_t c_button_irq_handle(uint8_t button_id, uint8_t gpio);

int32_t c_button_set_debounce_time(uint32_t time_ms);
int32_t c_button_set_click_time(uint32_t time_ms);
int32_t c_button_set_longpress_time(uint32_t time_ms);
int32_t c_button_set_repeat_time(uint32_t time_ms);
int32_t c_button_init_pin(uint8_t button_id, uint32_t button_pin);
int32_t c_button_register_func_down(uint8_t button_id, c_button_down_func func);
int32_t c_button_register_func_up(uint8_t button_id, c_button_up_func func);
int32_t c_button_register_func_click(uint8_t button_id, c_button_click_func func);
int32_t c_button_register_func_longpress(uint8_t button_id, c_button_longpress_func func);

#endif
