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
/**
  *FileName:   hal_player_queue.c
  *Date:       2025-08-28 15:10:59
  *Version:    1.0
  *Path:       ali_sdk/internal/hal/esp32/hal_player_queue.c
*/

#include "hal_player.h"
#include "c_decoder.h"
#include "c_audio_queue.h"
#include "c_mmi_config.h"
#include "c_mmi_msg.h"
#include "hal_util_task.h"
#include "im_af_player.h"

#include <string.h>

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#define PLAYER_TASK_PRIORITY    (C_UTIL_TASK_PRIO_BASE + 3)
#define PLAYER_STACK_SIZE       (8 * 1024)

#define PLAYER_FRAME_TIME       (20)

typedef struct _player_info_t {
    uint8_t inited;
    uint8_t work;

    uint32_t frame_size;
    uint8_t *frame;

    uint8_t task_running;
    util_task_t *task;

    uint32_t sample_rate;
    uint8_t bit_width;
    uint8_t channels;

    uint32_t queue_id;

    uint8_t play_status;  //  0:初始状态 1:播放中         2:结束状态
    volatile uint8_t tts_started;
    volatile uint8_t tts_eos_sent;
    volatile uint8_t tts_wait_complete;
    volatile uint8_t tts_complete_pending;
    volatile uint8_t tts_abort_pending;
} player_info_t;

static player_info_t _hal_player_info = { 0 };
static im_af_player_handle_t player_handle = IM_AF_PLAYER_INVALID_HANDLE;
static im_af_player_handle_t _hal_player_event_handle = IM_AF_PLAYER_INVALID_HANDLE;
static bool _hal_player_interrupt = false;
static hal_player_tts_event_cb _hal_player_tts_cb = NULL;
static void *_hal_player_tts_user_data = NULL;

extern uint8_t c_mmi_audio_recv_all(void);

static void hal_player_notify_tts_event(hal_player_tts_event_t event)
{
    if (_hal_player_tts_cb) {
        _hal_player_tts_cb(event, _hal_player_tts_user_data);
    }
}

static void hal_player_reset_tts_state(void)
{
    _hal_player_info.tts_started = 0;
    _hal_player_info.tts_eos_sent = 0;
    _hal_player_info.tts_wait_complete = 0;
    _hal_player_info.tts_complete_pending = 0;
    _hal_player_info.tts_abort_pending = 0;
}

static void hal_player_stream_event_cb(im_af_player_handle_t handle,
                                       im_af_player_event_t event,
                                       void *user_data)
{
    (void)user_data;

    if (handle != _hal_player_event_handle) {
        return;
    }

    switch (event) {
        case IM_AF_PLAYER_EVENT_COMPLETE:
            _hal_player_info.tts_complete_pending = 1;
            break;
        case IM_AF_PLAYER_EVENT_ERROR:
        case IM_AF_PLAYER_EVENT_INTERRUPTED:
        case IM_AF_PLAYER_EVENT_STOPPED:
            _hal_player_info.tts_abort_pending = 1;
            break;
        default:
            break;
    }
}

static int32_t hal_player_ensure_core_ready(void)
{
    if (im_af_player_is_initialized()) {
        return UTIL_SUCCESS;
    }

    UTIL_LOG_E("imaf player is not initialized");
    return UTIL_ERR_FAIL;
}

static int32_t hal_player_open_stream_if_needed(void)
{
    im_af_pcm_format_t format;
    im_af_player_stream_cfg_t stream_cfg;
    im_af_player_task_cfg_t attr;
    int ret;

    if (player_handle != IM_AF_PLAYER_INVALID_HANDLE) {
        return UTIL_SUCCESS;
    }

    ret = hal_player_ensure_core_ready();
    if (ret != UTIL_SUCCESS) {
        return ret;
    }

    memset(&format, 0, sizeof(format));
    format.sample_rate_hz = _hal_player_info.sample_rate;
    format.channels = _hal_player_info.channels;
    format.bits_per_sample = _hal_player_info.bit_width;
    switch (_hal_player_info.bit_width) {
        case 8u:
            format.sample_format = IM_AF_SAMPLE_S8LE;
            break;
        case 16u:
            format.sample_format = IM_AF_SAMPLE_S16LE;
            break;
        case 24u:
            format.sample_format = IM_AF_SAMPLE_S24LE;
            break;
        case 32u:
            format.sample_format = IM_AF_SAMPLE_S32LE;
            break;
        default:
            UTIL_LOG_E("unsupported player sample width: %u", _hal_player_info.bit_width);
            return UTIL_ERR_INVALID_PARAM;
    }

    im_af_player_stream_cfg_set_default(&stream_cfg);
    stream_cfg.pcm_input_format = format;

   
    stream_cfg.resume_threshold_ms = 300u;   /* 断流恢复更快，空洞更短 默认300ms */
    stream_cfg.overflow_policy     = IM_AF_PLAYER_OVERFLOW_BLOCK;//默认值
    stream_cfg.underflow_policy    = IM_AF_PLAYER_UNDERFLOW_SILENCE;//默认值

    memset(&attr, 0, sizeof(attr));
    attr.name = "aliyun_hal_player";
    attr.pri = IM_AF_PLAYER_PRI_HIGH;
    attr.auto_start = true;
    attr.auto_close = false;
    attr.event_cb = hal_player_stream_event_cb;
    attr.user_data = NULL;

    ret = im_af_player_open_stream(&stream_cfg, &attr, &player_handle);
    if (ret != IM_AF_OK) {
        UTIL_LOG_E("open stream failed: %d", ret);
        player_handle = IM_AF_PLAYER_INVALID_HANDLE;
        return UTIL_ERR_FAIL;
    }
    _hal_player_event_handle = player_handle;

    return UTIL_SUCCESS;
}

static void hal_player_close_stream(bool stop_first)
{
    if (player_handle == IM_AF_PLAYER_INVALID_HANDLE) {
        return;
    }

    if (stop_first) {
        im_af_player_stop(player_handle);
    }

    im_af_player_close(player_handle);
    player_handle = IM_AF_PLAYER_INVALID_HANDLE;
    _hal_player_event_handle = IM_AF_PLAYER_INVALID_HANDLE;
}

static int32_t hal_player_resize_frame(uint32_t frame_size)
{
    uint8_t *frame;

    if (_hal_player_info.frame != NULL && _hal_player_info.frame_size == frame_size) {
        return UTIL_SUCCESS;
    }

    frame = util_malloc(frame_size);
    if (frame == NULL) {
        UTIL_LOG_E("malloc frame err");
        return UTIL_ERR_NO_MEMORY;
    }

    if (_hal_player_info.frame != NULL) {
        util_free(_hal_player_info.frame);
    }

    _hal_player_info.frame = frame;
    _hal_player_info.frame_size = frame_size;
    return UTIL_SUCCESS;
}

static void hal_player_log_state(const char *tag)
{
    UTIL_LOG_I("%s work:%d play_status:%d handle:%lu interrupt:%d",
               tag,
               _hal_player_info.work,
               _hal_player_info.play_status,
               (unsigned long)player_handle,
               _hal_player_interrupt);
}

static void hal_player_finish_tts_playback(void)
{
    uint8_t notify = (_hal_player_info.tts_started || _hal_player_info.tts_wait_complete);

    hal_player_log_state("local complete begin");
    if (player_handle != IM_AF_PLAYER_INVALID_HANDLE) {
        hal_player_close_stream(false);
    }
    _hal_player_interrupt = false;
    _hal_player_info.play_status = 2;
    hal_player_log_state("local complete end");

    if (notify) {
        hal_player_notify_tts_event(HAL_PLAYER_TTS_EVENT_COMPLETE);
    }
    hal_player_reset_tts_state();
}

static void hal_player_abort_tts_playback(const char *reason)
{
    uint8_t notify = (_hal_player_info.tts_started || _hal_player_info.tts_wait_complete);

    hal_player_log_state(reason);
    c_audio_queue_stop(_hal_player_info.queue_id);
    if (player_handle != IM_AF_PLAYER_INVALID_HANDLE) {
        hal_player_close_stream(true);
    }
    _hal_player_interrupt = false;
    _hal_player_info.play_status = 0;
    hal_player_log_state("local abort end");

    if (notify) {
        hal_player_notify_tts_event(HAL_PLAYER_TTS_EVENT_ABORT);
    }
    hal_player_reset_tts_state();
}

int32_t hal_player_deinit(void)
{
    _hal_player_info.task_running = 0;

    return UTIL_SUCCESS;
}

static int32_t _player_deinit(void)
{
#if PCM_STORAGE_ENABLE
    util_data_dump_close(0);
#endif

    hal_player_close_stream(true);
    hal_player_reset_tts_state();

    _hal_player_info.work = 0;
    _hal_player_info.task_running = 0;
    _hal_player_info.play_status = 0;

    if (_hal_player_info.frame) {
        util_free(_hal_player_info.frame);
        _hal_player_info.frame = NULL;
    }

    _hal_player_info.inited = 0;
    return UTIL_SUCCESS;
}

static void _player_task_entry(void* param)
{
    uint32_t size;

    UTIL_LOG_I("_player_task_entry in \n");
    player_handle = IM_AF_PLAYER_INVALID_HANDLE;

    while (_hal_player_info.task_running) {
        if (_hal_player_info.tts_abort_pending) {
            _hal_player_info.tts_abort_pending = 0;
            _hal_player_info.work = 0;
            hal_player_abort_tts_playback("player event abort");
            util_msleep(10);
            continue;
        }

        if (_hal_player_info.tts_complete_pending) {
            _hal_player_info.tts_complete_pending = 0;
            _hal_player_info.work = 0;
            hal_player_finish_tts_playback();
            util_msleep(10);
            continue;
        }

        if (_hal_player_info.work) {
            size = c_decoder_get_data(_hal_player_info.frame, _hal_player_info.frame_size);
            c_audio_queue_notify_play(_hal_player_info.queue_id, size);

            if (size == 0) {
                //UTIL_LOG_I("_player_task_entry no data \n");
                size = _hal_player_info.frame_size;
                memset(_hal_player_info.frame, 0, size);
                // UTIL_LOG_W("fill %d", size);
                if(c_mmi_audio_recv_all())
                {
                    hal_player_log_state("recv_all -> draining");
                    if (player_handle != IM_AF_PLAYER_INVALID_HANDLE &&
                        _hal_player_info.tts_started &&
                        !_hal_player_info.tts_eos_sent) {
                        if (im_af_player_set_eos(player_handle) == IM_AF_OK) {
                            _hal_player_info.tts_eos_sent = 1;
                            _hal_player_info.tts_wait_complete = 1;
                            UTIL_LOG_I("tts stream eos sent");
                        } else {
                            UTIL_LOG_E("tts stream eos failed");
                            _hal_player_info.tts_abort_pending = 1;
                            _hal_player_info.work = 0;
                        }
                    }
                    c_audio_queue_stop(_hal_player_info.queue_id);
                    //hal_player_stop();
                    UTIL_LOG_W("c_mmi_audio_recv_all play end 000 ===");
                    if(c_mmi_get_work_mode() == C_MMI_MODE_TAP2TALK) {
                        UTIL_LOG_W("c_mmi_audio_recv_all play end");
                        //c_mmi_speech_start();
                    }
                    
                } else {
                    {
                        static uint32_t fill_count = 0;
                        if (++fill_count == 300) {
                            fill_count = 0;
                            // hal_player_stop();
                            //UTIL_LOG_W("fill %d x 50, %d ms x 50", size, PLAYER_FRAME_TIME);
                        }
                    }
                    util_msleep(2);
                }
            } else {
                if (hal_player_open_stream_if_needed() != UTIL_SUCCESS) {
                    util_msleep(20);
                    continue;
                }
                if (im_af_player_write(player_handle, _hal_player_info.frame, size, 1000u) != (int)size) {
                    UTIL_LOG_E("player write failed: size=%lu", (unsigned long)size);
                    _hal_player_info.tts_abort_pending = 1;
                    _hal_player_info.work = 0;
                    c_audio_queue_stop(_hal_player_info.queue_id);
                    util_msleep(20);
                    continue;
                }
                if (!_hal_player_info.tts_started) {
                    _hal_player_info.tts_started = 1;
                    hal_player_notify_tts_event(HAL_PLAYER_TTS_EVENT_START);
                }
                _hal_player_info.play_status = 1;
                UTIL_LOG_D("_player_task_entry play [%lu] frame_size:%lu handle:%lu \n",
                           (unsigned long)size,
                           (unsigned long)_hal_player_info.frame_size,
                           (unsigned long)player_handle);
                util_msleep(10);
            }
            
        }else {
            if (player_handle != IM_AF_PLAYER_INVALID_HANDLE) {
                if (_hal_player_interrupt) {
                    hal_player_abort_tts_playback("real stop begin");
                } else if (_hal_player_info.tts_wait_complete) {
                    im_af_player_task_state_t state;

                    if (im_af_player_get_state(player_handle, &state) == IM_AF_OK &&
                        state == IM_AF_PLAYER_COMPLETED) {
                        hal_player_finish_tts_playback();
                        util_msleep(10);
                        continue;
                    }
                    util_msleep(10);
                    continue;
                } else {
                    hal_player_abort_tts_playback("real stop begin");
                }
            }

            util_msleep(10);
        }
    }

    _player_deinit();

    util_task_t* del_task = _hal_player_info.task;
    _hal_player_info.task = NULL;
    UTIL_LOG_I("_player_task_entry out");
    util_task_delete(del_task);
}

static int32_t _player_init(void)
{
    int32_t err;

#if PCM_STORAGE_ENABLE
    util_data_dump_init(0, "/sdcard/player_0.pcm");
#endif
    printf("_player_init \n");

    err = hal_player_ensure_core_ready();
    if (err != UTIL_SUCCESS) {
        return err;
    }

    UTIL_LOG_I("frame [%p/%lu]", _hal_player_info.frame, (unsigned long)_hal_player_info.frame_size);

    _hal_player_info.task_running = 1;
    // 创建task用于将ring buffer音频数据存储发送给spk
    if (_hal_player_info.task == NULL) {
        _hal_player_info.task = util_task_create("hal_player", PLAYER_TASK_PRIORITY, PLAYER_STACK_SIZE, _player_task_entry, NULL);
    }

    _hal_player_info.inited = 1;
    UTIL_LOG_I("done");

    return UTIL_SUCCESS;
}

int32_t hal_player_update(c_decoder_info_t *decoder)
{
    int32_t err;
    uint16_t sample_rate = decoder->format.sample_rate;
    uint8_t bit_width = decoder->format.bit_width;
    uint8_t channels = decoder->format.channels;
    uint32_t frame_size;

    printf("hal_player_update \n");

    if (sample_rate == 0 || bit_width == 0 || channels == 0) {
        UTIL_LOG_E("invalid param [%d/%d/%d]", sample_rate, bit_width, channels);
        return UTIL_ERR_INVALID_PARAM;
    }

    frame_size = sample_rate * PLAYER_FRAME_TIME / 1000 * channels * bit_width / 8;

    if (_hal_player_info.inited == 0) {
        _hal_player_info.sample_rate = sample_rate;
        _hal_player_info.bit_width = bit_width;
        _hal_player_info.channels = channels;

        err = hal_player_resize_frame(frame_size);
        if (err != UTIL_SUCCESS) {
            return err;
        }

        err = _player_init();
        if (err != UTIL_SUCCESS) {
            return err;
        }
    }
    
    if (!_hal_player_info.task_running) {
        UTIL_LOG_E("player is not running");
        return UTIL_ERR_FAIL;
    }
    // 更新queue id
    _hal_player_info.queue_id = decoder->queue_id;
    if (sample_rate == _hal_player_info.sample_rate && bit_width == _hal_player_info.bit_width && channels == _hal_player_info.channels) {
        UTIL_LOG_I("player no change");
        return UTIL_SUCCESS;
    }

    uint8_t pre_state = _hal_player_info.work;
    _hal_player_info.work = 0;
    // 等待当前音频帧播放完成，确保平滑过渡
    util_msleep(20);
    hal_player_reset_tts_state();
    _hal_player_info.play_status = 0;
    hal_player_close_stream(true);

    _hal_player_info.sample_rate = sample_rate;
    _hal_player_info.bit_width = bit_width;
    _hal_player_info.channels = channels;
    err = hal_player_resize_frame(frame_size);
    if (err != UTIL_SUCCESS) {
        _hal_player_info.work = pre_state;
        return err;
    }
    UTIL_LOG_I("set [%d/%d/%d]", sample_rate, bit_width, channels);

    _hal_player_info.work = pre_state;
    return UTIL_SUCCESS;
}

int32_t hal_player_start(void)
{
    UTIL_LOG_D("");
    hal_player_reset_tts_state();
    _hal_player_info.play_status = 0;
    _hal_player_interrupt = false;
    _hal_player_info.work = 1;
    return UTIL_SUCCESS;
}

int32_t hal_player_stop(void)
{
    hal_player_log_state("hal_player_stop req");
    _hal_player_info.work = 0;
    return UTIL_SUCCESS;
}

uint8_t hal_player_is_work(void)
{
    return _hal_player_info.work;
}

int hal_get_player_status(void)
{
    return _hal_player_info.play_status;
}

int hal_player_interrupt(void)
{
    if (hal_player_is_work() || _hal_player_info.tts_wait_complete) {
        _hal_player_interrupt = true;
    }
    return 0;
}

int32_t hal_player_register_tts_event_cb(hal_player_tts_event_cb cb, void *user_data)
{
    _hal_player_tts_cb = cb;
    _hal_player_tts_user_data = user_data;
    return UTIL_SUCCESS;
}
