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
#include "c_decoder_mp3.h"
#include "hal_decoder_mp3.h"

// static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;
extern uint8_t _log_level;

#define MP3_DECODER_DESC_COUNT    (1)

typedef struct _mp3_conv_pram_t {
    AudioStreamPacketDescription *packetDescs;
    uint8_t *buffer;
    uint32_t buffer_size;
} mp3_conv_pram_t;

static AudioConverterRef _audioConverter = NULL;
static AudioStreamPacketDescription _packetDescs[MP3_DECODER_DESC_COUNT];

void *hal_decoder_init_mp3(c_decoder_info_t *decoder)
{
    c_decoder_handle_mp3_t *handle = decoder->handle;
    AudioStreamBasicDescription inputFormat = { 0 };
    AudioStreamBasicDescription outputFormat = { 0 };

    if (decoder == NULL) {
        UTIL_LOG_E("decoder is null");
        return NULL;
    }

    handle = decoder->handle;
    hal_decoder_deinit_mp3(handle);

    UTIL_LOG_D("conv pram [%d/%d/%d]", decoder->format.sample_rate, decoder->format.bit_width, decoder->format.channels);
    inputFormat.mSampleRate = decoder->format.sample_rate;              // 必须设置！从 MP3 文件头解析得到
    inputFormat.mFormatID = kAudioFormatMPEGLayer3;                     // 输入格式：MP3
    inputFormat.mFramesPerPacket = handle->frame_simple;
    inputFormat.mChannelsPerFrame = decoder->format.channels;           // 必须设置！1=单声道，2=立体声

    outputFormat.mSampleRate = decoder->format.sample_rate;
    outputFormat.mFormatID = kAudioFormatLinearPCM;
    outputFormat.mFormatFlags = kLinearPCMFormatFlagIsSignedInteger | kLinearPCMFormatFlagIsPacked | kLinearPCMFormatFlagIsAlignedHigh;
    outputFormat.mBitsPerChannel = decoder->format.bit_width;
    outputFormat.mChannelsPerFrame = decoder->format.channels;
    outputFormat.mFramesPerPacket = 1;
    // 每帧字节数（2 字节/通道 × 1 通道）
    outputFormat.mBytesPerFrame = (outputFormat.mBitsPerChannel / 8) * outputFormat.mChannelsPerFrame;
    // 每包字节数
    outputFormat.mBytesPerPacket = outputFormat.mBytesPerFrame * outputFormat.mFramesPerPacket;
    outputFormat.mReserved = 0;

    // 创建 AudioConverter
    OSStatus status = AudioConverterNew(&inputFormat, &outputFormat, &_audioConverter);
    if (status != noErr) {
        UTIL_LOG_D("创建 AudioConverter 失败: %d", (int32_t)status);
        _audioConverter = NULL;
        return NULL;
    }

    return _audioConverter;
}

int32_t hal_decoder_deinit_mp3(c_decoder_handle_mp3_t *handle)
{
    if (handle) {
        // handle->hal_handle is _audioConverter
        if (_audioConverter) {
            AudioConverterDispose(_audioConverter);
            _audioConverter = NULL;
        }
        handle->hal_handle = NULL;
    }
    return UTIL_SUCCESS;
}

static OSStatus ConverterInputProc(AudioConverterRef inAudioConverter, UInt32 *ioNumberDataPackets,
            AudioBufferList *ioData, AudioStreamPacketDescription **outPacketDescs, void *inUserData)
{
    (void)inAudioConverter;
    (void)outPacketDescs;
    mp3_conv_pram_t *param = inUserData;

    ioData->mBuffers[0].mData = param->buffer;
    ioData->mBuffers[0].mDataByteSize = param->buffer_size;
    *ioNumberDataPackets = 1;

    if (outPacketDescs) {
        *outPacketDescs = param->packetDescs;
    }

    // UTIL_LOG_D("offset/packet/size [%d/%d/%d]", param->packetDescs[0].mStartOffset, param->packetDescs[0].mVariableFramesInPacket, param->packetDescs[0].mDataByteSize);
    // UTIL_LOG_D("source [%s]", hex_str(ioData->mBuffers[0].mData, ioData->mBuffers[0].mDataByteSize));
    // UTIL_LOG_D("[CONV] [ptr/size/packets] [%p/%zu/%u]", ioData->mBuffers[0].mData, ioData->mBuffers[0].mDataByteSize, *ioNumberDataPackets);
    return noErr;
}

int32_t hal_decoder_process_mp3(c_decoder_process_param_mp3_t *param)
{
    c_decoder_handle_mp3_t *handle = param->handle;
    AudioBufferList bufferList = {0};
    mp3_conv_pram_t conv_param;
    OSStatus result;
    uint32_t packets;

    // 解码
    _packetDescs[0].mStartOffset = 0;
    _packetDescs[0].mVariableFramesInPacket = 0;
    _packetDescs[0].mDataByteSize = param->size;

    bufferList.mNumberBuffers = 1;
    // UTIL_LOG_D("decode_buffer [%p/%d]", buffer, buffer_size);
    bufferList.mBuffers[0].mData = param->buffer;
    bufferList.mBuffers[0].mDataByteSize = param->buffer_size;
    bufferList.mBuffers[0].mNumberChannels = param->channels;

    conv_param.packetDescs = _packetDescs;
    conv_param.buffer = param->data;
    conv_param.buffer_size = 65200;

    // 判断每包mp3数据大小
    packets = handle->frame_simple / param->channels;
    UTIL_LOG_D("packets [%d]", packets);
    UTIL_LOG_D("source [%s]", hex_str(param->data, 4));

    result = AudioConverterFillComplexBuffer(_audioConverter, ConverterInputProc, &conv_param, &packets, &bufferList, NULL);

    if (result == noErr) {
        param->decode_size = bufferList.mBuffers[0].mDataByteSize;
        UTIL_LOG_D("decoder out [%d]", param->decode_size);
    } else if (result != kAudioFileEndOfFileError) {
        UTIL_LOG_D("decode failed [%d]", (int32_t)result);
        param->decode_size = 0;
        return UTIL_ERR_UNEXPECT;
    } else {
        UTIL_LOG_W("kAudioFileEndOfFileError");
        param->decode_size = 0;
    }

    return UTIL_SUCCESS;
}
