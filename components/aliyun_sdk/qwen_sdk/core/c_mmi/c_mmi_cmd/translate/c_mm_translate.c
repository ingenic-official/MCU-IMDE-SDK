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

// #include "lib_c_mm_translate.h"
#include "c_mm_cmd.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

static uint8_t _is_translate = 0;
static uint8_t _is_translate_recorder = 0;
static c_mmi_cmd_event_callback _user_cb = NULL;

static int32_t _translate_start(cJSON *args)
{
    (void)args;
    _is_translate = 1;
    return UTIL_SUCCESS;
}

int32_t c_mm_translate_register(c_mmi_cmd_event_callback cb)
{
    _user_cb = cb;

    c_mm_cmd_register(C_MM_DOMAIN_TRANSLATE_STR, "open_voice_translate",    _translate_start);

    UTIL_LOG_I("domain translate registered");
    return UTIL_SUCCESS;
}

uint8_t c_mm_translate_working(void)
{
    return _is_translate;
}

int32_t c_mm_translate_recorder_start(void)
{
    _is_translate_recorder = 1;
    return UTIL_SUCCESS;
}

int32_t c_mm_translate_recorder_stop(void)
{
    _is_translate_recorder = 0;
    return UTIL_SUCCESS;
}

uint8_t c_mm_translate_recorder_enable(void)
{
    return _is_translate_recorder;
}