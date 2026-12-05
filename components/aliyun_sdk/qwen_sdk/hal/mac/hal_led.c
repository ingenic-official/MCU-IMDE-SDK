/*
 * Copyright C 2024 Alibaba Group Holding Ltd.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http: *www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "hal_led.h"
static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

int32_t hal_led_register(uint32_t led_pin)
{
    /*
     * 在macOS环境中，我们没有可直接操作的GPIO引脚。
     * 因此，我们通过打印日志来模拟硬件抽象层(HAL)的行为。
     */
    UTIL_LOG_I("HAL_LED: Simulating registration for pin %lu.", led_pin);

    /* 在模拟环境中，假定注册操作总是成功的。*/
    return UTIL_SUCCESS;
}


int32_t hal_led_set_brightness(uint32_t led_pin, uint8_t brightness)
{
    /*
     * 通过打印日志来模拟设置亮度的行为。
     * 这使得上层逻辑可以在没有物理硬件的情况下进行测试。
     */
    if (brightness >= 0 && brightness <= 255) {
        UTIL_LOG_I("HAL_LED: Simulating setting brightness for pin %lu to %u.", led_pin, brightness);
    } else {
        UTIL_LOG_I("HAL_LED: Invalid brightness value: %u.", brightness);
        return UTIL_ERR_FAIL;
    }

    return UTIL_SUCCESS;
}