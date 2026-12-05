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

#include <hal/nrf_gpio.h>

#include "hal_util_gpio.h"

// static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

int32_t util_gpio_init(uint32_t pin, uint8_t dir, uint8_t lv, uint8_t pull)
{
    if (dir == GPIO_DIR_OUTPUT) {
        nrf_gpio_cfg_output(pin);
        if (lv == GPIO_LV_HIGH) {
            nrf_gpio_pin_set(pin);
        } else {
            nrf_gpio_pin_clear(pin);
        }
    } else {
        switch (pull) {
            case GPIO_PULL_UP:
                nrf_gpio_cfg_input(pin, NRF_GPIO_PIN_PULLUP);
                break;
            case GPIO_PULL_DOWN:
                nrf_gpio_cfg_input(pin, NRF_GPIO_PIN_PULLDOWN);
                break;
            case GPIO_PULL_UNSET:
                nrf_gpio_cfg_input(pin, NRF_GPIO_PIN_NOPULL);
                break;
            default:
                break;
        }
    }

    return UTIL_SUCCESS;
}
int32_t util_gpio_high(uint32_t pin);
int32_t util_gpio_low(uint32_t pin);

int32_t util_gpio_toggle(uint32_t pin)
{
    // UTIL_LOG_D("%d", pin);
    nrf_gpio_pin_toggle(pin);

    return UTIL_SUCCESS;
}

uint8_t util_gpio_read(uint32_t pin)
{
    uint8_t lv;

    lv = nrf_gpio_pin_read(pin);
    if (lv) {
        return GPIO_LV_HIGH;
    } else {
        return GPIO_LV_LOW;
    }
}

uint8_t util_gpio_out_read(uint32_t pin)
{
    uint8_t out;

    out = nrf_gpio_pin_out_read(pin);
    if (out) {
        return GPIO_LV_HIGH;
    } else {
        return GPIO_LV_LOW;
    }
}