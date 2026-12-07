/*
 * Copyright 2025 Alibaba Group Holding Ltd.

 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at

 *     http://www.apache.org/licenses/LICENSE-2.0

 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "c_mmi_cmd.h"
#include "c_mmi_cmd_screen.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

static c_mmi_cmd_event_callback _screen_cb = NULL;

// 多模态链路: screen_off
static int32_t _mm_screen_off_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_screen_cb) _screen_cb(C_MMI_CMD_SCREEN_OFF, req_id, NULL);
    UTIL_LOG_D("screen_off_func");
    return UTIL_SUCCESS;
}

// 多模态链路: screen_shot
static int32_t _mm_screen_shot_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_screen_cb) _screen_cb(C_MMI_CMD_SCREEN_SHOT, req_id, NULL);
    UTIL_LOG_D("screen_shot_func");
    return UTIL_SUCCESS;
}

// 多模态链路: screen_recording
static int32_t _mm_screen_recording_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_screen_cb) _screen_cb(C_MMI_CMD_SCREEN_RECORDING, req_id, NULL);
    UTIL_LOG_D("screen_recording_func");
    return UTIL_SUCCESS;
}

// 多模态链路: stop_screen_recording
static int32_t _mm_stop_screen_recording_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_screen_cb) _screen_cb(C_MMI_CMD_SCREEN_STOP_RECORDING, req_id, NULL);
    UTIL_LOG_D("stop_screen_recording_func");
    return UTIL_SUCCESS;
}

int32_t c_mmi_cmd_screen_register(c_mmi_cmd_event_callback cb)
{
    _screen_cb = cb;

    // 多模态链路
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "screen_off",            _mm_screen_off_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "screen_shot",           _mm_screen_shot_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "screen_recording",      _mm_screen_recording_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "stop_screen_recording", _mm_stop_screen_recording_func);

    UTIL_LOG_I("done");
    return UTIL_SUCCESS;
}
