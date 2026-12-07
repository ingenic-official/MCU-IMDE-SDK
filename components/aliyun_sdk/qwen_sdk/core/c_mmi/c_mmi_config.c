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

#define C_MMI_DEFAULT_MODE              C_MMI_MODE_PUSH2TALK
#define C_MMI_DEFAULT_VOICE_ID          "longxiaochun_v2"
#define C_MMI_RINGBUFFER_SIZE_DEFAULT   (8 * 1024)

static mmi_config_t _mmi_config = { 0 };

mmi_config_t * c_mmi_get_config(void)
{
    return &_mmi_config;
}

int32_t c_mmi_config(mmi_user_config_t *config)
{
    if (config == NULL) {
        UTIL_LOG_E("invalid param");
        return UTIL_ERR_INVALID_PARAM;
    }

    if (config->evt_cb == NULL) {
        UTIL_LOG_E("invalid event callback");
        return UTIL_ERR_INVALID_PARAM;
    }

    //复制所有配置
    memcpy(&_mmi_config.user_config, config, sizeof(mmi_user_config_t));
    
    // 检查配置是否合法
    if (_mmi_config.user_config.work_mode == C_MMI_MODE_NONE || _mmi_config.user_config.work_mode >= C_MMI_MODE_MAX) {
        UTIL_LOG_W("invalid work_mode [%d], set to default", _mmi_config.user_config.work_mode);
        _mmi_config.user_config.work_mode = C_MMI_DEFAULT_MODE;
    }
    if (_mmi_config.user_config.text_mode > C_MMI_TEXT_MODE_BOTH) {
        UTIL_LOG_E("invalid text_mode [%d], set to default", _mmi_config.user_config.text_mode);
        _mmi_config.user_config.text_mode = C_MMI_TEXT_MODE_NONE;
    }
    _mmi_config.user_config.voice_id[C_MMI_VOICE_ID_LEN - 1] = '\0';
    _mmi_config.user_config.story_voice_id[C_MMI_VOICE_ID_LEN - 1] = '\0';
    if (_mmi_config.user_config.upstream_mode >= C_MMI_STREAM_MODE_MAX) {
        UTIL_LOG_W("invalid upstream_mode [%d], set to pcm", _mmi_config.user_config.upstream_mode);
        _mmi_config.user_config.upstream_mode = C_MMI_STREAM_MODE_PCM;
    }
    if (_mmi_config.user_config.downstream_mode >= C_MMI_STREAM_MODE_MAX) {
        UTIL_LOG_W("invalid downstream_mode [%d], set to pcm", _mmi_config.user_config.downstream_mode);
        _mmi_config.user_config.downstream_mode = C_MMI_STREAM_MODE_PCM;
    }
    if (_mmi_config.user_config.recorder_rb_size < C_MMI_RINGBUFFER_SIZE_DEFAULT) {
        UTIL_LOG_E("invalid recorder_rb_size, set to default, %d", C_MMI_RINGBUFFER_SIZE_DEFAULT);
        _mmi_config.user_config.recorder_rb_size = C_MMI_RINGBUFFER_SIZE_DEFAULT;
    }
    if (_mmi_config.user_config.player_rb_size < C_MMI_RINGBUFFER_SIZE_DEFAULT) {
        UTIL_LOG_E("invalid player_rb_size, set to default, %d", C_MMI_RINGBUFFER_SIZE_DEFAULT);
        _mmi_config.user_config.player_rb_size = C_MMI_RINGBUFFER_SIZE_DEFAULT;
    }

    // device_name
    c_mmi_storage_get_device_name(_mmi_config.device_name);
    UTIL_LOG_I("device_name [%s]", _mmi_config.device_name);
    // load dialog_id
    c_mmi_storage_get_dialog_id(_mmi_config.dialog_id);
    UTIL_LOG_I("load dialog_id [%s]", _mmi_config.dialog_id);

    // Video stream has priority over audio stream
    if (_mmi_config.upstream_type >= C_MMI_STREAM_TYPE_MAX) {
        _mmi_config.upstream_type = C_MMI_STREAM_TYPE_AUDIO_ONLY;
    }
    
    _mmi_config.config_valid = 1;
    UTIL_LOG_I("done");

    c_mmi_config_print();
    return UTIL_SUCCESS;
}

uint8_t c_mmi_get_work_mode(void)
{
    return _mmi_config.user_config.work_mode;
}

char *c_mmi_get_work_mode_str(void)
{
    switch (_mmi_config.user_config.work_mode) {
        case C_MMI_MODE_PUSH2TALK:
            return "push2talk";
        case C_MMI_MODE_TAP2TALK:
            return "tap2talk";
        case C_MMI_MODE_DUPLEX:
            return "duplex";
        default:
            return "error";
    }
}

char *c_mmi_get_text_mode_str(void)
{
    switch (_mmi_config.user_config.text_mode) {
        case C_MMI_TEXT_MODE_NONE:
            return "";
        case C_MMI_TEXT_MODE_ASR_ONLY:
            return "transcript";
        case C_MMI_TEXT_MODE_LLM_ONLY:
            return "dialog";
        case C_MMI_TEXT_MODE_BOTH:
            return "transcript,dialog";
        default:
            return "error";
    }
}

char *c_mmi_get_json_text_mode_str(void)
{
    mmi_config_t *config = c_mmi_get_config();

    switch (config->user_config.text_mode) {
        case C_MMI_TEXT_MODE_ASR_ONLY:
            return "asr";
        case C_MMI_TEXT_MODE_LLM_ONLY:
            return "llm";
        case C_MMI_TEXT_MODE_BOTH:
            return "both";
        case C_MMI_TEXT_MODE_NONE:
        default:
            return "";
    }
}

static char *_stream_mode_str(uint8_t stream_mode)
{
    switch (stream_mode) {
        case C_MMI_STREAM_MODE_OPUS_OGG:
            return "opus";
        case C_MMI_STREAM_MODE_OPUS_RAW:
            return "raw-opus";
        case C_MMI_STREAM_MODE_MP3:
            return "mp3";
        default:
            return "pcm";
    }
}

char *c_mmi_get_upstream_mode_str(void)
{
    return _stream_mode_str(_mmi_config.user_config.upstream_mode);
}

uint8_t c_mmi_get_downstream_mode(void)
{
    return _mmi_config.user_config.downstream_mode;
}

char *c_mmi_get_downstream_mode_str(void)
{
    return _stream_mode_str(_mmi_config.user_config.downstream_mode);
}

int32_t c_mmi_set_work_mode(uint8_t work_mode)
{
    if (work_mode == C_MMI_MODE_NONE || work_mode >= C_MMI_MODE_MAX) {
        UTIL_LOG_W("invalid work_mode, set to default");
        _mmi_config.user_config.work_mode = C_MMI_DEFAULT_MODE;
    } else {
        _mmi_config.user_config.work_mode = work_mode;
    }
    UTIL_LOG_I("work_mode[%s]", c_mmi_get_work_mode_str());

    return UTIL_SUCCESS;
}

int32_t c_mmi_set_device_name(char *device_name)
{
    if (device_name == NULL) {
        UTIL_LOG_E("device_name is NULL");
        return UTIL_ERR_INVALID_PARAM;
    }
    memcpy(_mmi_config.device_name, device_name, min(strlen(device_name) + 1, C_MMI_DN_STR_MAX));
    c_mmi_storage_set_device_name(_mmi_config.device_name);

    UTIL_LOG_I("device_name [%s]", _mmi_config.device_name);

    return UTIL_SUCCESS;
}

int32_t c_mmi_set_text_mode(uint8_t text_mode)
{
    if (text_mode > C_MMI_TEXT_MODE_BOTH) {
        UTIL_LOG_E("text_mode err[%d], set to default", text_mode);
        _mmi_config.user_config.text_mode = C_MMI_TEXT_MODE_NONE;
    } else {
        _mmi_config.user_config.text_mode = text_mode;
    }
    UTIL_LOG_I("text_mode [%s]", c_mmi_get_text_mode_str());

    return UTIL_SUCCESS;
}

int32_t c_mmi_set_voice_id(char *voice_id)
{
    uint32_t size = strlen(voice_id);

    if (size == 0 || size >= C_MMI_VOICE_ID_LEN) {
        UTIL_LOG_E("voice_id[%d][%s] size err", size, voice_id);
        memcpy(_mmi_config.user_config.voice_id, C_MMI_DEFAULT_VOICE_ID, strlen(C_MMI_DEFAULT_VOICE_ID) + 1);
    } else {
        memcpy(_mmi_config.user_config.voice_id, voice_id, strlen(voice_id) + 1);
    }
    UTIL_LOG_I("voice_id [%s]", _mmi_config.user_config.voice_id);

    return UTIL_SUCCESS;
}

int32_t c_mmi_set_story_voice_id(char *story_voice_id)
{
    uint32_t size;

    if (story_voice_id == NULL) {
        UTIL_LOG_E("story_voice_id is NULL");
        return UTIL_ERR_INVALID_PARAM;
    }
    
    size = strlen(story_voice_id);
    if (size == 0 || size >= C_MMI_VOICE_ID_LEN) {
        UTIL_LOG_I("story_voice_id[%d][%s] size err", size, story_voice_id);
        memset(_mmi_config.user_config.story_voice_id, 0, C_MMI_VOICE_ID_LEN);
    } else {
        memcpy(_mmi_config.user_config.story_voice_id, story_voice_id, strlen(story_voice_id) + 1);
    }
    UTIL_LOG_I("story_voice_id [%s]", _mmi_config.user_config.story_voice_id);

    return UTIL_SUCCESS;
}

int32_t c_mmi_set_upstream_mode(uint8_t stream_mode)
{
    if (stream_mode >= C_MMI_STREAM_MODE_MAX) {
        UTIL_LOG_W("invalid stream_mode, set to pcm");
        _mmi_config.user_config.upstream_mode = C_MMI_STREAM_MODE_PCM;
    } else {
        _mmi_config.user_config.upstream_mode = stream_mode;
    }
    UTIL_LOG_I("upstream_mode [%s]", c_mmi_get_upstream_mode_str());

    return UTIL_SUCCESS;
}

int32_t c_mmi_set_downstream_mode(uint8_t stream_mode)
{
    if (stream_mode >= C_MMI_STREAM_MODE_MAX) {
        UTIL_LOG_W("invalid stream_mode, set to pcm");
        _mmi_config.user_config.downstream_mode = C_MMI_STREAM_MODE_PCM;
    } else {
        _mmi_config.user_config.downstream_mode = stream_mode;
    }
    UTIL_LOG_I("downstream_mode [%s]", c_mmi_get_downstream_mode_str());

    return UTIL_SUCCESS;
}

int32_t c_mmi_set_audio_mode_ringbuffer(uint32_t recorder_rb_size, uint32_t player_rb_size)
{
    _mmi_config.user_config.recorder_rb_size = recorder_rb_size;
    _mmi_config.user_config.player_rb_size = player_rb_size;

    return UTIL_SUCCESS;
}

int32_t c_mmi_reset_dialog_id(void)
{
    /* 只有 NO_INIT / INIT 才允许清空，避免打断进行中的对话 */
    if (c_mmi_get_state() != C_MMI_STATE_NO_INIT && c_mmi_get_state() != C_MMI_STATE_INIT) {
        UTIL_LOG_W("reset_dialog_id busy, state=%d", c_mmi_get_state());
        return UTIL_ERR_FAIL;                 
    }

    memset(_mmi_config.dialog_id, 0, sizeof(_mmi_config.dialog_id));
    c_mmi_storage_set_dialog_id("");           
    c_mmi_storage_save();
    UTIL_LOG_D("done");
    return UTIL_SUCCESS;
}

int32_t c_mmi_register_event_callback(c_mmi_event_callback cb)
{
    _mmi_config.user_config.evt_cb = cb;
    UTIL_LOG_I("register event callback [%p]", cb);

    return UTIL_SUCCESS;
}

uint8_t c_mmi_config_check(void)
{
    int32_t err;

    if (_mmi_config.config_valid == 0) {
        err = c_mmi_config(&_mmi_config.user_config);
        if (err) {
            UTIL_LOG_E("config err %d", err);
            return 0;
        }
    }
    return 1;
}

int32_t c_mmi_config_print(void)
{
    UTIL_LOG_I(">>>>>>>>>>> mmi config start <<<<<<<<<<<");
    UTIL_LOG_I("device_name [%s]", _mmi_config.device_name);
    UTIL_LOG_I("dialog_id [%s]", _mmi_config.dialog_id);
    UTIL_LOG_I("event_callback [%p]", _mmi_config.user_config.evt_cb);
    UTIL_LOG_I("work_mode [%s]", c_mmi_get_work_mode_str());
    UTIL_LOG_I("text_mode [%s]", c_mmi_get_text_mode_str());
    UTIL_LOG_I("voice_id [%s]", _mmi_config.user_config.voice_id);
    UTIL_LOG_I("story_voice_id [%s]", _mmi_config.user_config.story_voice_id);
    UTIL_LOG_I("upstream_mode [%s]", c_mmi_get_upstream_mode_str());
    UTIL_LOG_I("downstream_mode [%s]", c_mmi_get_downstream_mode_str());
    UTIL_LOG_I("recorder_rb_size [%d]", _mmi_config.user_config.recorder_rb_size);
    UTIL_LOG_I("player_rb_size [%d]", _mmi_config.user_config.player_rb_size);
    UTIL_LOG_I("transmit_rate_limit [%d]", _mmi_config.user_config.transmit_rate_limit);
    UTIL_LOG_I("enable_cbr [%d]", _mmi_config.user_config.enable_cbr);
    UTIL_LOG_I("frame_size [%d]", _mmi_config.user_config.frame_size);
    UTIL_LOG_I("bit_rate [%d]", _mmi_config.user_config.bit_rate);
    UTIL_LOG_I("us_sample_rate [%d]", _mmi_config.user_config.us_sample_rate);
    UTIL_LOG_I("ds_sample_rate [%d]", _mmi_config.user_config.ds_sample_rate);
    UTIL_LOG_I("vocabulary_id [%p]", _mmi_config.user_config.vocabulary_id);
    UTIL_LOG_I("vocabulary_id [%s]", _mmi_config.user_config.vocabulary_id ? _mmi_config.user_config.vocabulary_id : "NULL");
    UTIL_LOG_I("volume [%d]", _mmi_config.user_config.volume);
    UTIL_LOG_I("speech_rate [%d]", _mmi_config.user_config.speech_rate);
    UTIL_LOG_I("pitch_rate [%d]", _mmi_config.user_config.pitch_rate);
    UTIL_LOG_I(">>>>>>>>>>> mmi config end <<<<<<<<<<<");

    return UTIL_SUCCESS;
}

char *c_mmi_get_upstream_type_str(void)
{
    switch (_mmi_config.upstream_type) {
        case C_MMI_STREAM_TYPE_AUDIO_ONLY:
            return "AudioOnly";
        case C_MMI_STREAM_TYPE_AUDIO_AND_VIDEO:
            return "AudioAndVideo";
        default:
            return "AudioOnly";
    }
}

int32_t c_mmi_set_upstream_type(uint8_t stream_type)
{
    if (stream_type >= C_MMI_STREAM_TYPE_MAX) {
        UTIL_LOG_E("stream_type err[%u]", stream_type);
        return UTIL_ERR_INVALID_PARAM;
    }

    _mmi_config.upstream_type = stream_type;
    UTIL_LOG_D("upstream_type[%s]", c_mmi_get_upstream_type_str());

    return UTIL_SUCCESS;
}

// typedef struct _config_info_t {
//     uint8_t wy_music_enable;
// } config_info_t;

// static config_info_t _config_info = {
//     .wy_music_enable = 0,
// };

int32_t c_mmi_config_update(char *json_str)
{
    cJSON *root;
    cJSON *item;
    int32_t err;
    
    root = cJSON_Parse(json_str);
    if (root == NULL) {
        UTIL_LOG_E("parse config file failed");
        return UTIL_ERR_FAIL;
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "app_id");
    if (cJSON_IsString(item)) {
        err = c_mmi_storage_set_app_id_str(item->valuestring);
        if (err) {
            UTIL_LOG_E("load app_id error [%s]", item->valuestring);
        } else {
            UTIL_LOG_D("load app_id [%s]", item->valuestring);
        }
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "device_name");
    if (cJSON_IsString(item)) {
        err = c_mmi_set_device_name(item->valuestring);
        if (err) {
            UTIL_LOG_E("load device_name error [%s]", item->valuestring);
        } else {
            // 同步 dn 至 mmi_config
            c_mmi_storage_get_device_name(_mmi_config.device_name);
            UTIL_LOG_D("load device_name [%s]", item->valuestring);
        }
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "api_key");
    if (cJSON_IsString(item)) {
        if (strlen(item->valuestring) == C_MMI_API_KEY_LEN) {
            c_mmi_storage_set_api_key(item->valuestring);
            UTIL_LOG_D("load api_key [%s]", item->valuestring);
        } else {
            UTIL_LOG_E("api_key error [%s]", item->valuestring);
        }
    }

    if (c_license_is_enable()) {
        item = cJSON_GetObjectItemCaseSensitive(root, "app_secret");
        if (cJSON_IsString(item)) {
            if (strlen(item->valuestring) == C_LICENSE_APP_SECRET_LEN * 2) {
                c_license_set_app_secret_str(item->valuestring);
                UTIL_LOG_D("load app_secret [%s]", item->valuestring);
            } else {
                UTIL_LOG_E("app_secret error [%s]", item->valuestring);
            }
        }

        item = cJSON_GetObjectItemCaseSensitive(root, "device_secret");
        if (cJSON_IsString(item)) {
            c_license_set_device_secret_str(item->valuestring);
        }
    } else {
        item = cJSON_GetObjectItemCaseSensitive(root, "workspace_id");
        if (cJSON_IsString(item)) {
            c_mmi_storage_set_ws_id(item->valuestring);
        }
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "work_mode");
    if (cJSON_IsString(item)) {
        if (strcmp(item->valuestring, "push2talk") == 0) {
            _mmi_config.user_config.work_mode = C_MMI_MODE_PUSH2TALK;
        } else if (strcmp(item->valuestring, "tap2talk") == 0) {
            _mmi_config.user_config.work_mode = C_MMI_MODE_TAP2TALK;
        } else if (strcmp(item->valuestring, "duplex") == 0) {
            _mmi_config.user_config.work_mode = C_MMI_MODE_DUPLEX;
        } else {
            UTIL_LOG_E("work_mode error [%s]", item->valuestring);
        }
        UTIL_LOG_D("load work_mode [%s]", c_mmi_get_work_mode_str());
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "text_mode");
    if (cJSON_IsString(item)) {
        if (strcmp(item->valuestring, "none") == 0) {
            _mmi_config.user_config.text_mode = C_MMI_TEXT_MODE_NONE;
        } else if (strcmp(item->valuestring, "asr") == 0) {
            _mmi_config.user_config.text_mode = C_MMI_TEXT_MODE_ASR_ONLY;
        } else if (strcmp(item->valuestring, "llm") == 0) {
            _mmi_config.user_config.text_mode = C_MMI_TEXT_MODE_LLM_ONLY;
        } else if (strcmp(item->valuestring, "both") == 0) {
            _mmi_config.user_config.text_mode = C_MMI_TEXT_MODE_BOTH;
        } else {
            UTIL_LOG_E("text_mode error [%s]", item->valuestring);
        }
        UTIL_LOG_D("load text_mode [%s]", c_mmi_get_text_mode_str());
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "incremental_response");
    if (cJSON_IsBool(item)) {
        if (cJSON_IsTrue(item)) {
            _mmi_config.user_config.incremental_response = 1;
        } else{
            _mmi_config.user_config.incremental_response = 0;
        }
        UTIL_LOG_D("load incremental_response [%d]", _mmi_config.user_config.incremental_response);
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "response_text");
    if (cJSON_IsBool(item)) {
        if (cJSON_IsTrue(item)) {
            _mmi_config.user_config.response_text = 1;
        } else{
            _mmi_config.user_config.response_text = 0;
        }
        UTIL_LOG_D("load response_text [%d]", _mmi_config.user_config.response_text);
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "reset_dialog_id");
    if (cJSON_IsBool(item)) {
        if (cJSON_IsTrue(item)) {
            UTIL_LOG_D("reset_dialog");
            c_mmi_reset_dialog_id();
        }
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "voice_id");
    if (cJSON_IsString(item)) {
        c_mmi_set_voice_id(item->valuestring);
        UTIL_LOG_D("load voice_id [%s]", item->valuestring);
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "story_voice_id");
    if (cJSON_IsString(item)) {
        c_mmi_set_story_voice_id(item->valuestring);
        UTIL_LOG_D("load story_voice_id [%s]", item->valuestring);
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "upstream_mode");
    if (cJSON_IsString(item)) {
        if (strcmp(item->valuestring, "pcm") == 0) {
            _mmi_config.user_config.upstream_mode = C_MMI_STREAM_MODE_PCM;
        } else if (strcmp(item->valuestring, "opus_ogg") == 0) {
            _mmi_config.user_config.upstream_mode = C_MMI_STREAM_MODE_OPUS_OGG;
        } else if (strcmp(item->valuestring, "opus_raw") == 0) {
            _mmi_config.user_config.upstream_mode = C_MMI_STREAM_MODE_OPUS_RAW;
        } else {
            UTIL_LOG_E("upstream_mode error [%s]", item->valuestring);
        }
        UTIL_LOG_D("load upstream_mode [%s]", c_mmi_get_upstream_mode_str());
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "downstream_mode");
    if (cJSON_IsString(item)) {
        if (strcmp(item->valuestring, "pcm") == 0) {
            _mmi_config.user_config.downstream_mode = C_MMI_STREAM_MODE_PCM;
        } else if (strcmp(item->valuestring, "opus_ogg") == 0) {
            _mmi_config.user_config.downstream_mode = C_MMI_STREAM_MODE_OPUS_OGG;
        } else if (strcmp(item->valuestring, "opus_raw") == 0) {
            _mmi_config.user_config.downstream_mode = C_MMI_STREAM_MODE_OPUS_RAW;
        } else if (strcmp(item->valuestring, "mp3") == 0) {
            _mmi_config.user_config.downstream_mode = C_MMI_STREAM_MODE_MP3;
        } else {
            UTIL_LOG_E("downstream_mode error [%s]", item->valuestring);
        }
        UTIL_LOG_D("load downstream_mode [%s]", c_mmi_get_downstream_mode_str());
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "us_sample_rate");
    if (cJSON_IsNumber(item)) {
        _mmi_config.user_config.us_sample_rate = item->valueint;
        UTIL_LOG_D("load us_sample_rate [%d]", _mmi_config.user_config.us_sample_rate);
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "ds_sample_rate");
    if (cJSON_IsNumber(item)) {
        _mmi_config.user_config.ds_sample_rate = item->valueint;
        UTIL_LOG_D("load ds_sample_rate [%d]", _mmi_config.user_config.ds_sample_rate);
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "transmit_rate_limit");
    if (cJSON_IsNumber(item)) {
        _mmi_config.user_config.transmit_rate_limit = item->valueint;
        UTIL_LOG_D("load transmit_rate_limit [%d]", _mmi_config.user_config.transmit_rate_limit);
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "enable_cbr");
    if (cJSON_IsBool(item)) {
        if (cJSON_IsTrue(item)) {
            _mmi_config.user_config.enable_cbr = 1;
        } else {
            _mmi_config.user_config.enable_cbr = 0;
        }
        UTIL_LOG_D("load enable_cbr [%d]", _mmi_config.user_config.enable_cbr);
    }

    if (_mmi_config.user_config.enable_cbr) {
        item = cJSON_GetObjectItemCaseSensitive(root, "frame_size");
        if (cJSON_IsNumber(item)) {
            _mmi_config.user_config.frame_size = item->valueint;
            UTIL_LOG_D("load frame_size [%d]", _mmi_config.user_config.frame_size);
        }

        item = cJSON_GetObjectItemCaseSensitive(root, "bit_rate");
        if (cJSON_IsNumber(item)) {
            _mmi_config.user_config.bit_rate = item->valueint;
            UTIL_LOG_D("load bit_rate [%d]", _mmi_config.user_config.bit_rate);
        }
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "volume");
    if (cJSON_IsNumber(item)) {
        _mmi_config.user_config.volume = item->valueint;
        UTIL_LOG_D("load volume [%d]", _mmi_config.user_config.volume);
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "speech_rate");
    if (cJSON_IsNumber(item)) {
        _mmi_config.user_config.speech_rate = item->valueint;
        UTIL_LOG_D("load speech_rate [%d]", _mmi_config.user_config.speech_rate);
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "pitch_rate");
    if (cJSON_IsNumber(item)) {
        _mmi_config.user_config.pitch_rate = item->valueint;
        UTIL_LOG_D("load pitch_rate [%d]", _mmi_config.user_config.pitch_rate);
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "vocabulary_id");
    if (cJSON_IsString(item)) {
        char *tmp;
        tmp = util_malloc(strlen(item->valuestring) + 1);
        if (tmp) {
            if (_mmi_config.user_config.vocabulary_id) util_free(_mmi_config.user_config.vocabulary_id);
            memcpy(tmp, item->valuestring, strlen(item->valuestring) + 1);
            _mmi_config.user_config.vocabulary_id = tmp;
            UTIL_LOG_D("load vocabulary_id [%s]", _mmi_config.user_config.vocabulary_id);
        } else {
            UTIL_LOG_E("vocabulary_id no mem");
        }
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "user_id");
    if (cJSON_IsString(item)) {
        char *tmp;
        tmp = util_malloc(strlen(item->valuestring) + 1);
        if (tmp) {
            if (_mmi_config.user_config.user_id) util_free(_mmi_config.user_config.user_id);
            memcpy(tmp, item->valuestring, strlen(item->valuestring) + 1);
            _mmi_config.user_config.user_id = tmp;
            UTIL_LOG_D("load user_id [%s]", _mmi_config.user_config.user_id);
        } else {
            UTIL_LOG_E("no mem");
        }
    }

    cJSON_Delete(root);

    return UTIL_SUCCESS;
}

char *c_mmi_config_get_json(void)
{
    cJSON *root;
    char *json_str;
    int32_t ret;

    char app_id[C_MMI_APP_ID_STR_LEN + 1] = {0};
    char device_name[C_MMI_DN_STR_MAX + 1] = {0};
    char api_key[C_MMI_API_KEY_LEN + 1] = {0};

    root = cJSON_CreateObject();
    if (root == NULL) {
        UTIL_LOG_E("cJSON_CreateObject failed");
        return NULL;
    }

    ret = c_mmi_storage_get_app_id_str(app_id);
    if (ret == UTIL_SUCCESS) {
        cJSON_AddStringToObject(root, "app_id", app_id);
    }
    ret = c_mmi_storage_get_device_name(device_name);
    if (ret == UTIL_SUCCESS) {
        cJSON_AddStringToObject(root, "device_name", device_name);
    }
    ret = c_mmi_storage_get_api_key(api_key);
    if (ret == UTIL_SUCCESS) {
        cJSON_AddStringToObject(root, "api_key", api_key);
    }

    if (c_license_is_enable()) {
        uint8_t app_secret[C_LICENSE_APP_SECRET_LEN] = {0};
        ret = c_license_get_app_secret(app_secret);
        if (ret == UTIL_SUCCESS) {
            cJSON_AddStringToObject(root, "app_secret", hex_str(app_secret, C_LICENSE_APP_SECRET_LEN));
        }
    } else {
        char ws_id[C_MMI_WORKSPACE_ID_LEN + 1] = {0};
        ret = c_mmi_storage_get_ws_id(ws_id);
        if (ret == UTIL_SUCCESS) {
            cJSON_AddStringToObject(root, "workspace_id", ws_id);
        }
    }
    
    if (_mmi_config.user_config.work_mode) {
        cJSON_AddStringToObject(root, "work_mode", c_mmi_get_work_mode_str());
    }

    if (_mmi_config.user_config.text_mode) {
        cJSON_AddStringToObject(root, "text_mode", c_mmi_get_text_mode_str());
    }

    cJSON_AddBoolToObject(root, "incremental_response", _mmi_config.user_config.incremental_response);
    cJSON_AddBoolToObject(root, "response_text", _mmi_config.user_config.response_text);

    if (strlen(_mmi_config.user_config.voice_id)) {
        cJSON_AddStringToObject(root, "voice_id", _mmi_config.user_config.voice_id);
    }
    if (strlen(_mmi_config.user_config.story_voice_id)) {
        cJSON_AddStringToObject(root, "story_voice_id", _mmi_config.user_config.story_voice_id);
    }

    cJSON_AddStringToObject(root, "upstream_mode", c_mmi_get_upstream_mode_str());
    cJSON_AddStringToObject(root, "downstream_mode", c_mmi_get_downstream_mode_str());

    cJSON_AddNumberToObject(root, "us_sample_rate", _mmi_config.user_config.us_sample_rate);
    cJSON_AddNumberToObject(root, "ds_sample_rate", _mmi_config.user_config.ds_sample_rate);

    cJSON_AddNumberToObject(root, "transmit_rate_limit", _mmi_config.user_config.transmit_rate_limit);
    cJSON_AddBoolToObject(root, "enable_cbr", _mmi_config.user_config.enable_cbr);
    cJSON_AddNumberToObject(root, "frame_size", _mmi_config.user_config.frame_size);
    cJSON_AddNumberToObject(root, "bit_rate", _mmi_config.user_config.bit_rate);

    cJSON_AddNumberToObject(root, "volume", _mmi_config.user_config.volume);
    cJSON_AddNumberToObject(root, "speech_rate", _mmi_config.user_config.speech_rate);
    cJSON_AddNumberToObject(root, "pitch_rate", _mmi_config.user_config.pitch_rate);

    if (_mmi_config.user_config.user_id && strlen(_mmi_config.user_config.user_id)) {
        cJSON_AddStringToObject(root, "user_id", _mmi_config.user_config.user_id);
    }
    if (_mmi_config.user_config.vocabulary_id && strlen(_mmi_config.user_config.vocabulary_id)) {
        cJSON_AddStringToObject(root, "vocabulary_id", _mmi_config.user_config.vocabulary_id);
    }

    json_str = cJSON_Print(root);
    cJSON_Delete(root);

    if (json_str == NULL) {
        UTIL_LOG_E("cJSON_Print failed", json_str);
    }
    UTIL_LOG_D("json [%s]", json_str);
    return json_str;
}

int32_t c_mmi_config_set_prompt_param(char *json_str)
{
    cJSON *root;
    c_mmi_prompt_pram_t prompt[100];
    uint32_t count = 0;

    root = cJSON_Parse(json_str);
    if (root == NULL) {
        UTIL_LOG_E("parse err");
        return UTIL_ERR_FAIL;
    }

    if (!cJSON_IsObject(root) == 0) {
        UTIL_LOG_E("no obj");
        cJSON_Delete(root);
        return UTIL_ERR_FAIL;
    }

    // 1. 获取第一个子节点
    cJSON *item = root->child;

    // 2. 循环遍历链表，直到 item 为 NULL
    while (item) {
        // 根据类型处理值 (Value)
        if (cJSON_IsString(item) == 0) {
            UTIL_LOG_E("name err");
            cJSON_Delete(root);
            return UTIL_ERR_FAIL;
        }

        // 得到节点信息
        // item->string 存储了 key 的名称 (如 "name", "skill")
        prompt[count].key = item->string;
        prompt[count].value = item->valuestring;
        UTIL_LOG_D("add [%d][%s]", count, prompt[count].key);
        count++;

        // 3. 移动到下一个兄弟节点
        item = item->next;
    }

    c_mmi_data_set_prompt_param(prompt, count);

    return UTIL_SUCCESS;
}