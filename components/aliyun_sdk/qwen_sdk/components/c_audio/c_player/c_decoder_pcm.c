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

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;
// extern uint8_t _log_level;

void *c_decoder_init_pcm(void)
{
    static uint8_t hal_decoder_pcm = 0xFF;

    return &hal_decoder_pcm;
}

uint32_t c_decoder_process_pcm(c_decoder_info_t *decoder, c_decoder_process_info_t *process_info)
{
    (void)decoder;
    c_decoder_buffer_t *decode_buffer;
    uint32_t data_size;

    decode_buffer = process_info->decode_buffer;

    if (decode_buffer->data_size == 0) {
        // 读取新数据，PCM无需解码，数据直接放至decode_buffer
        decode_buffer->data_size = process_info->data_func(decode_buffer->buffer, decode_buffer->buffer_size);
        if (decode_buffer->data_size == 0) {
            // UTIL_LOG_D("no data");
            return 0;
        }
        c_audio_queue_notify_source_load(decoder->queue_id, decode_buffer->data_size);
    }

    // 判断缓冲区是否足够
    if (c_decoder_writeable(decode_buffer->data_size) == 0) {
        // UTIL_LOG_D("buffer is full");
        return 0;
    }

    c_audio_queue_notify_decode_in(decoder->queue_id, decode_buffer->data_size);
    data_size = c_decoder_put_data(decode_buffer->buffer, decode_buffer->data_size);
    c_audio_queue_notify_decode_out(decoder->queue_id, data_size);
    decode_buffer->data_size -= data_size;

    UTIL_LOG_D("decoder out [%d], remain [%d]", data_size, decode_buffer->data_size);
    return data_size;
}
