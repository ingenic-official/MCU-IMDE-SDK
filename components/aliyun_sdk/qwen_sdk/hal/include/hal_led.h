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
#ifndef __HAL_LED_H_
#define __HAL_LED_H_

#ifdef __cplusplus
extern "C" {
#endif

// #include "c_utils.h"

//注册灯
int32_t hal_led_register(uint32_t led_pin);
//设置亮度
int32_t hal_led_set_brightness(uint32_t led_pin, uint8_t brightness);

#ifdef __cplusplus
}
#endif
#endif