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

#include "c_utils.h"
#include "c_button.h"
#include "c_event.h"
#include "c_event.h"
#include "c_recorder.h"
#include "c_player.h"

#include "c_mmi.h"

#include "app_module.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

// key code
// https://developer.mozilla.org/zh-CN/docs/Web/API/KeyboardEvent/code#code_values

#define kVK_ANSI_1 (0x12)
#define kVK_ANSI_2 (0x13)
#define kVK_Space (0x31)
#define kVK_Command (0x37)
#define kVK_Option (0x3A)
#define kVK_Control (0x3B)
#define kVK_NumPad0 (0x52)	

#define BUTTON_KEY1 kVK_Option      // 左 option/alt
#define BUTTON_KEY2 kVK_Control     // 左 command/windows
#define BUTTON_KEY3 kVK_Space       // 空格按键，在终端模式下可能不起效
#define BUTTON_KEY4 kVK_NumPad0     // 小键盘‘0’，在终端模式下可能不起效

extern int32_t app_mmi_stop(void);

static int32_t _button1_down(uint8_t count)
{
    UTIL_LOG_D("count %d", count);

    if (c_mmi_get_work_mode() == C_MMI_MODE_PUSH2TALK) {
        c_mmi_agent_takeover(0);
        c_player_stop();
        c_mmi_speech_start();
    }

    return UTIL_SUCCESS;
}

static int32_t _button1_up(void)
{
    UTIL_LOG_D();

    if (c_mmi_get_work_mode() == C_MMI_MODE_PUSH2TALK) {
        c_recorder_stop();
        c_mmi_speech_end();
    }

    return UTIL_SUCCESS;
}

static int32_t _button1_click(uint8_t count)
{
    UTIL_LOG_D("count %d", count);

    if (c_mmi_get_work_mode() == C_MMI_MODE_TAP2TALK) {
        c_mmi_agent_takeover(0);
        c_player_stop();
        c_mmi_speech_start();
    }

    return UTIL_SUCCESS;
}

static int32_t _button2_click(uint8_t count)
{
    UTIL_LOG_D("count %d", count);

    if (c_mmi_get_work_mode() == C_MMI_MODE_TAP2TALK) {
        app_mmi_stop();
        c_player_stop();
        c_recorder_stop();
        // c_mmi_speech_pause();
    }

    return UTIL_SUCCESS;
}

static int32_t _button3_click(uint8_t count)
{
    UTIL_LOG_D("count %d", count);

    // extern void _mem_dump_print(void);
    // _mem_dump_print();
    return UTIL_SUCCESS;
}

static int32_t _button4_click(uint8_t count)
{
    UTIL_LOG_D("count %d", count);
    // extern int32_t _wss_deinit(void);
    // _wss_deinit();
    return UTIL_SUCCESS;
}

int qwen_main(void)
{
    // 按键初始化
    c_event_init();
    c_button_set_debounce_time(20);
    c_button_set_click_time(100);
    c_button_set_longpress_time(500);

    c_button_init_pin(C_BUTTON1, BUTTON_KEY1);
    c_button_init_pin(C_BUTTON2, BUTTON_KEY2);
    c_button_init_pin(C_BUTTON3, BUTTON_KEY3);
    c_button_init_pin(C_BUTTON4, BUTTON_KEY4);

    c_button_register_func_down(C_BUTTON1, _button1_down);
    c_button_register_func_up(C_BUTTON1, _button1_up);
    c_button_register_func_click(C_BUTTON1, _button1_click);
    c_button_register_func_click(C_BUTTON2, _button2_click);
    c_button_register_func_click(C_BUTTON3, _button3_click);
    c_button_register_func_click(C_BUTTON4, _button4_click);

    app_mmi_run();
    //a2d_application_run();
    
    while (1) {
        util_msleep(10);
    }

    return 0;
}
