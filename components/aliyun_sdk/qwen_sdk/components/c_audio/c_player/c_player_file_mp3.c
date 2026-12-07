/*
* Copyright 2025 Alibaba Group Holding Ltd.
* Licensed under the Apache License, Version 2.0 (the "License");
* you may not use this file except in compliance with the License.
* You may obtain a copy of the License at
*     http: *www.apache.org/licenses/LICENSE-2.0
* Unless required by applicable law or agreed to in writing, software
* distributed under the License is distributed on an "AS IS" BASIS,
* WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
* See the License for the specific language governing permissions and
* limitations under the License.
*/

#include "c_player_file_mp3.h"
#include "hal_util_fs.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

/**
 * @brief 本地音乐播放任务状态枚举
 */
enum {
    C_PLAYER_FILE_MP3_STATE_NO_INIT = 0,    ///< 未初始化状态
    C_PLAYER_FILE_MP3_STATE_IDLE,           ///< 空闲状态
    C_PLAYER_FILE_MP3_STATE_PLAYING,        ///< 正在播放
    C_PLAYER_FILE_MP3_STATE_PAUSED,         ///< 已暂停
    C_PLAYER_FILE_MP3_STATE_STOPPED,        ///< 已停止
    C_PLAYER_FILE_MP3_STATE_COMPLETED,      ///< 播放完成
    C_PLAYER_FILE_MP3_STATE_ERROR,          ///< 播放错误
};

typedef struct {
    FILE *fp;
    int32_t pos;
    int32_t size;
} mp3_file_t;

typedef struct {
    uint32_t queue_id;
    int32_t state;
    mp3_file_t mp3_file;
    c_audio_stop_func stop_func;
} audio_data_info_t;

static audio_data_info_t _audio_data_info = { 0 };

static inline int32_t _mp3_file_reset(void)
{
    if (_audio_data_info.mp3_file.fp != NULL) {
        util_close(_audio_data_info.mp3_file.fp);
    }
    memset(&_audio_data_info.mp3_file, 0, sizeof(_audio_data_info.mp3_file));
    return UTIL_SUCCESS;
}

static uint8_t _player_is_finish(void)
{
    if (_audio_data_info.mp3_file.fp && _audio_data_info.mp3_file.pos == _audio_data_info.mp3_file.size) {
        return 1;
    }
    return 0;
}

// 一次读取一帧mp3数据
static uint32_t _player_data_get(uint8_t *buffer, uint32_t size)
{
    uint32_t read_size;

    if (buffer == NULL || size == 0) {
        return 0;
    }
    if (_audio_data_info.state != C_PLAYER_FILE_MP3_STATE_PLAYING || _audio_data_info.mp3_file.fp == NULL) {
        return 0;
    }

    // UTIL_LOG_W("ready %p %p %d", _audio_data_info.mp3_file.fp, buffer, size);
    read_size = util_read(_audio_data_info.mp3_file.fp, buffer, size);
    // UTIL_LOG_W("read_size %d", read_size);
    _audio_data_info.mp3_file.pos += read_size;
    if (read_size) {
        // 播放进度,测试用打印日志
        uint32_t _progress_int = _audio_data_info.mp3_file.pos * 100 / _audio_data_info.mp3_file.size;
        uint32_t _progress_float = (uint64_t)_audio_data_info.mp3_file.pos * 10000 / _audio_data_info.mp3_file.size - _progress_int * 100;
        UTIL_LOG_D("play progress [%d.%02d]%% (%d/%d bytes)", _progress_int, _progress_float, _audio_data_info.mp3_file.pos, _audio_data_info.mp3_file.size);
    }

    return read_size;
}

static int32_t _player_register(void)
{
    if (_audio_data_info.state != C_PLAYER_FILE_MP3_STATE_NO_INIT) {
        return UTIL_SUCCESS;
    }
    memset(&_audio_data_info, 0, sizeof(audio_data_info_t));

    c_decoder_format_t format = {
        .sample_rate = 0,
        .bit_width = 16,
        .channels = 0,
    };
    c_audio_queue_func_t func = {
        .get_data = _player_data_get,
        .is_finish = _player_is_finish,
    };

    // 注册音频队列任务
    _audio_data_info.queue_id = c_audio_queue_register(
        C_AUDIO_QUEUE_PRIO_HIGH,                // 优先级
        C_DECODER_TYPE_MP3,                   // MP3解码器类型
        &format,
        &func
    );

    if (_audio_data_info.queue_id == C_AUDIO_QUEUE_ID_INVALID) {
        UTIL_LOG_E("Failed to register audio queue");
        return UTIL_ERR_INIT_FAIL;
    }
    UTIL_LOG_I("_audio_data_info.queue_id = [%d]", _audio_data_info.queue_id);
    _audio_data_info.state = C_PLAYER_FILE_MP3_STATE_IDLE;

    return UTIL_SUCCESS;
}

// TODO
static int32_t _deinit(void)
{
    if (_audio_data_info.state != C_PLAYER_FILE_MP3_STATE_NO_INIT) {
        c_player_file_mp3_stop();
        c_audio_queue_unregister(_audio_data_info.queue_id);
        memset(&_audio_data_info, 0, sizeof(audio_data_info_t));
    }
    return UTIL_SUCCESS;
}

static int32_t _player_file_mp3_finished(void)
{
    if (_audio_data_info.state != C_PLAYER_FILE_MP3_STATE_COMPLETED) {
        _audio_data_info.state = C_PLAYER_FILE_MP3_STATE_COMPLETED;
        c_audio_queue_stop(_audio_data_info.queue_id);
        _mp3_file_reset();
        if (_audio_data_info.stop_func) {
            _audio_data_info.stop_func();
        }
    }
    UTIL_LOG_I("done");

    return UTIL_SUCCESS;
}

int32_t c_player_file_mp3_start(const char *path, c_audio_stop_func stop_func)
{
    if (_player_register() != UTIL_SUCCESS) {
        UTIL_LOG_E("Failed to register");
        return UTIL_ERR_INIT_FAIL;
    }

    _audio_data_info.state = C_PLAYER_FILE_MP3_STATE_IDLE;

    if (_audio_data_info.mp3_file.fp != NULL) {
        fclose(_audio_data_info.mp3_file.fp);
        _audio_data_info.mp3_file.fp = NULL;
        _audio_data_info.mp3_file.pos = 0;
        _audio_data_info.mp3_file.size = 0;
    }

    _audio_data_info.mp3_file.fp = util_open(path, O_RDONLY);
    if (_audio_data_info.mp3_file.fp == NULL) {
        UTIL_LOG_E("open fail [%s]", path);
        return UTIL_ERR_FAIL;
    }

    _audio_data_info.mp3_file.size = util_fsize(_audio_data_info.mp3_file.fp);
    if (_audio_data_info.mp3_file.size <= 0) {
        UTIL_LOG_E("get file size err [%d]", _audio_data_info.mp3_file.size);
        util_close(_audio_data_info.mp3_file.fp);
        _audio_data_info.mp3_file.fp = NULL;
        _audio_data_info.mp3_file.size = 0;
        return UTIL_ERR_FAIL;
    }
    UTIL_LOG_I("file size = [%d]", _audio_data_info.mp3_file.size);
    util_lseek(_audio_data_info.mp3_file.fp, 0, SEEK_SET);

    _audio_data_info.state = C_PLAYER_FILE_MP3_STATE_PLAYING;
    _audio_data_info.stop_func = stop_func;
    c_audio_queue_start(_audio_data_info.queue_id, _player_file_mp3_finished);
    return UTIL_SUCCESS;
}

// int32_t c_player_file_mp3_pause(void)
// {
//     if (_audio_data_info.state == C_PLAYER_FILE_MP3_STATE_NO_INIT) {
//         UTIL_LOG_E("Failed to init");
//         return UTIL_ERR_INIT_FAIL;
//     }
//     if (_audio_data_info.state == C_PLAYER_FILE_MP3_STATE_PLAYING) {
//         _audio_data_info.state = C_PLAYER_FILE_MP3_STATE_PAUSED;
//         c_audio_queue_pause(_audio_data_info.queue_id);
//     }
//     return UTIL_SUCCESS;
// }

int32_t c_player_file_mp3_resume(void)
{
    if (_audio_data_info.state == C_PLAYER_FILE_MP3_STATE_NO_INIT) {
        UTIL_LOG_E("Failed to init");
        return UTIL_ERR_INIT_FAIL;
    }
    if (_audio_data_info.state == C_PLAYER_FILE_MP3_STATE_PAUSED) {
        _audio_data_info.state = C_PLAYER_FILE_MP3_STATE_PLAYING;
        c_audio_queue_start(_audio_data_info.queue_id, NULL);       //ToDo 需要切换为resume接口
    }
    return UTIL_SUCCESS;
}

int32_t c_player_file_mp3_stop(void)
{
    if (_audio_data_info.state == C_PLAYER_FILE_MP3_STATE_NO_INIT) {
        UTIL_LOG_E("Failed to init");
        return UTIL_ERR_INIT_FAIL;
    }
    if (_audio_data_info.state == C_PLAYER_FILE_MP3_STATE_PLAYING || _audio_data_info.state == C_PLAYER_FILE_MP3_STATE_PAUSED) {
        _audio_data_info.state = C_PLAYER_FILE_MP3_STATE_STOPPED;
        c_audio_queue_stop(_audio_data_info.queue_id);
        _mp3_file_reset();
    }
    return UTIL_SUCCESS;
}

/*******************************TEST CODE***********************************************************/


#define TEST_PATH  "../data/start_speech.pcm"

int32_t c_player_file_mp3_test(void)
{
    extern int32_t c_decoder_start(void);
    c_decoder_start();
    extern int32_t c_player_start(void);
    c_player_start();
    c_player_file_mp3_start(TEST_PATH, NULL);
    util_msleep(100);
    // c_player_file_mp3_pause();
    util_msleep(3000);
    c_player_file_mp3_resume();
    util_msleep(300);
    c_player_file_mp3_stop();
    _deinit();

    c_player_file_mp3_start(TEST_PATH, NULL);
    return UTIL_SUCCESS;
}