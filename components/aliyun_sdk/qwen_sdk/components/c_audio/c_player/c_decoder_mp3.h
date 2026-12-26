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

#ifndef __C_DECODER_MP3_H__
#define __C_DECODER_MP3_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "c_decoder.h"

#define C_DECODER_MP3_OUT_PRE_FRAME    (1152)

typedef struct _c_decoder_handle_mp3_t {
    uint16_t frame_simple;
    void *hal_handle;
} c_decoder_handle_mp3_t;

typedef struct _c_decoder_mp3_process_param_t {
    // handle
    c_decoder_handle_mp3_t *handle;
    // in
    uint8_t *data;
    uint32_t size;
    uint8_t channels;
    // out
    uint8_t *buffer;
    uint32_t buffer_size;
    uint32_t decode_size;
} c_decoder_process_param_mp3_t;

// 返回 hal_decoder_mp3_t*
c_decoder_handle_mp3_t *c_decoder_init_mp3(void);
int32_t c_decoder_deinit_mp3(c_decoder_info_t *decoder);

int32_t c_decoder_update_param_mp3(c_decoder_info_t *decoder, c_decoder_process_info_t *process_info);
uint32_t c_decoder_process_mp3(c_decoder_info_t *decoder, c_decoder_process_info_t *process_info);

#ifdef __cplusplus
}
#endif
#endif