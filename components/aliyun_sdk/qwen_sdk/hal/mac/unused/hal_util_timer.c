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

#include "nrfx_timer.h"

#include "c_utils.h"
#include "hal_util_timer.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#define TIMER_INST_IDX 1

static util_timer_handle_func _timer_handle = NULL;
static uint32_t _repeat_count = 0;

// 定时器中断处理函数
static void timer_handler(nrf_timer_event_t event_type, void * p_context)
{
    nrfx_timer_t timer_inst = NRFX_TIMER_INSTANCE(TIMER_INST_IDX);

    // UTIL_LOG_D("event_type %d", event_type);
    if(event_type == NRF_TIMER_EVENT_COMPARE0) {
        if (_timer_handle) {
            _timer_handle();
        }
        // if (_repeat_count--) {
        //     UTIL_LOG_D("_repeat_count %d", _repeat_count);
        //     nrfx_timer_enable(&timer_inst);
        // }
    }
}

// 初始化定时器
int32_t util_timer_init(uint32_t time_us, uint32_t repeat_count, util_timer_handle_func timer_handle)
{
    int32_t err;
    nrfx_timer_t timer_inst = NRFX_TIMER_INSTANCE(TIMER_INST_IDX);
    nrfx_timer_config_t config = NRFX_TIMER_DEFAULT_CONFIG(NRF_TIMER_BASE_FREQUENCY_16MHZ);
    uint32_t desired_ticks;

    IRQ_CONNECT(NRFX_IRQ_NUMBER_GET(NRF_TIMER_INST_GET(TIMER_INST_IDX)), IRQ_PRIO_LOWEST,
                NRFX_TIMER_INST_HANDLER_GET(TIMER_INST_IDX), 0, 0);

    _repeat_count = repeat_count;
    config.bit_width = NRF_TIMER_BIT_WIDTH_32;

    err = nrfx_timer_init(&timer_inst, &config, timer_handler);
    if (err != NRFX_SUCCESS) {
        UTIL_LOG_E("err %d", err);
        return UTIL_ERR_FAIL;
    }

    nrfx_timer_clear(&timer_inst);
    _timer_handle = timer_handle;

    /* Creating variable desired_ticks to store the output of nrfx_timer_ms_to_ticks function */
    desired_ticks = nrfx_timer_us_to_ticks(&timer_inst, time_us);

    /*
     * Setting the timer channel NRF_TIMER_CC_CHANNEL0 in the extended compare mode to stop the timer and
     * trigger an interrupt if internal counter register is equal to desired_ticks.
     */
    nrfx_timer_extended_compare(&timer_inst, NRF_TIMER_CC_CHANNEL0, desired_ticks,
                                NRF_TIMER_SHORT_COMPARE0_CLEAR_MASK, true);

    nrfx_timer_enable(&timer_inst);
    // UTIL_LOG_I("Timer status: %s", nrfx_timer_is_enabled(&timer_inst) ? "enabled" : "disabled");
    UTIL_LOG_D("done");

    return UTIL_SUCCESS;
}
