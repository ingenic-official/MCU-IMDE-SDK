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

#include "c_utils.h"
#include "c_mmi_storage.h"
#include "c_dev_crypt.h"
#include "c_mmi.h"
#include "c_mmi_config.h"
#include "c_wy_music.h"

#include "cJSON.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#define C_ALIYUN_HOST_PRE           "bailian.multimodalagent-pre.aliyuncs.com"
#define C_ALIYUN_HOST               "bailian.multimodalagent.aliyuncs.com"

#define C_ALIYUN_METHOD             "POST"
#define C_WY_MUSIC_API_GET_TOKEN    "/api/163/v1/queryAccessToken"
#define C_ALIYUN_PORT               "443"
#define C_ALIYUN_CA_DATA            (char *)g_ca_global_sign_root_ca_r3

#define C_WY_MUSIC_METHOD           "GET"
#define C_WY_MUSIC_HOST             "openapi.music.163.com"
#define C_WY_MUSIC_PORT             "80"
#define C_WY_MUSIC_CA_DATA          (char *)(g_ca_digi_cert_ca)

typedef struct _wy_music_info_t {
    util_mutex_t *mutex;
    util_list_t *action_list;
    uint8_t token_nonce[C_LICENSE_NONCE_LEN];
} wy_music_info_t;

static wy_music_info_t _wy_action_info;

int32_t c_wy_music_action_clear(void)
{
    util_list_node_t *node;
    util_list_node_t *remove_node;
    wy_music_action_t *action;
    int32_t err;

    err = util_mutex_lock(_wy_action_info.mutex, 100);
    if (err) {
        UTIL_LOG_E("util_mutex_lock failed");
        return err;
    }

    node = _wy_action_info.action_list->head;
    while (node) {
        action = node->data;
        if (action->execute) {
            action->expired = 1;
            node = node->next;
        } else {
            remove_node = node;
            node = node->next;
            util_list_remove(_wy_action_info.action_list, remove_node->data);
        }
    }

    util_mutex_unlock(_wy_action_info.mutex);

    UTIL_LOG_D("done");

    return UTIL_SUCCESS;
}

int32_t c_wy_music_action_add(uint32_t action_id, void *param)
{
    wy_music_action_t *action;
    int32_t err;
    
    action = util_malloc(sizeof(wy_music_action_t));
    if (action == NULL) {
        UTIL_LOG_E("malloc failed");
        return UTIL_ERR_FAIL;
    }

    action->execute = 0;
    action->expired = 0;
    action->action_id = action_id;
    action->param = param;

    err = util_mutex_lock(_wy_action_info.mutex, 100);
    if (err) {
        UTIL_LOG_E("util_mutex_lock failed");
        return err;
    }

    err = util_list_add(_wy_action_info.action_list, action);
    util_mutex_unlock(_wy_action_info.mutex);
    if (err) {
        UTIL_LOG_E("util_list_add failed");
        return err;
    }

    UTIL_LOG_D("add %d", action_id);
    return UTIL_SUCCESS;
}

int32_t c_wy_music_action_remove(wy_music_action_t *action)
{
    int32_t err;

    err = util_mutex_lock(_wy_action_info.mutex, 100);
    util_list_remove(_wy_action_info.action_list, action);
    if (err) {
        UTIL_LOG_E("util_mutex_lock failed");
    } else {
        util_mutex_unlock(_wy_action_info.mutex);
    }

    return err;
}

static char *_get_token_req(void)
{
    char *req_str;
    char app_id_str[C_MMI_APP_ID_STR_LEN + 1] = { 0 };
    char device_name[C_MMI_DN_STR_MAX + 1] = { 0 };
    char time_ms_str[C_UTIL_TIMESTAMP_MS_LEN + 1];
    uint8_t device_secret[C_LICENSE_DEVICE_SECRET_LEN];
    char *plaintext = NULL;
    char *signature = NULL;
    int32_t err;

    cJSON *root = NULL;

    if (c_mmi_storage_device_is_registered() == 0) {
        UTIL_LOG_E("device no registered");
        return NULL;
    }
    req_str = util_malloc(1024 * 3);
    if (req_str == NULL) {
        UTIL_LOG_E("malloc fail");
        return NULL;
    }
    util_random_init((uint32_t)util_now_ms());

    err = c_mmi_storage_get_app_id_str((char *)app_id_str);
    if (err) {
        UTIL_LOG_E("get app_id failed");
        return NULL;
    }
    UTIL_LOG_D("app_id\t[%s]", app_id_str);

    err = c_mmi_storage_get_device_name((char *)device_name);
    if (err) {
        UTIL_LOG_E("get device_name failed");
        return NULL;
    }
    UTIL_LOG_D("device_name\t[%s]", device_name);

    err = c_mmi_storage_get_device_secret(device_secret);
    if (err) {
        UTIL_LOG_E("get device_secret failed");
        return NULL;
    }
    UTIL_LOG_D("device_secret [%s]", hex_str(device_secret, C_LICENSE_DEVICE_SECRET_LEN));

    util_random_bytes(_wy_action_info.token_nonce, C_LICENSE_NONCE_LEN);
    UTIL_LOG_D("nonce\t[%s]", hex_str(_wy_action_info.token_nonce, C_LICENSE_NONCE_LEN));
    snprintf(time_ms_str, sizeof(time_ms_str), "%" PRId64, util_get_timestamp());

    // 获取加密数据明文
    root = cJSON_CreateObject();
    if (root == NULL) {
        UTIL_LOG_E("cJSON_CreateObject failed");
        err = UTIL_ERR_UNEXPECT;
        goto exit;
    }
    cJSON_AddStringToObject(root, "appId", (char *)app_id_str);
    cJSON_AddStringToObject(root, "deviceName", (char *)device_name);
    cJSON_AddStringToObject(root, "payMode", c_mmi_get_pay_mode_str());
    cJSON_AddStringToObject(root, "requestTime", time_ms_str);
    cJSON_AddStringToObject(root, "sdkVersion", util_get_sdk_version());
    cJSON_AddNumberToObject(root, "wangyiMusicKeyHash", c_wy_music_get_key_hash());
    plaintext = cJSON_PrintUnformatted(root);
    if (plaintext == NULL) {
        UTIL_LOG_E("get plaintext err");
        err = UTIL_ERR_UNEXPECT;
        goto exit;
    }
    UTIL_LOG_I("plaintext [" PRI_SIZET "][%s]", strlen(plaintext), plaintext);

    signature = c_dev_encrypt_plaintext(plaintext, _wy_action_info.token_nonce, device_secret);
    if (signature == NULL) {
        UTIL_LOG_E("get signature err");
        err = UTIL_ERR_FAIL;
        goto exit;
    }
    UTIL_LOG_D("signature [" PRI_SIZET "][%s]", strlen(signature), signature);

    cJSON_Delete(root);
    root = cJSON_CreateObject();
    if (root == NULL) {
        UTIL_LOG_E("cJSON_CreateObject failed");
        err = UTIL_ERR_UNEXPECT;
        goto exit;
    }
    cJSON_AddStringToObject(root, "appId", app_id_str);
    cJSON_AddStringToObject(root, "deviceName", device_name);
    cJSON_AddStringToObject(root, "nonce", hex_str(_wy_action_info.token_nonce, C_LICENSE_NONCE_LEN));
    cJSON_AddStringToObject(root, "requestTime", time_ms_str);
    cJSON_AddStringToObject(root, "sdkVersion", util_get_sdk_version());
    cJSON_AddStringToObject(root, "signature", signature);

    cJSON_PrintPreallocated(root, req_str, C_SDK_REQ_LEN_GET_TOKEN, false);
    UTIL_LOG_I("req_str [" PRI_SIZET "][%s]", strlen(req_str), req_str);
    err = UTIL_SUCCESS;

exit:
    if (root) cJSON_Delete(root);
    if (plaintext) cJSON_free(plaintext);
    if (signature) util_free(signature);
    if (err) {
        util_free(req_str);
        return NULL;
    } else {
        return req_str;
    }
}

static int32_t _action_update_get_token(wy_music_action_t *action)
{
    action->req.method = C_ALIYUN_METHOD;
#if CONFIG_APP_ENABLE
    extern uint8_t c_config_env_is_online(void);
    if (c_config_env_is_online() == 0) {
        action->req.host = C_ALIYUN_HOST_PRE;
    } else {
        action->req.host = C_ALIYUN_HOST;
    }
#else
    action->req.host = C_ALIYUN_HOST;
#endif
    action->req.api = C_WY_MUSIC_API_GET_TOKEN;
    action->req.port = C_ALIYUN_PORT;
    action->req.ca_data = C_ALIYUN_CA_DATA;
    action->req.req_str = _get_token_req();
    action->req.user_data = action;
    action->req.analyze_func = c_wy_music_analyze_get_token;

    action->execute = 1;

    return UTIL_SUCCESS;
}

static int32_t _action_update_common(wy_music_action_t *action)
{
    action->req.method = C_WY_MUSIC_METHOD;
    action->req.host = C_WY_MUSIC_HOST;
    action->req.api = c_wy_music_get_api(action->action_id, action->param);
    action->req.port = C_WY_MUSIC_PORT;
    action->req.ca_data = NULL;
    action->req.req_str = NULL;
    action->req.user_data = action;
    action->req.analyze_func = c_wy_music_analyze_common;

    action->execute = 1;

    if (action->req.api == NULL) {
        UTIL_LOG_W("api [%d] is null, goto next action", action->action_id);
        c_wy_music_action_remove(action);
        util_free(action);
        return UTIL_ERR_UNEXPECT;
    }

    return UTIL_SUCCESS;
}

static int32_t _wy_music_action_update(wy_music_action_t *action)
{
    if (action->action_id == WY_MUSIC_ACTION_GET_TOKEN) {
        return _action_update_get_token(action);
    } else if (action->action_id < WY_MUSIC_ACTION_MAX) {
        return _action_update_common(action);
    } else {
        UTIL_LOG_E("unknown aciton %d", action->action_id);
        return UTIL_ERR_INVALID_PARAM;
    }
}

int32_t c_wy_music_action_init(void)
{
    _wy_action_info.mutex = util_mutex_create();
    if (_wy_action_info.mutex == NULL) {
        UTIL_LOG_E("util_mutex_create fail");
        return UTIL_ERR_FAIL;
    }

    _wy_action_info.action_list = util_list_init(LIST_MAX_COUNT);
    if (_wy_action_info.action_list == NULL) {
        UTIL_LOG_E("util_list_init failed");
        util_mutex_delete(_wy_action_info.mutex); 
        return UTIL_ERR_NO_MEMORY;
    }

    UTIL_LOG_I("done");
    return UTIL_SUCCESS;
}

wy_music_req_info_t *c_wy_music_get_https_req(void)
{
    wy_music_action_t *action;
    wy_music_req_info_t *req = NULL;
    int32_t err;

    if (_wy_action_info.action_list && _wy_action_info.action_list->head) {
        action = _wy_action_info.action_list->head->data;
        if (action->execute == 0) {
            if (action->expired) {
                UTIL_LOG_E("sth is wrong!!!");
                action->execute = 1;
            } else {
                err = _wy_music_action_update(action);
                if (!err && action->execute) {
                    req = &action->req;
                }
            }
        }
    }

    return req;
}

uint8_t *c_wy_music_get_last_nonce(void)
{
    return _wy_action_info.token_nonce;
}