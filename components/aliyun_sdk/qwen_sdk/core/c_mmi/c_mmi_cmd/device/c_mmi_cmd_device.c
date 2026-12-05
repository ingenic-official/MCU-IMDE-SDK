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
#include "c_mmi_cmd_device.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

static c_mmi_cmd_event_callback _device_cb = NULL;

// 多模态链路: shutdown
static int32_t _mm_shutdown_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_device_cb) _device_cb(C_MMI_CMD_DEVICE_SHUTDOWN, req_id, NULL);
    UTIL_LOG_D("shutdown_func");
    return UTIL_SUCCESS;
}

// 多模态链路: quit
static int32_t _mm_quit_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_device_cb) _device_cb(C_MMI_CMD_DEVICE_QUIT, req_id, NULL);
    UTIL_LOG_D("quit_func");
    return UTIL_SUCCESS;
}

// 多模态链路: back
static int32_t _mm_back_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_device_cb) _device_cb(C_MMI_CMD_DEVICE_BACK, req_id, NULL);
    UTIL_LOG_D("back_func");
    return UTIL_SUCCESS;
}

// 多模态链路: confirm
static int32_t _mm_confirm_func(char *json_str, char *req_id)
{
    c_mmi_cmd_device_confirm_param_t param = { .record = false };
    bool param_found = false;

    cJSON *root = cJSON_Parse(json_str);
    if (root) {
        uint32_t param_size = cJSON_GetArraySize(root);
        for (uint32_t i = 0; i < param_size; i++) {
            cJSON *item = cJSON_GetArrayItem(root, i);
            if (!cJSON_IsObject(item)) continue;

            cJSON *name = cJSON_GetObjectItemCaseSensitive(item, "name");
            if (cJSON_IsString(name) && strcmp(name->valuestring, "record") == 0) {
                cJSON *value = cJSON_GetObjectItemCaseSensitive(item, "normValue");
                if (!cJSON_IsString(value)) {
                    value = cJSON_GetObjectItemCaseSensitive(item, "value");
                }
                if (cJSON_IsString(value) && strcasecmp(value->valuestring, "True") == 0) {
                    param.record = true;
                }
                param_found = true;
                break;
            }
        }
        cJSON_Delete(root);
    }

    if (_device_cb) {
        if (param_found) {
            _device_cb(C_MMI_CMD_DEVICE_CONFIRM, req_id, &param);
            UTIL_LOG_D("confirm_func with record=%d", param.record);
        } else {
            _device_cb(C_MMI_CMD_DEVICE_CONFIRM, req_id, NULL);
            UTIL_LOG_D("confirm_func without record param");
        }
    }
    return UTIL_SUCCESS;
}

// 多模态链路: cancel
static int32_t _mm_cancel_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_device_cb) _device_cb(C_MMI_CMD_DEVICE_CANCEL, req_id, NULL);
    UTIL_LOG_D("cancel_func");
    return UTIL_SUCCESS;
}

// 多模态链路: select
static int32_t _mm_select_func(char *json_str, char *req_id)
{
    c_mmi_cmd_device_select_param_t param = { 0 };
    bool param_found = false;

    cJSON *root = cJSON_Parse(json_str);
    if (root) {
        uint32_t param_size = cJSON_GetArraySize(root);
        for (uint32_t i = 0; i < param_size; i++) {
            cJSON *item = cJSON_GetArrayItem(root, i);
            if (!cJSON_IsObject(item)) continue;

            cJSON *name = cJSON_GetObjectItemCaseSensitive(item, "name");
            if (cJSON_IsString(name) && strcmp(name->valuestring, "index") == 0) {
                cJSON *value = cJSON_GetObjectItemCaseSensitive(item, "normValue");
                if (!cJSON_IsString(value)) {
                    value = cJSON_GetObjectItemCaseSensitive(item, "value");
                }
                if (cJSON_IsString(value)) {
                    param.index = atoi(value->valuestring);
                }
                param_found = true;
                break;
            }
        }
        cJSON_Delete(root);
    }

    if (_device_cb) {
        if (param_found) {
            _device_cb(C_MMI_CMD_DEVICE_SELECT, req_id, &param);
            UTIL_LOG_D("select_func with index=%u", param.index);
        } else {
            _device_cb(C_MMI_CMD_DEVICE_SELECT, req_id, NULL);
            UTIL_LOG_D("select_func without index param");
        }
    }
    return UTIL_SUCCESS;
}

// 多模态链路: check_battery
static int32_t _mm_check_battery_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_device_cb) _device_cb(C_MMI_CMD_DEVICE_CHECK_BATTERY, req_id, req_id);
    UTIL_LOG_D("check_battery_func");
    return UTIL_SUCCESS;
}

// 语音应用链路: 获取参数值
static int32_t _ao_get_value(char *param, char *name, uint32_t *value)
{
    cJSON *p_cjson = cJSON_Parse(param);

    if (p_cjson == NULL) {
        UTIL_LOG_E("cJSON_Parse failed [%s]", param);
        return UTIL_ERR_FAIL;
    }

    cJSON *value_str = cJSON_GetObjectItem(p_cjson, name);
    if (cJSON_IsString(value_str)) {
        *value = atoi(value_str->valuestring);
        cJSON_Delete(p_cjson);
        return UTIL_SUCCESS;
    }

    cJSON_Delete(p_cjson);
    return UTIL_ERR_FAIL;
}

// 语音应用链路: BACK
static int32_t _ao_back_func(char *param, char *req_id)
{
    (void)param;
    if (_device_cb) _device_cb(C_MMI_CMD_DEVICE_BACK, req_id, NULL);
    UTIL_LOG_D("BACK");
    return UTIL_SUCCESS;
}

// 语音应用链路: CONFIRM
static int32_t _ao_confirm_func(char *param, char *req_id)
{
    (void)param;
    if (_device_cb) _device_cb(C_MMI_CMD_DEVICE_CONFIRM, req_id, NULL);
    UTIL_LOG_D("CONFIRM");
    return UTIL_SUCCESS;
}

// 语音应用链路: CANCEL
static int32_t _ao_cancel_func(char *param, char *req_id)
{
    (void)param;
    if (_device_cb) _device_cb(C_MMI_CMD_DEVICE_CANCEL, req_id, NULL);
    UTIL_LOG_D("CANCEL");
    return UTIL_SUCCESS;
}

// 语音应用链路: SELECT
static int32_t _ao_select_func(char *param, char *req_id)
{
    c_mmi_cmd_device_select_param_t sel_param = {0};
    int32_t err;

    err = _ao_get_value(param, "index", &sel_param.index);
    if (err) {
        // 无参数时也发送事件
        if (_device_cb) _device_cb(C_MMI_CMD_DEVICE_SELECT, req_id, NULL);
        UTIL_LOG_D("SELECT without index");
        return UTIL_SUCCESS;
    }

    UTIL_LOG_D("SELECT with index=%u", sel_param.index);
    if (_device_cb) _device_cb(C_MMI_CMD_DEVICE_SELECT, req_id, &sel_param);
    return UTIL_SUCCESS;
}

// 语音应用链路: CHECK_battery
static int32_t _ao_check_battery_func(char *param, char *req_id)
{
    (void)param;
    if (_device_cb) _device_cb(C_MMI_CMD_DEVICE_CHECK_BATTERY, req_id, NULL);
    UTIL_LOG_D("CHECK_battery");
    return UTIL_SUCCESS;
}

int32_t c_mmi_cmd_device_register(c_mmi_cmd_event_callback cb)
{
    _device_cb = cb;

    // 多模态链路
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "shutdown",      _mm_shutdown_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "quit",          _mm_quit_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "back",          _mm_back_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "confirm",       _mm_confirm_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "cancel",        _mm_cancel_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "select",        _mm_select_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "check_battery", _mm_check_battery_func);

    // 语音应用链路
    c_ao_cmd_register("BACK",          _ao_back_func);
    c_ao_cmd_register("CONFIRM",       _ao_confirm_func);
    c_ao_cmd_register("CANCEL",        _ao_cancel_func);
    c_ao_cmd_register("SELECT",        _ao_select_func);
    c_ao_cmd_register("CHECK_battery", _ao_check_battery_func);

    UTIL_LOG_I("done");
    return UTIL_SUCCESS;
}
