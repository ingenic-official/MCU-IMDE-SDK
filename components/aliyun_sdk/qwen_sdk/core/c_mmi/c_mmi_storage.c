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

typedef struct _c_mmi_storage_old_t {
    uint32_t version;
    uint32_t flag;
    char app_id_str[C_MMI_APP_ID_STR_LEN];
    char ws_id[C_MMI_WORKSPACE_ID_LEN];
    char device_name[C_MMI_DN_STR_MAX];                         // 固定长度32字符,实际使用不大于32字符即可
    char dialog_id[C_MMI_DIALOG_ID_LEN];
} c_mmi_storage_old_t;

typedef struct _c_mmi_storage_t {
    uint32_t version;
    uint32_t flag;
    int64_t create_time;
    int64_t modify_time;
    char app_id_str[C_LICENSE_APP_ID_STR_LEN];                  // 固定长度32字节
    uint8_t reserve_1[16];
    char device_name[C_LICENSE_DN_STR_MAX];                     // 固定长度32字符,实际使用不大于32字符即可
    uint8_t reserve_2[36];
    char dialog_id[C_LICENSE_DIALOG_ID_LEN];
    char ws_id[C_MMI_WORKSPACE_ID_LEN];                         // 固定长度20字节
} c_mmi_storage_t;

static c_mmi_storage_t _storage_data = { 0 };
static char _api_key[C_MMI_API_KEY_LEN + 1] = { 0 };

#define LICENSE_DATA_SIZE           (256)

static int32_t _update_storage(c_mmi_storage_old_t *old_data, c_mmi_storage_t *new_data)
{
    UTIL_LOG_I("update storage from old version [0x%08x]", old_data->version);
    
    // 初始化新数据结构
    memset(new_data, 0, sizeof(c_mmi_storage_t));
    
    // 复制旧数据到新结构
    memcpy(new_data->app_id_str, old_data->app_id_str, C_LICENSE_APP_ID_STR_LEN);
    memcpy(new_data->ws_id, old_data->ws_id, C_MMI_WORKSPACE_ID_LEN);
    memcpy(new_data->device_name, old_data->device_name, C_LICENSE_DN_STR_MAX);
    memcpy(new_data->dialog_id, old_data->dialog_id, C_LICENSE_DIALOG_ID_LEN);
    
    // 设置标志位
    new_data->flag = old_data->flag;
    
    // 设置时间戳（使用当前时间）
    new_data->create_time = util_now_ms();
    new_data->modify_time = util_now_ms();
    
    UTIL_LOG_I("storage updated successfully");
    return UTIL_SUCCESS;
}

int32_t c_mmi_storage_init(void)
{
    int32_t err;

    if (c_license_is_enable() == 0) {
        // 非 license 模式
        char tmp[37] = { 0 };

        err = util_storage_load((uint8_t *)&_storage_data, sizeof(_storage_data));
        if (err) {
            util_storage_erase();
            c_mmi_storage_reset();
            c_mmi_storage_save();
        } else {
            if (_storage_data.version == 0xFFFFFFFF && _storage_data.flag == 0xFFFFFFFF) {
                UTIL_LOG_I("storage init, ver\t[0x%08x]", _storage_data.version);
                util_storage_erase();
                c_mmi_storage_reset();
                c_mmi_storage_save();
            } else {
                UTIL_LOG_I("sdk ver\t[0x%08x]", _storage_data.version);
                
                // 检查是否需要版本升级（版本 <= 1.1.0）
                // 1.1.0 的版本值为 0x00010100
                if (_storage_data.version <= 0x00010100) {
                    UTIL_LOG_W("old storage version detected [0x%08x], updating...", _storage_data.version);
                    c_mmi_storage_old_t old_data;

                    memcpy(&old_data, &_storage_data, sizeof(c_mmi_storage_old_t));
                    err = _update_storage(&old_data, &_storage_data);
                    if (err) {
                        UTIL_LOG_E("storage update failed [%d]", err);
                        util_storage_erase();
                        c_mmi_storage_reset();
                    } else {
                        _storage_data.version = QWEN_SDK_VERSION_VALUE;
                        UTIL_LOG_I("storage update completed, new version [0x%08x]", _storage_data.version);
                    }
                    c_mmi_storage_save();
                }
            }
        }

        UTIL_LOG_I("flag\t\t[0x%08x]", _storage_data.flag);
        if (_storage_data.flag & STORAGE_FLAG_APP_ID) {
            err = c_mmi_storage_get_app_id_str(tmp);
            if (!err) {
                UTIL_LOG_I("app_id\t[%s]", tmp);
            }
        }
        if (_storage_data.flag & STORAGE_FLAG_WS_ID) {
            err = c_mmi_storage_get_ws_id(tmp);
            if (!err) {
                UTIL_LOG_I("ws_id\t[%s]", tmp);
            }
        }
        if (_storage_data.flag & STORAGE_FLAG_DEVICE_NAME) {
            err = c_mmi_storage_get_device_name(tmp);
            if (!err) {
                UTIL_LOG_I("device_name\t[%s]", tmp);
            }
        }
        if (_storage_data.flag & STORAGE_FLAG_DIALOG_ID) {
            c_mmi_storage_get_dialog_id(tmp);
            if (!err) {
                UTIL_LOG_I("dialog_id\t[%s]", tmp);
            }
        }

        return UTIL_SUCCESS;
    } else {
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
}

// int32_t c_mmi_storage_wy_music_init(void)
// { 
//     // c_wy_music_mmi_storage_load(&_storage_data.wy_music_storage);
//     return UTIL_SUCCESS;
// }

int32_t c_mmi_storage_reset(void)
{
    if (c_license_is_enable() == 0) {
        // 非 license 模式
        memset(&_storage_data, 0, sizeof(_storage_data));
        _storage_data.version = QWEN_SDK_VERSION_VALUE;

        UTIL_LOG_I("done");

        return UTIL_SUCCESS;
    } else {
        return c_license_reset();
    }
}

int32_t c_mmi_storage_save(void)
{
    if (c_license_is_enable() == 0) {
        // 非 license 模式
        util_storage_storage((uint8_t *)&_storage_data, sizeof(_storage_data));
    } else {
        uint8_t data[LICENSE_DATA_SIZE] = { 0 };
        uint32_t size;

        size = c_license_get_storage_data(data, sizeof(data));
        if (size) {
            util_storage_storage(data, size);
            UTIL_LOG_I("stroage [%d]", size);
        }
    }

    UTIL_LOG_I("ver[0x%08x][%s] done", QWEN_SDK_VERSION_VALUE, QWEN_SDK_VERSION);
    return UTIL_SUCCESS;
}

int32_t c_mmi_storage_set_app_id_str(char *app_id_str)
{
    if (c_license_is_enable() == 0) {
        // 非 license 模式
        if (app_id_str == NULL || strlen(app_id_str) == 0) {
            UTIL_LOG_E("param err [%p]", app_id_str);
            return UTIL_ERR_INVALID_PARAM;
        }

        memcpy(_storage_data.app_id_str, app_id_str, C_MMI_APP_ID_STR_LEN);
        _storage_data.flag |= STORAGE_FLAG_APP_ID;

        UTIL_LOG_I("app_id\t[%s]", app_id_str);

        return UTIL_SUCCESS;
    } else {
        return c_license_set_app_id_str(app_id_str);
    }
}

int32_t c_mmi_storage_set_api_key(char *api_key)
{
    if (api_key == NULL || strlen(api_key) != C_MMI_API_KEY_LEN) {
        UTIL_LOG_E("param err [%p]", api_key);
        return UTIL_ERR_INVALID_PARAM;
    }

    memcpy(_api_key, api_key, C_MMI_API_KEY_LEN);
    UTIL_LOG_I("api_key\t[%s]", api_key);

    return UTIL_SUCCESS;
}

int32_t c_mmi_storage_set_ws_id(char *ws_id)
{
    if (c_license_is_enable() == 0) {
        // 非 license 模式
        if (ws_id == NULL || (strlen(ws_id) != C_MMI_WORKSPACE_ID_LEN && strlen(ws_id) != C_MMI_WORKSPACE_ID_LEN - 1)) {
            UTIL_LOG_E("param err [%p]", ws_id);
            return UTIL_ERR_INVALID_PARAM;
        }

        memcpy(_storage_data.ws_id, ws_id, C_MMI_WORKSPACE_ID_LEN);
        _storage_data.flag |= STORAGE_FLAG_WS_ID;

        UTIL_LOG_I("ws_id\t[%s]", ws_id);

        return UTIL_SUCCESS;
    } else {
        UTIL_LOG_E("unsupport");
        return UTIL_ERR_UNSUPPORT;
        // return c_license_set_ws_id(ws_id);
    }
}

int32_t c_mmi_storage_set_device_name(char *device_name)
{
    if (c_license_is_enable() == 0) {
        // 非 license 模式
        if (device_name == NULL || strlen(device_name) == 0) {
            UTIL_LOG_E("param err [%p]", device_name);
            return UTIL_ERR_INVALID_PARAM;
        }

        memcpy(_storage_data.device_name, device_name, min(strlen(device_name) + 1, C_MMI_DN_STR_MAX));
        _storage_data.flag |= STORAGE_FLAG_DEVICE_NAME;

        UTIL_LOG_I("device_name\t[%s]", device_name);

        return UTIL_SUCCESS;
    } else {
        return c_license_set_device_name(device_name);
    }
}

int32_t c_mmi_storage_set_dialog_id(char *dialog_id)
{
    if (c_license_is_enable() == 0) {
        // 非 license 模式
        if (dialog_id == NULL) {
            UTIL_LOG_E("param err [%p]", dialog_id);
            return UTIL_ERR_INVALID_PARAM;
        }

        if (strlen(dialog_id)) {
            memcpy(_storage_data.dialog_id, dialog_id, min(strlen(dialog_id) + 1, C_MMI_DIALOG_ID_LEN));
            _storage_data.flag |= STORAGE_FLAG_DIALOG_ID;
            UTIL_LOG_I("dialog_id\t[%s]", dialog_id);
        } else {
            _storage_data.flag &= ~STORAGE_FLAG_DIALOG_ID;
            memset(_storage_data.dialog_id, 0, C_MMI_DIALOG_ID_LEN);
            UTIL_LOG_I("reset dialog_id");
        }

        return UTIL_SUCCESS;
    } else {
        return c_license_set_dialog_id(dialog_id);
    }
}

int32_t c_mmi_storage_get_app_id_str(char *app_id_str)
{
    if (c_license_is_enable() == 0) {
        // 非 license 模式
        UTIL_NULL_CHECK(app_id_str, UTIL_ERR_INVALID_PARAM);

        if ((_storage_data.flag & STORAGE_FLAG_APP_ID) == 0) {
            return UTIL_ERR_NOT_FOUND;
        }

        memcpy(app_id_str, _storage_data.app_id_str, C_MMI_APP_ID_STR_LEN);
        return UTIL_SUCCESS;
    } else {
        return c_license_get_app_id_str(app_id_str);
    }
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
    if (c_license_is_enable() == 0) {
        // 非 license 模式
        UTIL_NULL_CHECK(ws_id, UTIL_ERR_INVALID_PARAM);

        if ((_storage_data.flag & STORAGE_FLAG_WS_ID) == 0) {
            return UTIL_ERR_NOT_FOUND;
        }

        memcpy(ws_id, _storage_data.ws_id, C_MMI_WORKSPACE_ID_LEN);
        return UTIL_SUCCESS;
    } else {
        UTIL_LOG_E("unsupport");
        return UTIL_ERR_UNSUPPORT;
        // return c_license_get_ws_id(ws_id);
    }
}

int32_t c_mmi_storage_get_device_name(char *device_name)
{
    if (c_license_is_enable() == 0) {
        // 非 license 模式
        UTIL_NULL_CHECK(device_name, UTIL_ERR_INVALID_PARAM);

        if ((_storage_data.flag & STORAGE_FLAG_DEVICE_NAME) == 0) {
            return UTIL_ERR_NOT_FOUND;
        }

        memcpy(device_name, _storage_data.device_name, C_MMI_DN_STR_MAX);
        return UTIL_SUCCESS;
    } else {
        return c_license_get_device_name(device_name);
    }
}

int32_t c_mmi_storage_get_dialog_id(char *dialog_id)
{
    if (c_license_is_enable() == 0) {
        // 非 license 模式
        UTIL_NULL_CHECK(dialog_id, UTIL_ERR_INVALID_PARAM);

        if ((_storage_data.flag & STORAGE_FLAG_DIALOG_ID) == 0) {
            return UTIL_ERR_NOT_FOUND;
        }

        memcpy(dialog_id, _storage_data.dialog_id, C_MMI_DIALOG_ID_LEN);

        return UTIL_SUCCESS;
    } else {
        return c_license_get_dialog_id(dialog_id);
    }
}

uint8_t c_mmi_storage_check_app_id(char *app_id)
{
    char app_id_str[C_MMI_APP_ID_STR_LEN];

    UTIL_NULL_CHECK(app_id, 0);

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

    UTIL_NULL_CHECK(device_name, 0);

    c_mmi_storage_get_device_name(dn);
    if (strncmp(device_name, dn, C_MMI_DN_STR_MAX) == 0) {
        return 1;
    } else {
        UTIL_LOG_E("device_name err [" PRI_SIZET "][%s]", strlen(device_name), device_name);
        return 0;
    }
}
