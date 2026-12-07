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
#include "c_decoder_mp3.h"
#include "hal_decoder_mp3.h"

// static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;
extern uint8_t _log_level;

#define CONFIG_DUMP_ENABLED     0

#define MP3_DECODER_DESC_COUNT    (1)

#define HAL_DECODER_MP3_SOURCE_BUFFER_SIZE  (4 * 1024)
#define HAL_DECODER_MP3_DECODE_BUFFER_SIZE  (4 * 1024)

#define MP3_VERSION_MPEG1       (3)
#define MP3_VERSION_MPEG2       (2)
#define MP3_VERSION_MPEG2_5     (0)

typedef struct _mp3_header_t {
    uint8_t sync_1;
    uint8_t crc         : 1;
    uint8_t layer       : 2;
    uint8_t version     : 2;
    uint8_t sync_2      : 3;

    uint8_t private     : 1;
    uint8_t padding     : 1;
    uint8_t sr_idx      : 2;
    uint8_t bitrate_idx : 4;

    uint8_t reserve     : 6;
    uint8_t channel     : 2;
} mp3_header_t;

static const uint16_t g_mp3_bit_rates[2][16] = {
    {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0},  // MPEG-1
    {0,  8, 16, 24, 32, 40, 48, 56,  64,  80,  96, 112, 128, 144, 160, 0},  // MPEG-2 & 2.5
};
static const uint16_t g_mp3_sample_rates[3][4] = {
    {44100, 48000, 32000, 0},   // MPEG-1
    {22050, 24000, 16000, 0},   // MPEG-2
    {12000, 11025, 8000, 0}     // MPEG-2.5
};

#if CONFIG_DUMP_ENABLED
static uint8_t dump_inited = 0;
#endif

static uint16_t _get_mp3_sample_rate(uint8_t version, uint8_t sr_idx)
{
    uint8_t ver_idx;

    if (version == MP3_VERSION_MPEG1) {
        ver_idx = 0;
    } else if (version == 2) {
        ver_idx = 1;
    } else {
        ver_idx = 2;
    }
    return g_mp3_sample_rates[ver_idx][sr_idx];
}

// 仅支持（MPEG-1 Layer 3）
static uint8_t _mp3_header_check(mp3_header_t *header)
{
    // UTIL_LOG_I("header %p", header);
    // uint8_t *data = (uint8_t *)header;
    // UTIL_LOG_D("header [1][%02x/%02x] [%04x/%d/%d/%d]", data[0], data[1], header->sync_2, header->version, header->layer, header->crc);
    // UTIL_LOG_D("header [2][%02x] [%d/%d/%d/%d]", data[2], header->bitrate_idx, header->sr_idx, header->padding, header->private);
    // UTIL_LOG_D("header [3][%02x] [%d/%02x]", data[3], header->channel, header->reserve);

    if (header->sync_1 != 0xFF || header->sync_2 != 0x07) {
        UTIL_LOG_W("sync err [%02x/%02x]", header->sync_1, header->sync_2);
        return 0;
    }
    if (header->version == 1 || header->layer != 1) {
        UTIL_LOG_E("unsupport format [%02d/%02d]", header->version, header->layer);
        return 0;
    }
    if (header->bitrate_idx == 0 || header->bitrate_idx == 15 || header->sr_idx == 3) {
        UTIL_LOG_E("unsupport [%d/%d]", header->bitrate_idx, header->sr_idx);
        return 0;
    }
    return 1;
}

// 获取 MP3 帧大小
static uint32_t _mp3_get_frame_size(mp3_header_t *header)
{
    uint8_t ver_idx ;
    uint16_t frame_bytes;
    uint16_t bit_rate;
    uint16_t sample_rate;

    ver_idx = (header->version == MP3_VERSION_MPEG1) ? 0 : 1;
    bit_rate = g_mp3_bit_rates[ver_idx][header->bitrate_idx];
    sample_rate = _get_mp3_sample_rate(header->version, header->sr_idx);
    frame_bytes = ((header->version == MP3_VERSION_MPEG1) ? 144 : 72) * bit_rate * 1000 / sample_rate;
    UTIL_LOG_D("frame info [%d/%d/%d]", bit_rate, sample_rate, frame_bytes);
    if (header->padding) frame_bytes += 1;

    return frame_bytes;
}

// 返回读取数据后buffer中实际有效数据长度
static inline uint32_t _mp3_get_new_data(c_decoder_info_t *decoder, c_decoder_process_info_t *process_info)
{
    c_decoder_buffer_t *buffer;
    uint32_t data_size;

    buffer = process_info->source_buffer;
    if (buffer->offset == 0 && buffer->data_size == buffer->buffer_size) {
        UTIL_LOG_D("buffer is full");
        return buffer->data_size;
    }

    if (buffer->offset) {
        memmove(buffer->buffer, buffer->buffer + buffer->offset, buffer->data_size - buffer->offset);
        buffer->data_size = buffer->data_size - buffer->offset;
        buffer->offset = 0;
    } else {
        buffer->data_size = 0;
    }

    data_size = process_info->data_func(buffer->buffer + buffer->data_size, buffer->buffer_size - buffer->data_size);
    // UTIL_LOG_D("read new data [%d]", data_size);
    if (data_size) c_audio_queue_notify_source_load(decoder->queue_id, data_size);
    buffer->data_size += data_size;

    return buffer->data_size;
}

static int32_t _mp3_get_frame_offset(uint8_t *data, uint32_t data_size, uint32_t *offset)
{
    uint32_t i = 0;

    while (i < data_size) {
        if (data[i] == 0xFF) {
            if (i + 1 < data_size) {
                if ((data[i + 1] & 0xE0) == 0xE0) {
                    *offset = i;
                    return UTIL_SUCCESS;
                } else {
                    i++;
                    continue;
                }
            } else {
                *offset = i;
                return UTIL_SUCCESS;
            }
        }
        i++;
    }
    *offset = 0;
    return UTIL_ERR_NOT_FOUND;
}

c_decoder_handle_mp3_t *c_decoder_init_mp3(void)
{
    c_decoder_handle_mp3_t *handle = NULL;

    handle = util_malloc(sizeof(c_decoder_handle_mp3_t));
    if (handle == NULL) {
        UTIL_LOG_E("malloc fail");
        return NULL;
    }

    memset(handle, 0, sizeof(c_decoder_handle_mp3_t));
    return handle;
}

int32_t c_decoder_deinit_mp3(c_decoder_info_t *decoder)
{
    if (decoder == NULL) {
        UTIL_LOG_E("decoder is null");
        return UTIL_ERR_INVALID_PARAM;
    }
    
    if (decoder->handle == NULL) {
        UTIL_LOG_E("handle is null");
        return UTIL_SUCCESS;
    }

    hal_decoder_deinit_mp3(decoder->handle);
    util_free(decoder);

    return UTIL_SUCCESS;
}

int32_t c_decoder_update_param_mp3(c_decoder_info_t *decoder, c_decoder_process_info_t *process_info)
{
    c_decoder_handle_mp3_t *handle;
    c_decoder_buffer_t *buffer;
    mp3_header_t *header;
    int32_t err;

    handle = decoder->handle;
    buffer = process_info->source_buffer;
    buffer->offset = 0;
    buffer->data_size = _mp3_get_new_data(decoder, process_info);

    UTIL_LOG_D("get data [%d]", buffer->data_size);
    if (buffer->data_size == 0) {
        // 读取数据失败，需要再次检测参数
        util_msleep(20);
        UTIL_LOG_E("no data");
        return UTIL_ERR_FAIL;
    }

    err = _mp3_get_frame_offset(buffer->buffer, buffer->data_size, &buffer->offset);
    if (err) {
        // 没有获取有效mp3数据
        UTIL_LOG_E("no mp3 frame");
        c_audio_queue_notify_decode_in(decoder->queue_id, buffer->data_size);
        return UTIL_ERR_FAIL;
    }

    c_audio_queue_notify_decode_in(decoder->queue_id, buffer->offset);
    if (buffer->offset + sizeof(mp3_header_t) > buffer->data_size) {
        UTIL_LOG_I("need more data");
        return UTIL_ERR_FAIL;
    }

    header = (mp3_header_t*)(buffer->buffer + buffer->offset);
    // update format
    uint8_t ver_idx = (header->version == MP3_VERSION_MPEG1) ? 0 : 1;
    uint16_t bit_rate = g_mp3_bit_rates[ver_idx][header->bitrate_idx];
    decoder->format.sample_rate = _get_mp3_sample_rate(header->version, header->sr_idx);
    decoder->format.channels = (header->channel == 3) ? 1 : 2;
    handle->frame_simple = (header->version == MP3_VERSION_MPEG1) ? 1152 : 576;
    // {
    //     uint8_t *ptr = (uint8_t*)header;
    //     UTIL_LOG_D("mp3 header [%s]", hex_str(ptr, sizeof(mp3_header_t)));
    //     UTIL_LOG_D("ver_idx [%d]", ver_idx);
    //     UTIL_LOG_D("bitrate_idx [%d]", header->bitrate_idx);
    //     UTIL_LOG_D("bit_rate [%d]", bit_rate);
    // }
    UTIL_LOG_I("format [br/sr/ch][%d/%d/%d] [%d]", bit_rate, decoder->format.sample_rate, decoder->format.channels, handle->frame_simple);

    return UTIL_SUCCESS;
}

uint32_t c_decoder_process_mp3(c_decoder_info_t *decoder, c_decoder_process_info_t *process_info)
{
    c_decoder_handle_mp3_t *handle;
    c_decoder_buffer_t *source_buffer;
    c_decoder_buffer_t *decode_buffer;
    uint32_t offset;
    uint32_t data_size;
    mp3_header_t *header;
    int32_t err;

    if (decoder == NULL || decoder->handle == NULL) {
        UTIL_LOG_E("decoder is null");
        c_decoder_deinit_mp3(decoder);
        return 0;
    }
    handle = decoder->handle;
    source_buffer = process_info->source_buffer;
    decode_buffer = process_info->decode_buffer;

    if (handle->hal_handle == NULL) {
        handle->hal_handle = hal_decoder_init_mp3(decoder);
        if (handle->hal_handle == NULL) {
            UTIL_LOG_E("init hal decoder err");
            c_decoder_deinit_mp3(decoder);
            return 0;
        }
    }

    if (c_decoder_is_buffer_busy() == 0) {
        // UTIL_LOG_D("buffer free, read new data");
        c_decoder_buffer_lock();
        // 读取新数据
        source_buffer->data_size = _mp3_get_new_data(decoder, process_info);
        if (source_buffer->data_size == 0) {
            // UTIL_LOG_D("no new data");
            c_decoder_buffer_unlock();
            // 流数据这里可能存在断流情况，不应该注销decoder
            return 0;
        }
        UTIL_LOG_D("read size [%d]", source_buffer->data_size);
    }

    // 判断缓冲区是否足够
    if (c_decoder_writeable(handle->frame_simple / decoder->format.channels * decoder->format.bit_width / 8) == 0) {
        // UTIL_LOG_D("buffer is full");
        return 0;
    }

    UTIL_LOG_D("source_buffer [%p/%d][%d]", source_buffer->buffer, source_buffer->data_size, source_buffer->offset);
    // 此时source_buffer有数据，将数据放入desc，调用解码器
    err = _mp3_get_frame_offset(source_buffer->buffer + source_buffer->offset, source_buffer->data_size - source_buffer->offset, &offset);
    if (err) {
        // 没有获取有效mp3数据
        UTIL_LOG_W("no mp3 frame");
        c_audio_queue_notify_decode_in(decoder->queue_id, source_buffer->data_size - source_buffer->offset);
        source_buffer->offset = source_buffer->data_size;
        c_decoder_buffer_unlock();
        return 0;
    }
    UTIL_LOG_D("get offset [%d][%d]", offset, err);
    if (offset) c_audio_queue_notify_decode_in(decoder->queue_id, offset);
    source_buffer->offset += offset;

    if (source_buffer->offset + sizeof(mp3_header_t) > source_buffer->data_size) {
        UTIL_LOG_I("need more data");
        c_decoder_buffer_unlock();
        return 0;
    }

    header = (mp3_header_t*)(source_buffer->buffer + source_buffer->offset);
    data_size = _mp3_get_frame_size(header);
    if (source_buffer->offset + data_size > source_buffer->data_size) {
        UTIL_LOG_I(">need more data");
        c_decoder_buffer_unlock();
        return 0;
    }

    UTIL_LOG_D("get frame_size [%d]", data_size);
    c_audio_queue_notify_decode_in(decoder->queue_id, data_size);
    if (_mp3_header_check(header) == 0) {
        source_buffer->offset += data_size;
        UTIL_LOG_E("unsupport data, drop [%d/%d]", data_size, source_buffer->offset);
        c_decoder_buffer_unlock();
        return 0;
    }

#if CONFIG_DUMP_ENABLED
    if (dump_inited == 0) {
        util_data_dump_init(0, "/Users/" USERNAME "/Desktop/player_0.mp3");
    }
    UTIL_LOG_W("save [%p+%d/%d]", source_buffer->buffer, source_buffer->offset, data_size);
    util_data_dump_save(0, source_buffer->buffer + source_buffer->offset, data_size);
#endif

    c_decoder_process_param_mp3_t param = {
        .handle = handle,
        .data = source_buffer->buffer + source_buffer->offset,
        .size = data_size,
        .channels = decoder->format.channels,
        .buffer = decode_buffer->buffer,
        .buffer_size = decode_buffer->buffer_size,
        .decode_size = 0,
    };

    // 解码，获取解码数据长度
    err = hal_decoder_process_mp3(&param);
    if (err || param.decode_size == 0) {
        UTIL_LOG_D("decode failed [%d][%d]", err, param.decode_size);
        c_decoder_buffer_unlock();
        return 0;
    }

#if CONFIG_DUMP_ENABLED
    if (dump_inited == 0) {
        util_data_dump_init(1, "/Users/" USERNAME "/Desktop/player_1.pcm");
        dump_inited = 1;
    }
    static uint32_t size = 0;
    UTIL_LOG_W("save1 [%p/%d/%d]", decode_buffer->buffer, param.decode_size, size);
    util_data_dump_save(1, decode_buffer->buffer, param.decode_size);
    size += param.decode_size;
#endif

    source_buffer->offset += data_size;
    data_size = c_decoder_put_data(decode_buffer->buffer, param.decode_size);

    if (source_buffer->offset == source_buffer->data_size) {
        source_buffer->offset = 0;
        source_buffer->data_size = 0;
        c_decoder_buffer_unlock();
    }

    UTIL_LOG_D("decoder out [%d]", data_size);
    c_audio_queue_notify_decode_out(decoder->queue_id, data_size);

    return data_size;
}
