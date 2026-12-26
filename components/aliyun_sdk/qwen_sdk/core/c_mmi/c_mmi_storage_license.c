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

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;
// extern uint8_t _log_level;

static char _api_key[C_MMI_API_KEY_LEN] = { 0 };

#define LICENSE_DATA_SIZE           (256)

int32_t c_mmi_storage_init(void)
{
    int32_t err;

    // license 模式
    uint8_t data[LICENSE_DATA_SIZE] = { 0 };

    err = util_storage_load(data, sizeof(data));
    if (err) {
        UTIL_LOG_E("load storage failed [%d]", err);
        util_storage_erase();
        c_mmi_storage_reset();
        c_mmi_storage_save();

        UTIL_LOG_W("reset done");
        return UTIL_SUCCESS;
    } else {
        return c_license_init(data, sizeof(data), util_now_ms);
    }
}

int32_t c_mmi_storage_reset(void)
{
    return c_license_reset();
}

int32_t c_mmi_storage_save(void)
{
    uint8_t data[LICENSE_DATA_SIZE] = { 0 };
    uint32_t size;

    size = c_license_get_storage_data(data, sizeof(data));
    if (size) {
        util_storage_storage(data, size);
        UTIL_LOG_I("stroage [%d]", size);
    }
    UTIL_LOG_I("ver[0x%08x][%s] done", QWEN_SDK_VERSION_VALUE, QWEN_SDK_VERSION);

    return UTIL_SUCCESS;
}

int32_t c_mmi_storage_set_app_id_str(char *app_id_str)
{
    return c_license_set_app_id_str(app_id_str);
}

int32_t c_mmi_storage_set_api_key(char *api_key)
{
    UTIL_NULL_CHECK(api_key, UTIL_ERR_INVALID_PARAM);

    memcpy(_api_key, api_key, C_MMI_API_KEY_LEN);
    UTIL_LOG_I("api_key\t[%s]", api_key);

    return UTIL_SUCCESS;
}

int32_t c_mmi_storage_set_ws_id(char *ws_id)
{
    UTIL_LOG_E("unsupport");
    return UTIL_ERR_UNSUPPORT;
}

int32_t c_mmi_storage_set_device_name(char *device_name)
{
    return c_license_set_device_name(device_name);
}

int32_t c_mmi_storage_set_dialog_id(char *dialog_id)
{
    return c_license_set_dialog_id(dialog_id);
}

int32_t c_mmi_storage_get_app_id_str(char *app_id_str)
{
    return c_license_get_app_id_str(app_id_str);
}

int32_t c_mmi_storage_get_api_key(char *api_key)
{
    UTIL_NULL_CHECK(api_key, UTIL_ERR_INVALID_PARAM);

    if (_api_key[0] == '\0') {
        UTIL_LOG_E("api key is null");
        return UTIL_ERR_NOT_FOUND;
    }

    memcpy(api_key, _api_key, C_MMI_API_KEY_LEN);
    return UTIL_SUCCESS;
}

int32_t c_mmi_storage_get_ws_id(char *ws_id)
{
    UTIL_LOG_E("unsupport");
    return UTIL_ERR_UNSUPPORT;
}

int32_t c_mmi_storage_get_device_name(char *device_name)
{
    return c_license_get_device_name(device_name);
}

int32_t c_mmi_storage_get_dialog_id(char *dialog_id)
{
    return c_license_get_dialog_id(dialog_id);
}

uint8_t c_mmi_storage_check_app_id(char *app_id)
{
    char app_id_str[C_MMI_APP_ID_STR_LEN];

    c_mmi_storage_get_app_id_str(app_id_str);

    if (strncmp(app_id, app_id_str, C_MMI_APP_ID_STR_LEN) == 0) {
        return 1;
    } else {
        UTIL_LOG_E("app_id err [" PRI_SIZET "][%s]", strlen(app_id), app_id);
        return 0;
    }
}

uint8_t c_mmi_storage_check_device_name(char *device_name)
{
    char dn[C_MMI_DN_STR_MAX];

    c_mmi_storage_get_device_name(dn);
    if (strncmp(device_name, dn, C_MMI_DN_STR_MAX) == 0) {
        return 1;
    } else {
        UTIL_LOG_E("device_name err [" PRI_SIZET "][%s]", strlen(device_name), device_name);
        return 0;
    }
}
