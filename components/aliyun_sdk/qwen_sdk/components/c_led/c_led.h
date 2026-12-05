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
#ifndef __C_LED_H_
#define __C_LED_H_

#ifdef __cplusplus
extern "C" {
#endif
#include "c_utils.h"
#include "hal_led.h"

enum {
    C_LED1,
    C_LED2,
    C_LED3,
    C_LED4,
    C_LED_MAX,//最大灯的数量
};


//注册灯
int32_t c_led_register(uint8_t led_id, uint32_t led_pin);

//注册RGB灯
int32_t c_led_rgb_register(uint8_t led_id ,uint32_t red_pin, uint32_t green_pin, uint32_t blue_pin);

//指定开灯
int32_t c_led_on(uint8_t led_id);

//指定关灯
int32_t c_led_off(uint8_t led_id);

//设置亮度
int32_t c_led_set_brightness(uint8_t led_id, uint8_t brightness);

//设置颜色，仅rgb
int32_t c_led_set_rgb(uint8_t led_id, uint8_t r, uint8_t g, uint8_t b);

//注销灯，不区分灯类型
int32_t c_led_unregister(uint8_t led_id);

#ifdef __cplusplus
}
#endif
#endif