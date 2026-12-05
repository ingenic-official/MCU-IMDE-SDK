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

#include <AudioToolbox/AudioToolbox.h>

#include "hal_player.h"
#include "c_player.h"
#include "c_mmi.h"
#if ALIYUN_DUMP_AUDIO
#include "c_dump_audio.h"
#endif

// static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;
extern uint8_t _log_level;

#define PCM_STORAGE_ENABLE  0
#define MAC_BUFFER_COUNT    2

// #define HAL_PLAYER_FRAME_SIZE       PLAYER_FRAME_SIZE
#define HAL_PLAYER_FRAME_SIZE       (8 * 1024)

// 全局变量
static AudioStreamBasicDescription audioFormat;
static AudioQueueRef audioQueue;
static AudioQueueBufferRef buffers[MAC_BUFFER_COUNT];

// 回调函数：用于填充音频队列缓冲区
void AudioQueueCallback(void *inUserData, AudioQueueRef inAQ, AudioQueueBufferRef inBuffer) {
    // 将 PCM 数据复制到缓冲区
    uint32_t frame_size = 0;
    
    UTIL_LOG_D("para %p", inUserData);

    if (c_player_is_work()) {
        frame_size = c_mmi_get_player_data(inBuffer->mAudioData, HAL_PLAYER_FRAME_SIZE);
        if (frame_size == 0) {
            frame_size = HAL_PLAYER_FRAME_SIZE;
            // UTIL_LOG_W("fill %d", frame_size);
            memset(inBuffer->mAudioData, 0, frame_size);
            if (c_mmi_audio_recv_all()) {
                UTIL_LOG_I("disable player when no data");
                c_player_stop();
            }
        } else {
            // UTIL_LOG_I("play %d", frame_size);
        }
        inBuffer->mAudioDataByteSize = frame_size;
        
#if ALIYUN_DUMP_AUDIO
        c_dump_audio_player(inBuffer->mAudioData, inBuffer->mAudioDataByteSize);
#endif
        // extern int32_t aec_ref_in(uint8_t *ref_frame, uint32_t size);
        // aec_ref_in(inBuffer->mAudioData, inBuffer->mAudioDataByteSize);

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

int32_t hal_player_init(void)
{
    OSStatus status;

#if PCM_STORAGE_ENABLE
    util_data_dump_init(0, "/Users/" USERNAME "/Desktop/player_0.pcm");
#endif

    // 初始化音频格式
    audioFormat.mSampleRate = PLAYER_SAMPLE_RATE;           // 采样率
    audioFormat.mFormatID = kAudioFormatLinearPCM;          // PCM 格式
    audioFormat.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
    audioFormat.mBitsPerChannel = PLAYER_BIT_SAMPLE;        // 每个样本 16 位
    audioFormat.mChannelsPerFrame = PLAYER_NUM_CHANNELS;    // 单声道
    audioFormat.mFramesPerPacket = 1;                       // 每个包包含一帧
    // 每帧字节数（2 字节/通道 × 1 通道）
    audioFormat.mBytesPerFrame = (audioFormat.mBitsPerChannel / 8) * audioFormat.mChannelsPerFrame;
    // 每包字节数
    audioFormat.mBytesPerPacket = audioFormat.mBytesPerFrame * audioFormat.mFramesPerPacket;
    audioFormat.mReserved = 0;

    // 创建音频队列
    status = AudioQueueNewOutput(&audioFormat, AudioQueueCallback, NULL, NULL, NULL, 0, &audioQueue);
    if (status != noErr) {
        UTIL_LOG_E("Failed to create audio queue: %d", (int)status);
        return UTIL_ERR_FAIL;
    }

    // printf("Playing audio... Press Enter to stop.\n");
    // getchar(); // 等待用户输入

    UTIL_LOG_I("done");

    return UTIL_SUCCESS;
}

int32_t hal_player_deinit(void)
{
    // 停止并清理
    AudioQueueStop(audioQueue, true);
    for (uint8_t i = 0; i < MAC_BUFFER_COUNT; i++) {
        AudioQueueFreeBuffer(audioQueue, buffers[i]);
    }
    AudioQueueDispose(audioQueue, true);

    return UTIL_SUCCESS;
}

int32_t hal_player_start(void)
{
    OSStatus status;

    // 分配并入队缓冲区
    for (uint8_t i = 0; i < MAC_BUFFER_COUNT; i++) {
        status = AudioQueueAllocateBuffer(audioQueue, HAL_PLAYER_FRAME_SIZE, &buffers[i]);
        if (status != noErr) {
            UTIL_LOG_E("无法分配音频队列缓冲区: %d", (int)status);
            return UTIL_ERR_NO_MEMORY;
        }
        buffers[i]->mAudioDataByteSize = (UInt32)HAL_PLAYER_FRAME_SIZE;         // 设置缓冲区大小
        memset(buffers[i]->mAudioData, 0, HAL_PLAYER_FRAME_SIZE);               // 填充初始数据
        AudioQueueEnqueueBuffer(audioQueue, buffers[i], 0, NULL);
        UTIL_LOG_D("buffers[%d] %p", i, buffers[i]);
    }

    // 启动音频队列
    status = AudioQueueStart(audioQueue, NULL);
    if (status != noErr) {
        UTIL_LOG_E("Failed to start audio queue: %d", (int)status);
        return UTIL_ERR_FAIL;
    } else {
        return UTIL_SUCCESS;
    }
}

int32_t hal_player_stop(void)
{
    OSStatus status;

    // 停止
    status = AudioQueueStop(audioQueue, true);
    if (status == noErr) {
        AudioQueueReset(audioQueue);
    } else {
        UTIL_LOG_E("AudioQueueStop failed: %d\n", (int)status);
    }

    return UTIL_SUCCESS;
}

uint8_t hal_player_is_work(void)
{
    uint32_t isRunning = 0;
    uint32_t propertySize = sizeof(isRunning);
    OSStatus status;

    status = AudioQueueGetProperty(audioQueue, kAudioQueueProperty_IsRunning, &isRunning, &propertySize);
    if (status != noErr) {
        UTIL_LOG_E("AudioQueueGetProperty failed: %d\n", (int)status);
        return UTIL_ERR_FAIL;
    }

    return isRunning;
}