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

#include "c_audio_queue.h"
#include "c_decoder_opus.h"
#include "hal_decoder_opus.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;
// extern uint8_t _log_level;

c_decoder_handle_opus_t *c_decoder_init_opus(void)
{
    c_decoder_handle_opus_t *handle = NULL;

    handle = util_malloc(sizeof(c_decoder_handle_opus_t));
    if (handle == NULL) {
        UTIL_LOG_E("malloc fail");
        return NULL;
    }

    memset(handle, 0, sizeof(c_decoder_handle_opus_t));
    return handle;
}

int32_t c_decoder_update_param_opus(c_decoder_info_t *decoder, c_decoder_process_info_t *process_info)
{
    (void)decoder;
    (void)process_info;
    return UTIL_SUCCESS;
}

uint32_t c_decoder_process_opus(c_decoder_info_t *decoder, c_decoder_process_info_t *process_info)
{
    c_decoder_handle_opus_t *handle;
    c_decoder_buffer_t *source_buffer;
    c_decoder_buffer_t *decode_buffer;
    uint32_t data_size;
    int32_t err;

    if (decoder == NULL || decoder->handle == NULL) {
        UTIL_LOG_E("decoder is null");
        // TODO
        // deinit decoder
        return 0;
    }
    handle = decoder->handle;
    source_buffer = process_info->source_buffer;
    decode_buffer = process_info->decode_buffer;

    if (handle->hal_handle == NULL) {
        handle->hal_handle = hal_decoder_init_opus(decoder);
        if (handle->hal_handle == NULL) {
            UTIL_LOG_E("init hal decoder err");
            // TODO
            // deinit decoder
            return 0;
        }
    }

    if (c_decoder_is_buffer_busy() == 0) {
        // UTIL_LOG_D("buffer free, read new data");
        c_decoder_buffer_lock();
        // 读取新数据
        source_buffer->data_size = process_info->data_func(source_buffer->buffer, source_buffer->buffer_size);
        // UTIL_LOG_D("read new data [%d]", source_buffer->data_size);

        if (source_buffer->data_size == 0) {
            // UTIL_LOG_D("no new data");
            c_decoder_buffer_unlock();
            // 流数据这里可能存在断流情况，不应该注销decoder
            return 0;
        } else {
            c_audio_queue_notify_source_load(decoder->queue_id, source_buffer->data_size);
        }
        UTIL_LOG_D("read size [%d]", source_buffer->data_size);
    }

    // 判断缓冲区是否足够
    if (c_decoder_writeable(1920) == 0) {    // TODO
        // UTIL_LOG_D("buffer is full");
        return 0;
    }
    c_audio_queue_notify_decode_in(decoder->queue_id, source_buffer->data_size);

// #if CONFIG_DUMP_ENABLED
//     if (dump_inited == 0) {
//         util_data_dump_init(0, "/Users/" USERNAME "/Desktop/player_0.mp3");
//     }
//     UTIL_LOG_W("save [%p+%d/%d]", source_buffer->buffer, source_buffer->offset, data_size);
//     util_data_dump_save(0, source_buffer->buffer + source_buffer->offset, data_size);
// #endif

    c_decoder_process_param_opus_t param = {
        .handle = handle,
        .data = source_buffer->buffer,
        .size = source_buffer->data_size,
        .buffer = decode_buffer->buffer,
        .buffer_size = decode_buffer->buffer_size,
        .decode_size = 0,
    };

    // 解码，获取解码数据长度
    err = hal_decoder_process_opus(&param);
    util_msleep(5);
    if (err || param.decode_size == 0) {
        UTIL_LOG_D("decode failed [%d][%d]", err, param.decode_size);
        c_decoder_buffer_unlock();
        return 0;
    }

// #if CONFIG_DUMP_ENABLED
//     if (dump_inited == 0) {
//         util_data_dump_init(1, "/Users/" USERNAME "/Desktop/player_1.pcm");
//         dump_inited = 1;
//     }
//     static uint32_t size = 0;
//     UTIL_LOG_W("save1 [%p/%d/%d]", decode_buffer->buffer, decode_size, size);
//     util_data_dump_save(1, decode_buffer->buffer, decode_size);
//     size += decode_size;
// #endif

    data_size = c_decoder_put_data(decode_buffer->buffer, param.decode_size);
    c_decoder_buffer_unlock();

    UTIL_LOG_D("decoder out [%d]", data_size);
    c_audio_queue_notify_decode_out(decoder->queue_id, data_size);

    return data_size;
}
