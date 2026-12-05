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

#include <CoreAudio/CoreAudio.h>
#include <AudioToolbox/AudioToolbox.h>

#define AEC_ENABLE          0

#if AEC_ENABLE
#include "speex/speex_echo.h"
#include "speex/speex_preprocess.h"
#endif

#include "c_recorder.h"
#include "hal_recorder.h"
#if ALIYUN_DUMP_AUDIO
#include "c_dump_audio.h"
#endif
#include "c_mmi.h"

// static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;
extern uint8_t _log_level;

#define PCM_STORAGE_ENABLE  0

#define AUDIO_QUEUE_BUFFER_COUNT    (1)
#define AUDIO_AEC_DROP_COUNT        (9)

#if AEC_ENABLE
static SpeexEchoState *_echo_state;
static SpeexPreprocessState *_echo_preprocess;
static util_ringbuffer_t *_ref_rb = NULL;
static uint8_t _ref_frame[RECORDER_FRAME_SIZE];
static uint8_t _out_frame[RECORDER_FRAME_SIZE];
#endif

// 全局变量
static AudioStreamBasicDescription audioFormat;
static AudioQueueRef audioQueue;
static AudioQueueBufferRef buffers[AUDIO_QUEUE_BUFFER_COUNT];
static util_ringbuffer_t *_record_rb = NULL;
#if AEC_ENABLE
static uint8_t _aec_drop_count = 0;
#endif

// uint8_t input_frame[RECORDER_FRAME_SIZE];

#if AEC_ENABLE
int32_t aec_init(void)
{
    uint32_t sample_rate = RECORDER_SAMPLE_RATE;

    _ref_rb = util_ringbuffer_create(RECORDER_BUFFER_SIZE);
    UTIL_NULL_CHECK(_ref_rb, UTIL_ERR_NO_MEMORY);

    _echo_state = speex_echo_state_init(RECORDER_FRAME_SIZE / 2, 1024);
    if (!_echo_state) {
        UTIL_LOG_E("speex_echo_state_init failed!!");
        return UTIL_ERR_FAIL;
    }
    _echo_preprocess = speex_preprocess_state_init(RECORDER_FRAME_SIZE / 2, sample_rate);
    if (!_echo_preprocess) {
        UTIL_LOG_E("speex_preprocess_state_init failed!!");
        speex_echo_state_destroy(_echo_state);
        return UTIL_ERR_FAIL;
    }
    speex_echo_ctl(_echo_state, SPEEX_ECHO_SET_SAMPLING_RATE, &sample_rate);
    speex_preprocess_ctl(_echo_preprocess, SPEEX_PREPROCESS_SET_ECHO_STATE, _echo_state);
 
    UTIL_LOG_I("AEC inited!!!");
    return UTIL_SUCCESS;
}

int32_t aec_ref_in(uint8_t *ref_frame, uint32_t size)
{
    if (size == 2) {
        // UTIL_LOG_E("put ref size %d", size);
    } else {
        size = util_ringbuffer_put(_ref_rb, ref_frame, size);
    }

    // UTIL_LOG_D("set ref_frame %d", size);
    return UTIL_SUCCESS;
}

int32_t aec_run(uint8_t *in_frame, uint8_t *out_frame)
{
    uint32_t size;

    size = util_ringbuffer_get(_ref_rb, _ref_frame, RECORDER_FRAME_SIZE);

    if (size == 0) {
        UTIL_LOG_W("no ref data");
        memcpy(out_frame, in_frame, RECORDER_FRAME_SIZE);
        // memset(_ref_frame, 0, RECORDER_FRAME_SIZE);
        // aec_ref_in(_ref_frame, RECORDER_FRAME_SIZE);
        return UTIL_SUCCESS;
    } else if (size != RECORDER_FRAME_SIZE) {
        UTIL_LOG_E("aec frame must be %d", RECORDER_FRAME_SIZE);
        memcpy(out_frame, in_frame, RECORDER_FRAME_SIZE);
        return UTIL_ERR_UNEXPECT;
    } else if (_aec_drop_count < AUDIO_AEC_DROP_COUNT) {
        _aec_drop_count++;
        UTIL_LOG_I("drop %d", _aec_drop_count);
        memcpy(out_frame, in_frame, RECORDER_FRAME_SIZE);
        return UTIL_SUCCESS;
    }

    // UTIL_LOG_D("ref_rb remain[%d], r/w[%d/%d]", _ref_rb->remain_size, _ref_rb->offset_read, _ref_rb->offset_write);
    // UTIL_LOG_D("get _ref_frame %d", size);
    speex_echo_cancellation(_echo_state, (int16_t *)in_frame, (int16_t *)_ref_frame, (int16_t *)out_frame);
    speex_preprocess_run(_echo_preprocess, (int16_t *)out_frame);   
#if PCM_STORAGE_ENABLE
    util_data_dump_save(1, in_frame, RECORDER_FRAME_SIZE);
    util_data_dump_save(2, _ref_frame, RECORDER_FRAME_SIZE);
    util_data_dump_save(3, out_frame, RECORDER_FRAME_SIZE);
#endif

    return UTIL_SUCCESS;
}
#endif

void AudioInputCallback(void *inUserData, AudioQueueRef inAQ, AudioQueueBufferRef inBuffer, 
                            const AudioTimeStamp *inStartTime, UInt32 inNumPackets, 
                            const AudioStreamPacketDescription *inPacketDesc)
{
    uint32_t size;

    if (c_recorder_is_work()) {

        UTIL_LOG_D("para %p %p %d %p", inUserData, inStartTime, inNumPackets, inPacketDesc);

#if AEC_ENABLE
        uint8_t in_frame[RECORDER_FRAME_SIZE];
        memcpy(in_frame, inBuffer->mAudioData, inBuffer->mAudioDataByteSize);
        aec_run(in_frame, _out_frame);
        size = util_ringbuffer_put(_record_rb, _out_frame, inBuffer->mAudioDataByteSize);
#else
        // size = util_ringbuffer_put(_record_rb, inBuffer->mAudioData, inBuffer->mAudioDataByteSize);
        size = c_mmi_put_recorder_data(inBuffer->mAudioData, inBuffer->mAudioDataByteSize);
#if PCM_STORAGE_ENABLE
        util_data_dump_save(1, inBuffer->mAudioData, inBuffer->mAudioDataByteSize);
#endif
#endif
#if ALIYUN_DUMP_AUDIO
        c_dump_audio_record(inBuffer->mAudioData, inBuffer->mAudioDataByteSize);
#endif

        UTIL_LOG_D("put data %d", size);
    }

    // 重新将缓冲区放回队列
    AudioQueueEnqueueBuffer(inAQ, inBuffer, 0, NULL);
}

int32_t hal_recorder_init(void)
{
    OSStatus status;

#if PCM_STORAGE_ENABLE
    util_data_dump_init(1, "/Users/" USERNAME "/Desktop/test_1.pcm");
    // util_data_dump_init(2, "/Users/" USERNAME "/Desktop/test_2.pcm");
    // util_data_dump_init(3, "/Users/" USERNAME "/Desktop/test_3.pcm");
#endif
    _record_rb = util_ringbuffer_create(RECORDER_BUFFER_SIZE);
    UTIL_NULL_CHECK(_record_rb, UTIL_ERR_NO_MEMORY);
    UTIL_LOG_D("_record_rb %p", _record_rb);
    UTIL_LOG_D("&_record_rb %p", &_record_rb);

    // 初始化音频格式
    audioFormat.mSampleRate = RECORDER_SAMPLE_RATE;           // 采样率
    audioFormat.mFormatID = kAudioFormatLinearPCM;          // PCM 格式
    audioFormat.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
    audioFormat.mBitsPerChannel = RECORDER_BIT_SAMPLE;        // 每个样本 16 位
    audioFormat.mChannelsPerFrame = RECORDER_NUM_CHANNELS;    // 单声道
    audioFormat.mFramesPerPacket = 1;                       // 每个包包含一帧
    // 每帧字节数（2 字节/通道 × 1 通道）
    audioFormat.mBytesPerFrame = (audioFormat.mBitsPerChannel / 8) * audioFormat.mChannelsPerFrame;
    // 每包字节数
    audioFormat.mBytesPerPacket = audioFormat.mBytesPerFrame * audioFormat.mFramesPerPacket;
    audioFormat.mReserved = 0;

    // 创建音频队列
    status = AudioQueueNewInput(&audioFormat, AudioInputCallback, NULL, NULL, NULL, 0, &audioQueue);
    if (status != noErr) {
        UTIL_LOG_E("Failed to create audio queue: %d", (int)status);
        return UTIL_ERR_FAIL;
    }

    // 分配并入队缓冲区
    for (uint8_t i = 0; i < AUDIO_QUEUE_BUFFER_COUNT; i++) {
        status = AudioQueueAllocateBuffer(audioQueue, RECORDER_FRAME_SIZE, &buffers[i]);
        if (status != noErr) {
            UTIL_LOG_E("无法分配音频队列缓冲区: %d", (int)status);
            return UTIL_ERR_NO_MEMORY;
        }
        buffers[i]->mAudioDataByteSize = (UInt32)RECORDER_FRAME_SIZE;         // 设置缓冲区大小
        memset(buffers[i]->mAudioData, 0, RECORDER_FRAME_SIZE);               // 填充初始数据
        AudioQueueEnqueueBuffer(audioQueue, buffers[i], 0, NULL);
        UTIL_LOG_D("buffers[%d] %p", i, buffers[i]);
    }

#if AEC_ENABLE
    aec_init();
#endif

    return UTIL_SUCCESS;
}

int32_t hal_recorder_deinit(void)
{
    // 停止并清理
    AudioQueueStop(audioQueue, true);
    for (uint8_t i = 0; i < AUDIO_QUEUE_BUFFER_COUNT; i++) {
        AudioQueueFreeBuffer(audioQueue, buffers[i]);
    }
    AudioQueueDispose(audioQueue, true);
    util_ringbuffer_delete(_record_rb);
    _record_rb = NULL;

    UTIL_LOG_I("");
    return UTIL_SUCCESS;
}

// 读取成功返回读取的字节数，否则返回0
uint32_t hal_recorder_get_data(uint8_t *data, uint32_t size)
{
    uint32_t read_size;

    read_size = util_ringbuffer_get(_record_rb, data, size);
//     UTIL_LOG_D("get %d/%d", *size, _record_rb->size - _record_rb->remain_size);
// #if PCM_STORAGE_ENABLE
//     if (*size) {
//         util_data_dump_save(2, data, *size);
//     } else {
//         // UTIL_LOG_D("no data");
//     }
// #endif

    return read_size;
}

int32_t hal_recorder_start(void)
{
    OSStatus status;

    // 启动音频队列
    status = AudioQueueStart(audioQueue, NULL);
    if (status != noErr) {
        fprintf(stderr, "Failed to start audio queue: %d\n", (int)status);
        return UTIL_ERR_FAIL;
    } else {
        return UTIL_SUCCESS;
    }
}

int32_t hal_recorder_stop(void)
{
    // 暂停
    AudioQueuePause(audioQueue);

    return UTIL_SUCCESS;
}
