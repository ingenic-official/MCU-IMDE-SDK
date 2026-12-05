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


#include "hal_player.h"
#include "c_player.h"
#include "c_mmi.h"
#if ALIYUN_DUMP_AUDIO
#include "c_dump_audio.h"
#endif
#include "c_audio_queue.h"

// static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;
extern uint8_t _log_level;

// #define PCM_STORAGE_ENABLE  0

// // #define HAL_PLAYER_FRAME_SIZE       PLAYER_FRAME_SIZE


#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>

#include "c_decoder.h"

#define MAC_BUFFER_COUNT            (2)
#define HAL_PLAYER_FRAME_SIZE       (2 * 1024)
#define HAL_PLAYER_ZERO_FRAME_TIME_MS   (20)

// static AudioQueueRef _player_info.audio_queue = NULL;
// static AudioQueueBufferRef buffers[MAC_BUFFER_COUNT];

typedef struct _player_info_t {
    AudioQueueRef audio_queue;
    AudioQueueBufferRef buffers[MAC_BUFFER_COUNT];

    uint32_t queue_id;

    uint8_t is_playing;
    uint16_t sample_rate;
    uint8_t bit_width;
    uint8_t channels;

    uint16_t zero_frame_size;
} player_info_t;

static player_info_t _player_info = { 0 };

static int32_t _player_deinit(void)
{
    // 立即停止并清理，第2个参数为true时立即停止
    AudioQueueStop(_player_info.audio_queue, true);
    for (uint8_t i = 0; i < MAC_BUFFER_COUNT; i++) {
        AudioQueueFreeBuffer(_player_info.audio_queue, _player_info.buffers[i]);
    }
    AudioQueueDispose(_player_info.audio_queue, true);
    _player_info.audio_queue = NULL;
    _player_info.is_playing = 0;
    UTIL_LOG_I("_player_deinit");

    return UTIL_SUCCESS;
}

// 回调函数：用于填充音频队列缓冲区
void AudioQueueCallback(void *inUserData, AudioQueueRef inAQ, AudioQueueBufferRef inBuffer)
{
    (void)inUserData;
    // 将 PCM 数据复制到缓冲区
    uint32_t size = 0;
    
    UTIL_LOG_D("work [%d]", c_player_is_work());

    if (c_player_is_work()) {
        size = c_decoder_get_data(inBuffer->mAudioData, HAL_PLAYER_FRAME_SIZE);
        if (size == 0) {
            size = _player_info.zero_frame_size;
            memset(inBuffer->mAudioData, 0, size);
            {
                static uint32_t count = 0;
                count += size;
                if (count > 32000 * 2) {
                    UTIL_LOG_W("fill 32000 * 2 (2s)");
                    count -= 32000 * 2;
                }
            }
        } else {
            c_audio_queue_notify_play(_player_info.queue_id, size);
            // UTIL_LOG_I("play %d", size);
        } 
        inBuffer->mAudioDataByteSize = size;
        
#if ALIYUN_DUMP_AUDIO
        c_dump_audio_player(inBuffer->mAudioData, inBuffer->mAudioDataByteSize);
#endif

#if PCM_STORAGE_ENABLE
        util_data_dump_save(0, inBuffer->mAudioData, inBuffer->mAudioDataByteSize);
#endif
    } else {
        inBuffer->mAudioDataByteSize = HAL_PLAYER_FRAME_SIZE;
        memset(inBuffer->mAudioData, 0, inBuffer->mAudioDataByteSize);
    }

    // 重新入队
    AudioQueueEnqueueBuffer(inAQ, inBuffer, 0, NULL);
}

static int32_t _player_init(uint16_t sample_rate, uint8_t bit_width, uint8_t channels)
{
    OSStatus status;
    AudioStreamBasicDescription audioFormat;

#if PCM_STORAGE_ENABLE
    util_data_dump_init(0, "/Users/" USERNAME "/Desktop/player_0.pcm");
#endif

    _player_info.zero_frame_size = sample_rate * HAL_PLAYER_ZERO_FRAME_TIME_MS / 1000 * bit_width / 8 * channels;
    UTIL_LOG_I("param [%d/%d/%d] [%d]", sample_rate, bit_width, channels, _player_info.zero_frame_size);

    // 初始化音频格式
    audioFormat.mSampleRate = sample_rate;                  // 采样率
    audioFormat.mFormatID = kAudioFormatLinearPCM;          // PCM 格式
    audioFormat.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
    audioFormat.mBitsPerChannel = bit_width;                // 每个样本 ?? 位
    audioFormat.mChannelsPerFrame = channels;               // 声道
    audioFormat.mFramesPerPacket = 1;                       // 每个包包含一帧
    // 每帧字节数（2 字节/通道 × 通道）
    audioFormat.mBytesPerFrame = (audioFormat.mBitsPerChannel / 8) * audioFormat.mChannelsPerFrame;
    // 每包字节数
    audioFormat.mBytesPerPacket = audioFormat.mBytesPerFrame * audioFormat.mFramesPerPacket;
    audioFormat.mReserved = 0;

    // 创建音频队列
    status = AudioQueueNewOutput(&audioFormat, AudioQueueCallback, NULL, NULL, NULL, 0, &_player_info.audio_queue);
    if (status != noErr) {
        UTIL_LOG_E("Failed to create audio queue: %d", (int)status);
        return UTIL_ERR_FAIL;
    }

    // 分配并入队缓冲区
    for (uint8_t i = 0; i < MAC_BUFFER_COUNT; i++) {
        status = AudioQueueAllocateBuffer(_player_info.audio_queue, HAL_PLAYER_FRAME_SIZE, &_player_info.buffers[i]);
        if (status != noErr) {
            UTIL_LOG_E("无法分配音频队列缓冲区: %d", (int)status);
            return UTIL_ERR_NO_MEMORY;
        }
        _player_info.buffers[i]->mAudioDataByteSize = (uint32_t)HAL_PLAYER_FRAME_SIZE;         // 设置缓冲区大小
        // memset(_player_info.buffers[i]->mAudioData, 0, HAL_PLAYER_FRAME_SIZE);               // 填充初始数据
        // AudioQueueEnqueueBuffer(_player_info.audio_queue, _player_info.buffers[i], 0, NULL);
        UTIL_LOG_D("buffers[%d] %p", i, _player_info.buffers[i]);
    }

    // printf("Playing audio... Press Enter to stop.\n");
    UTIL_LOG_I("done");

    return UTIL_SUCCESS;
}

int32_t hal_player_update(c_decoder_info_t *decoder)
{
    _player_info.queue_id = decoder->queue_id;

    if (_player_info.sample_rate != decoder->format.sample_rate ||
        _player_info.bit_width != decoder->format.bit_width ||
        _player_info.channels != decoder->format.channels) { 
        // 重新初始化player
        _player_info.sample_rate = decoder->format.sample_rate;
        _player_info.bit_width = decoder->format.bit_width;
        _player_info.channels = decoder->format.channels;

        if (_player_info.audio_queue) _player_deinit();
        _player_init(_player_info.sample_rate, _player_info.bit_width, _player_info.channels);
    }
    _player_info.is_playing = 0;

    UTIL_LOG_I("done");
    return UTIL_SUCCESS;
}

// int32_t hal_player_init(void)
// {
//     return UTIL_SUCCESS;
// }

// int32_t hal_player_deinit(void)
// {
//     return UTIL_SUCCESS;
// }

int32_t hal_player_start(void)
{
    OSStatus status;

    if (_player_info.is_playing) return UTIL_SUCCESS;

    // 填充音频数据并启动音频队列
    for (uint8_t i = 0; i < MAC_BUFFER_COUNT; i++) {
        _player_info.buffers[i]->mAudioDataByteSize = (uint32_t)HAL_PLAYER_FRAME_SIZE;         // 设置缓冲区大小
        memset(_player_info.buffers[i]->mAudioData, 0, HAL_PLAYER_FRAME_SIZE);               // 填充初始数据
        AudioQueueEnqueueBuffer(_player_info.audio_queue, _player_info.buffers[i], 0, NULL);
        UTIL_LOG_D("buffers[%d] %p", i, _player_info.buffers[i]);
    }
    // 启动音频队列
    status = AudioQueueStart(_player_info.audio_queue, NULL);
    if (status != noErr) {
        UTIL_LOG_E("Failed to start audio queue: %d", (int)status);
        return UTIL_ERR_FAIL;
    } else {
        _player_info.is_playing = 1;
        UTIL_LOG_I("done");
        return UTIL_SUCCESS;
    }
}

int32_t hal_player_stop(void)
{
    OSStatus status;

    // 停止
    status = AudioQueueStop(_player_info.audio_queue, true);
    if (status != noErr) {
        UTIL_LOG_E("AudioQueueStop failed: %d\n", (int)status);
        return UTIL_ERR_FAIL;
    } else {
        AudioQueueReset(_player_info.audio_queue);
        _player_info.is_playing = 0;
        UTIL_LOG_I("done");
        return UTIL_SUCCESS;
    }
}

uint8_t hal_player_is_work(void)
{
    if (_player_info.audio_queue && _player_info.is_playing) {
        return 1;
    } else {
        return 0;
    }
}
