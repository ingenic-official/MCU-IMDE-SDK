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
#include <assert.h>

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;
// extern uint8_t _log_level;

__attribute__((weak)) uint8_t c_license_is_enable(void)
{
    return 0;
}

__attribute__((weak)) int32_t c_license_init(uint8_t *data, uint32_t size, license_time_func time_func)
{
    (void)data;
    (void)size;
    (void)time_func;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) int32_t c_license_reset(void)
{
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) int32_t c_license_set_app_id_str(char *app_id_str)
{
    (void)app_id_str;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) int32_t c_license_get_app_secret(uint8_t *app_secret)
{
    (void)app_secret;
    UTIL_LOG_E("dummy");
    return 0;
}

__attribute__((weak)) int32_t c_license_set_app_secret_str(char *app_secret)
{
    (void)app_secret;
    UTIL_LOG_E("dummy");
    return 0;
}

__attribute__((weak)) int32_t c_license_set_device_name(char *device_name)
{
    (void)device_name;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) int32_t c_license_set_device_secret_str(char *device_secret_str)
{
    (void)device_secret_str;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) int32_t c_license_set_dialog_id(char *dialog_id)
{
    (void)dialog_id;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) int32_t c_license_get_app_id_str(char *app_id_str)
{
    (void)app_id_str;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) int32_t c_license_get_device_name(char *device_name)
{
    (void)device_name;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) int32_t c_license_get_dialog_id(char *dialog_id)
{
    (void)dialog_id;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) uint32_t c_license_get_storage_data(uint8_t *data, uint32_t size)
{
    (void)data;
    (void)size;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) uint8_t c_license_device_is_registered(void)
{
    UTIL_LOG_E("dummy");
    return 0;
}

__attribute__((weak)) int32_t c_license_gen_register_str(char *buffer, uint32_t buffer_size, char *time_ms_str)
{
    (void)buffer;
    (void)buffer_size;
    (void)time_ms_str;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) int32_t c_license_analyze_register_rsp(char *rsp_str)
{
    (void)rsp_str;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) int32_t c_license_gen_get_token_str(char *buffer, uint32_t buffer_size, char *time_ms_str, char *api_key)
{
    (void)buffer;
    (void)buffer_size;
    (void)time_ms_str;
    (void)api_key;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) int32_t c_license_analyze_get_token_rsp(char *rsp_str)
{
    (void)rsp_str;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) uint8_t c_license_is_token_expire(int64_t now_ms)
{
    (void)now_ms;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) int32_t c_license_mmi_gen_signature(char *buffer, uint32_t size, char *timestamp, uint8_t *taskid)
{
    (void)buffer;
    (void)size;
    (void)timestamp;
    (void)taskid;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) int32_t c_license_test_mode(void)
{
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}