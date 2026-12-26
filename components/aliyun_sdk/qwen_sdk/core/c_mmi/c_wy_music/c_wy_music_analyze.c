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
#include "c_wy_music.h"

#include "cJSON.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

static int32_t _check_code(cJSON *root)
{
    cJSON *code;
    code = cJSON_GetObjectItemCaseSensitive(root, "code");

    if (cJSON_IsNumber(code)) {
        if (code->valueint != 200) {
            UTIL_LOG_E("get token failed, code: %d", code->valueint);
            return UTIL_ERR_FAIL;
        }
    } else {
        UTIL_LOG_E("code err");
        return UTIL_ERR_FAIL;
    }

    return UTIL_SUCCESS;
}

static int32_t _analyze_get_token(char *rsp, uint32_t len)
{
    uint8_t device_secret[C_LICENSE_DEVICE_SECRET_LEN];
    uint8_t last_nonce[C_LICENSE_NONCE_LEN];
    uint8_t nonce_hex[C_LICENSE_NONCE_LEN];
    char rsp_time[C_UTIL_TIMESTAMP_MS_LEN + 1];
    char *dec_str = NULL;
    int32_t ret;

    cJSON *root = NULL;
    cJSON *data;

    cJSON *app_id;
    cJSON *device_name;
    cJSON *nonce;
    cJSON *response_time;
    cJSON *signature;

    cJSON *access_token;
    cJSON *refresh_token;
    // cJSON *open_id;
    // cJSON *union_id;
    cJSON *expire_in;
    cJSON *wy_music_app_id;
    cJSON *wy_music_key;
    cJSON *wy_music_key_hash;
    // cJSON *channel;
    // cJSON *brand;
    // cJSON *device_type;
    // cJSON *os;

    // UTIL_LOG_D("rsp [%d][%s]", len, rsp);
    root = cJSON_Parse(rsp);
    if (root == NULL) {
        UTIL_LOG_E("parse rsp failed");
        ret = UTIL_ERR_UNEXPECT;
        goto exit;
    }

    ret = _check_code(root);
    if (ret != UTIL_SUCCESS) goto exit;

    data = cJSON_GetObjectItemCaseSensitive(root, "data");
    app_id = cJSON_GetObjectItemCaseSensitive(data, "appId");
    device_name = cJSON_GetObjectItemCaseSensitive(data, "deviceName");
    nonce = cJSON_GetObjectItemCaseSensitive(data, "nonce");
    response_time = cJSON_GetObjectItemCaseSensitive(data, "responseTime");
    signature = cJSON_GetObjectItemCaseSensitive(data, "signature");

    if (cJSON_IsString(app_id) == 0 || cJSON_IsString(device_name) == 0 || cJSON_IsString(nonce) == 0 || cJSON_IsString(response_time) == 0 || cJSON_IsString(signature) == 0) {
        UTIL_LOG_E("parse cjson failed");
        ret = UTIL_ERR_FAIL;
        goto exit;
    }

    if (c_mmi_storage_check_app_id(app_id->valuestring) == 0 || c_mmi_storage_check_device_name(device_name->valuestring) == 0) {
        UTIL_LOG_E("app_id or device_name err");
        ret = UTIL_ERR_FAIL;
        goto exit;
    }
    

    if (strlen(signature->valuestring) == 0) {
        UTIL_LOG_I("no signature");
        ret = UTIL_SUCCESS;
        goto exit;
    }

    if (strlen(response_time->valuestring) != C_UTIL_TIMESTAMP_MS_LEN) {
        // 时间戳必须是13个字符   
        UTIL_LOG_E("response_time err");
        ret = UTIL_ERR_FAIL;
        goto exit;
    } else {
        memcpy(rsp_time, response_time->valuestring, C_UTIL_TIMESTAMP_MS_LEN +1);
        UTIL_LOG_D("rsp_time [%s]", rsp_time);
    }

    // ************ decrypt start *************
    ret = c_mmi_storage_get_device_secret(device_secret);
    if (ret != UTIL_SUCCESS) {
        UTIL_LOG_E("get device_secret failed");
        goto exit;
    }
    UTIL_LOG_D("device_secret [%s]", hex_str(device_secret, C_LICENSE_DEVICE_SECRET_LEN));

    // load last nonce
    memcpy(last_nonce, c_wy_music_get_last_nonce(), C_LICENSE_NONCE_LEN);
    UTIL_LOG_D("last nonce [%s]", hex_str(last_nonce, C_LICENSE_NONCE_LEN));
    // get nonce
    if (strlen(nonce->valuestring) != C_LICENSE_NONCE_LEN * 2) {
        UTIL_LOG_E("analyze nonce");
        ret = UTIL_ERR_FAIL;
        goto exit;
    }
    util_str2hex(nonce_hex, nonce->valuestring, C_LICENSE_NONCE_LEN * 2);
    UTIL_LOG_D("get nonce [%s]", nonce->valuestring);
    for(uint8_t i = 0; i < C_LICENSE_NONCE_LEN; i++) {
        nonce_hex[i] ^= last_nonce[i];
    }
    UTIL_LOG_I("nonce\t[%s]", hex_str(nonce_hex, C_LICENSE_NONCE_LEN));

    dec_str = c_dev_decrypt_signature(signature->valuestring, nonce_hex, device_secret);
    if (dec_str == NULL) {
        UTIL_LOG_E("decrypt err");
        ret = UTIL_ERR_FAIL;
        goto exit;
    }
    // UTIL_LOG_H("dec_str", dec_str, str_len);
    UTIL_LOG_D("get dec_data [" PRI_SIZET "][%s]", strlen(dec_str), dec_str);
    // ************ decrypt end *************
    
    cJSON_Delete(root);
    root = cJSON_Parse(dec_str);
    if (root == NULL) {
        UTIL_LOG_E("parse dec data failed [" PRI_SIZET "][%s]", strlen(dec_str), dec_str);
        ret = UTIL_ERR_UNEXPECT;
        goto exit;
    }

    app_id = cJSON_GetObjectItemCaseSensitive(root, "appId");
    device_name = cJSON_GetObjectItemCaseSensitive(root, "deviceName");
    response_time = cJSON_GetObjectItemCaseSensitive(root, "responseTime");

    if (cJSON_IsString(app_id) == 0 || cJSON_IsString(device_name) == 0 || cJSON_IsString(response_time) == 0) {
        UTIL_LOG_E("dec data err [" PRI_SIZET "][%s]", strlen(dec_str), dec_str);
        ret = UTIL_ERR_FAIL;
        goto exit;
    }

    if (strlen(response_time->valuestring) != C_UTIL_TIMESTAMP_MS_LEN || strcmp(rsp_time, response_time->valuestring)) {
        UTIL_LOG_E("rsp_time err [" PRI_SIZET "][%s]", strlen(dec_str), dec_str);
    }
    if (c_mmi_storage_check_app_id(app_id->valuestring) == 0 || c_mmi_storage_check_device_name(device_name->valuestring) == 0) {
        UTIL_LOG_E("app_id or device_name err [" PRI_SIZET "][%s]", strlen(dec_str), dec_str);
        ret = UTIL_ERR_FAIL;
        goto exit;
    }

    // 判断是否有token更新
    access_token = cJSON_GetObjectItemCaseSensitive(root, "accessToken");
    refresh_token = cJSON_GetObjectItemCaseSensitive(root, "refreshToken");
    // open_id = cJSON_GetObjectItemCaseSensitive(root, "openId");
    // union_id = cJSON_GetObjectItemCaseSensitive(root, "unionId");
    expire_in = cJSON_GetObjectItemCaseSensitive(root, "expireIn");

    if (cJSON_IsString(access_token)) {
        if (cJSON_IsString(refresh_token) && cJSON_IsString(expire_in)) {
            int64_t expire_time = strtoll(expire_in->valuestring, NULL, 10);
            UTIL_LOG_D("get expire_time %" PRId64, expire_time);
            c_wy_music_store_tokens(access_token->valuestring, refresh_token->valuestring, expire_time);
        } else {
            UTIL_LOG_E("token err [" PRI_SIZET "][%s]", strlen(dec_str), dec_str);
            ret = UTIL_ERR_FAIL;
            goto exit;
        }
    }

    // 判断是否有appid更新
    wy_music_app_id = cJSON_GetObjectItemCaseSensitive(root, "wangyiMusicAppid");
    wy_music_key = cJSON_GetObjectItemCaseSensitive(root, "wangyiMusicKey");
    wy_music_key_hash = cJSON_GetObjectItemCaseSensitive(root, "wangyiMusicKeyHash");
    // channel = cJSON_GetObjectItemCaseSensitive(root, "channel");
    // brand = cJSON_GetObjectItemCaseSensitive(root, "brand");
    // device_type = cJSON_GetObjectItemCaseSensitive(root, "deviceType");
    // os = cJSON_GetObjectItemCaseSensitive(root, "os");

    if (cJSON_IsString(wy_music_app_id)) {
        if (cJSON_IsString(wy_music_key) && cJSON_IsNumber(wy_music_key_hash)) {
            c_wy_music_store_app_info(wy_music_app_id->valuestring, wy_music_key->valuestring, wy_music_key_hash->valueint);
            ret = UTIL_SUCCESS;
        } else {
            UTIL_LOG_E("app info err [" PRI_SIZET "][%s]", strlen(dec_str), dec_str);
            ret = UTIL_ERR_FAIL;
            goto exit;
        }
    }

exit:
    if (root) cJSON_Delete(root);
    if (dec_str) util_free(dec_str);
    if (ret != UTIL_SUCCESS) UTIL_LOG_E("analyze err [%d][%s]", len, rsp);

    return ret;
}

int32_t c_wy_music_analyze_get_token(uint8_t *rsp, uint32_t len, void *param)
{
    wy_music_action_t *action;
    int32_t err;

    if (rsp == NULL || len == 0 || param == NULL) {
        UTIL_LOG_E("para err, %p %d %p", rsp, len, param);
        return UTIL_ERR_INVALID_PARAM;
    }

    action = param;

    if (action->action_id != WY_MUSIC_ACTION_GET_TOKEN) {
        UTIL_LOG_E("action_id err!!! [%d]", action->action_id);
        return UTIL_ERR_INVALID_PARAM;
    }

    // 释放请求字符串
    util_free(action->req.req_str);
    err = _analyze_get_token((char *)rsp, len);

    // 释放资源
    c_wy_music_action_remove(action);
    util_free(action);
    UTIL_LOG_D("remove done");

    if (err) {
        c_wy_music_action_clear();
    }
    return UTIL_SUCCESS;
}

static int32_t _analyze_anonymous(cJSON *data)
{
    cJSON *token;
    cJSON *expire_time;

    token = cJSON_GetObjectItemCaseSensitive(data, "accessToken");
    expire_time = cJSON_GetObjectItemCaseSensitive(data, "expireTime");
    // refresh_token = cJSON_GetObjectItemCaseSensitive(data, "refreshToken");
    // scopes = cJSON_GetObjectItemCaseSensitive(data, "scopes");

    if (cJSON_IsString(token) == 0 || cJSON_IsNumber(expire_time) == 0) {
        UTIL_LOG_E("parse cjson failed");
        return UTIL_ERR_FAIL;
    }

    int64_t expire_time_val = util_get_timestamp() + expire_time->valueint * 1000 - 1000 * 60;
    c_wy_music_store_anonymous(token->valuestring, expire_time_val);

    return UTIL_SUCCESS;
}

static int32_t _analyze_refresh_token(cJSON *data)
{
    cJSON *access_token = cJSON_GetObjectItem(data, "accessToken");
    cJSON *refresh_token = cJSON_GetObjectItem(data, "refreshToken");
    cJSON *expires_time = cJSON_GetObjectItem(data, "expiresTime");

    if (cJSON_IsString(access_token) == 0 || cJSON_IsString(refresh_token) == 0 || cJSON_IsNumber(expires_time) == 0) {
        UTIL_LOG_E("parse cjson failed");
        return UTIL_ERR_FAIL;
    }

    c_wy_music_store_tokens(access_token->valuestring, refresh_token->valuestring, util_get_timestamp() + expires_time->valueint * 1000);
    UTIL_LOG_D("done");
    return UTIL_SUCCESS;
}

static int32_t _analyze_playlist(cJSON *data)
{
    int32_t i;

    if (cJSON_IsArray(data) == 0) {
        UTIL_LOG_E("parse cjson failed");
        return UTIL_ERR_FAIL;
    }

    c_wy_music_songlist_clear();
    for (i = 0; i < cJSON_GetArraySize(data); i++) {
        cJSON *item = cJSON_GetArrayItem(data, i);
        cJSON *id = cJSON_GetObjectItemCaseSensitive(item, "id");
        cJSON *visible = cJSON_GetObjectItemCaseSensitive(item, "visible");

        if (cJSON_IsString(id) == 0 || cJSON_IsBool(visible) == 0) {
            char *item_str = cJSON_PrintUnformatted(item);
            if (item_str) {
                UTIL_LOG_E("parse cjson failed [%d][" PRI_SIZET "][%s]", i, strlen(item_str), item_str);
                cJSON_free(item_str);
            } else {
                UTIL_LOG_E("parse cjson failed [%d]", i);
            }
        } else {
            if (cJSON_IsTrue(visible)) {
                c_wy_music_songlist_add(id->valuestring, NULL);
            } else {
                UTIL_LOG_W("song [%s] is not invisible", id->valuestring);
            }
        }
    }

    return UTIL_SUCCESS;
}

static int32_t _analyze_my_collection(cJSON *data)
{
    c_wy_music_songlist_clear();
    cJSON *id = cJSON_GetObjectItemCaseSensitive(data, "id");

    if (cJSON_IsString(id) == 0) {
        char *data_str = cJSON_PrintUnformatted(data);
        if (data_str) {
            UTIL_LOG_E("parse cjson failed [" PRI_SIZET "][%s]", strlen(data_str), data_str);
            cJSON_free(data_str);
        } else {
            UTIL_LOG_E("parse cjson failed");
        }
        return UTIL_ERR_FAIL;
    } else {
        c_wy_music_set_songlist_id(id->valuestring);
    }

    return UTIL_SUCCESS;
}

static int32_t _analyze_play_url(cJSON *data)
{
    cJSON *url;

    url = cJSON_GetObjectItemCaseSensitive(data, "url");
    if (cJSON_IsString(url) == 0) {
        UTIL_LOG_E("parse cjson failed");
        return UTIL_ERR_FAIL;
    }
    
    c_wy_music_play_song_url(url->valuestring);

    return UTIL_SUCCESS;
}

static int32_t _analyze_song_from_records(cJSON *data, uint8_t all_flag)
{
    uint32_t i;
    uint32_t count;;

    cJSON *records;

    records = cJSON_GetObjectItemCaseSensitive(data, "records");

    if (cJSON_IsArray(records) == 0) {
        UTIL_LOG_E("parse cjson failed");
        return UTIL_ERR_FAIL;
    }

    c_wy_music_songlist_clear();
    if (all_flag) {
        count = cJSON_GetArraySize(records);
    } else {
        count = 1;
    }
    for (i = 0; i < count; i++) {
        cJSON *item = cJSON_GetArrayItem(records, i);
        cJSON *id = cJSON_GetObjectItemCaseSensitive(item, "id");
        cJSON *visible = cJSON_GetObjectItemCaseSensitive(item, "visible");

        if (cJSON_IsString(id) == 0 || cJSON_IsBool(visible) == 0) {
            char *item_str = cJSON_PrintUnformatted(item);
            if (item_str) {
                UTIL_LOG_E("parse cjson failed [%d][" PRI_SIZET "][%s]", i, strlen(item_str), item_str);
                cJSON_free(item_str);
            } else {
                UTIL_LOG_E("parse cjson failed [%d]", i);
            }
        } else {
            if (cJSON_IsTrue(visible)) {
                c_wy_music_songlist_add(id->valuestring, NULL);
            } else {
                UTIL_LOG_W("song [%s] is not invisible", id->valuestring);
            }
        }
    }

    return UTIL_SUCCESS;
}

static int32_t _analyze_list_or_album(cJSON *data, uint8_t is_album)
{
    cJSON *records;

    records = cJSON_GetObjectItemCaseSensitive(data, "records");

    if (cJSON_IsArray(records) == 0) {
        UTIL_LOG_E("parse cjson failed");
        return UTIL_ERR_FAIL;
    }

    c_wy_music_list_id_clear();
    cJSON *item = cJSON_GetArrayItem(records, 0);
    cJSON *id = cJSON_GetObjectItemCaseSensitive(item, "id");

    if (cJSON_IsString(id) == 0) {
        char *item_str = cJSON_PrintUnformatted(item);
        if (item_str) {
            UTIL_LOG_E("parse cjson failed [" PRI_SIZET "][%s]", strlen(item_str), item_str);
            cJSON_free(item_str);
        } else {
            UTIL_LOG_E("parse cjson failed");
        }
        return UTIL_ERR_FAIL;
    } else {
        if (is_album) {
            c_wy_music_set_album_id(id->valuestring);
        } else {
            c_wy_music_set_songlist_id(id->valuestring);
        }
    }

    return UTIL_SUCCESS;
}

int32_t c_wy_music_analyze_common(uint8_t *rsp, uint32_t len, void *param)
{
    wy_music_action_t *action;
    int32_t err;

    if (rsp == NULL || len == 0 || param == NULL) {
        UTIL_LOG_E("para err!!!");
        return UTIL_ERR_INVALID_PARAM;
    }

    action = param;

    if (action->action_id == WY_MUSIC_ACTION_GET_TOKEN || WY_MUSIC_ACTION_GET_TOKEN >= WY_MUSIC_ACTION_MAX) {
        UTIL_LOG_E("action_id err [%d]", action->action_id);
        return UTIL_ERR_INVALID_PARAM;
    }

    // 释放请求API字符串
    util_free(action->req.api);

    // UTIL_LOG_D("rsp [%d][%s]", len, rsp);
    cJSON *root = cJSON_Parse((const char*)rsp);
    if (root == NULL) {
        UTIL_LOG_E("parse rsp failed");
        err = UTIL_ERR_UNEXPECT;
        goto exit;
    }
    
    cJSON *code = cJSON_GetObjectItemCaseSensitive(root, "code");
    if (cJSON_IsNumber(code)) {
        if (code->valueint != 200) {
            UTIL_LOG_E("get token failed, code: %d", code->valueint);
            err = UTIL_ERR_FAIL;
            goto exit;
        }
    } else {
        UTIL_LOG_E("code err");
        err = UTIL_ERR_FAIL;
        goto exit;
    }

    cJSON *data = cJSON_GetObjectItemCaseSensitive(root, "data");

    switch (action->action_id) {
        case WY_MUSIC_ACTION_GET_TOKEN:
            UTIL_LOG_E("sth wrong!!!");
            err = UTIL_ERR_UNEXPECT;
            break;
        case WY_MUSIC_ACTION_ANONYMOUS:
            err = _analyze_anonymous(data);
            break;
        case WY_MUSIC_ACTION_REFRESH_TOKEN:
            err = _analyze_refresh_token(data);
            break;
        case WY_MUSIC_ACTION_GET_MY_COLLECTION:
            err = _analyze_my_collection(data);
            break;
        case WY_MUSIC_ACTION_GET_DAILY_PLAYLIST:
        case WY_MUSIC_ACTION_GET_SONG_BY_LIST:
            err = _analyze_playlist(data);
            break;
        case WY_MUSIC_ACTION_GET_PLAY_URL:
            err = _analyze_play_url(data);
            break;
        case WY_MUSIC_ACTION_SEARCH_BY_ARTIST:
        case WY_MUSIC_ACTION_GET_SONG_BY_ALBUM:
            err = _analyze_song_from_records(data, 1);
            break;
        case WY_MUSIC_ACTION_SEARCH_BY_SONG:
        case WY_MUSIC_ACTION_SEARCH_BY_ARTIST_SONG:
            err = _analyze_song_from_records(data, 0);
            break;
        case WY_MUSIC_ACTION_SEARCH_BY_TAG:
            err = _analyze_list_or_album(data, 0);
            break;
        case WY_MUSIC_ACTION_SEARCH_BY_ALBUM:
        case WY_MUSIC_ACTION_SEARCH_BY_ARTIST_ALBUM:
            err = _analyze_list_or_album(data, 1);
            break;
        default:
            UTIL_LOG_W("unsupport action [%d]", action);
            UTIL_LOG_D("rsp [%d][%s]", len, rsp);
            err = UTIL_ERR_UNEXPECT;
    }

exit:
    if (err) {
        UTIL_LOG_E("analyze err [%d][%s]", len, rsp);
        cJSON *msg = cJSON_GetObjectItemCaseSensitive(root, "message");
        if (cJSON_IsString(msg) && strlen(msg->valuestring)) {
            c_wy_music_error_msg(msg->valuestring);
        } else {
            c_wy_music_error_msg("请求失败，请重试");
        }
    }
    // 释放资源
    if (root) cJSON_Delete(root);
    c_wy_music_action_remove(action);
    util_free(action);
    UTIL_LOG_D("done, %d", err);

    if (err) {
        c_wy_music_action_clear();
    }
    return UTIL_SUCCESS;
}
