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

#include "c_mmi.h"
#include "c_mmi_cmd.h"
#include "c_mmi_cmd_voice_translate.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

static c_mmi_cmd_event_callback _voice_translate_cb = NULL;
static int32_t _mm_open_voice_translate_func(char *json_str, char *req_id)
{
    (void)json_str;
    c_mmi_agent_takeover(1);
    if (_voice_translate_cb) _voice_translate_cb(C_MMI_CMD_VOICE_TRANSLATE_START, req_id, NULL);

    return UTIL_SUCCESS;
}

static int32_t _mm_cancel_voice_translate_func(char *json_str, char *req_id)
{
    (void)json_str;
    c_mmi_agent_takeover(0);
    if (_voice_translate_cb) _voice_translate_cb(C_MMI_CMD_VOICE_TRANSLATE_END, req_id, NULL);

    return UTIL_SUCCESS;
}

int32_t c_mmi_cmd_voice_translate_register(c_mmi_cmd_event_callback cb)
{
    _voice_translate_cb = cb;

    c_mm_cmd_register(C_MM_DOMAIN_VOICE_TRANS_STR,    "open_voice_translate",             _mm_open_voice_translate_func);
    c_mm_cmd_register(C_MM_DOMAIN_VOICE_TRANS_STR,    "cancel_voice_translate",           _mm_cancel_voice_translate_func);

    UTIL_LOG_W("ao no support yet!!!");
    return UTIL_SUCCESS;
}
