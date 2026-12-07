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


#include "c_dump_audio.h"

#if ALIYUN_DUMP_AUDIO
#include <assert.h>

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#define AUDIO_DATA_FRAME    (640)
#define DUMP_BUFFER_SIZE    (AUDIO_DATA_FRAME * 10)

// #define DUMP_FILE_NAME      "/Users/" USERNAME "/Desktop/audio.pcm"
#define DUMP_FILE_NAME      "/sdcard/audio.pcm"

#define DUMP_TASK_PRIORITY     (C_UTIL_TASK_PRIO_BASE)
#define DUMP_STACK_SIZE        (4 * 1024)

typedef struct _dump_audio_info_t {
    util_ringbuffer_t *rb_record;
    util_ringbuffer_t *rb_player;
    int64_t next_time;
    FILE* fd;
    util_task_t *task;
} dump_audio_info_t;

static dump_audio_info_t _dump_info = { 0 };

static void _dump_task_entry(void *param)
{
    while (1) {
        uint8_t store_flag = 0;

        if (_dump_info.next_time == 0) {
            _dump_info.next_time = util_now_ms() + 20;
            store_flag = 1;
        } else {
            if (util_now_ms() > _dump_info.next_time) {
                _dump_info.next_time += 20;
                store_flag = 1;
            }
        }

        if (store_flag) {
            uint8_t data[AUDIO_DATA_FRAME * 2];
            uint8_t *offset;
            uint8_t unit_size = sizeof(int16_t);
            uint8_t size;

            offset = data;
            for (uint32_t i = 0; i < AUDIO_DATA_FRAME / 2; i++) {
                size = util_ringbuffer_get(_dump_info.rb_record, offset, unit_size);
                if (size != unit_size) {
                    if (size > unit_size) {
                        UTIL_LOG_E("rb_record get fail, size: %d", size);
                        assert(0);
                    }
                    // UTIL_LOG_D("write record zero data");
                    memset(offset, 0, unit_size);
                }
                offset += unit_size;

                size = util_ringbuffer_get(_dump_info.rb_player, offset, 2);
                if (size != unit_size) {
                    if (size > unit_size) {
                        UTIL_LOG_E("rb_player get fail, size: %d", size);
                        assert(0);
                    }
                    // UTIL_LOG_D("write player zero data");
                    memset(offset, 0, unit_size);
                }
                offset += unit_size;
            }

            // UTIL_LOG_D("write %d bytes", offset - data);
            util_write(_dump_info.fd, data, sizeof(data));
            util_sync(_dump_info.fd);
        }

        util_msleep(5);
    }
}

int32_t c_dump_audio_init(void)
{
    _dump_info.rb_record = util_ringbuffer_create(DUMP_BUFFER_SIZE);
    if (_dump_info.rb_record == NULL) {
        UTIL_LOG_E("create rb_record fail");
        c_dump_audio_deinit();
        return UTIL_ERR_UNEXPECT;
    }

    _dump_info.rb_player = util_ringbuffer_create(DUMP_BUFFER_SIZE);
    if (_dump_info.rb_player == NULL) {
        UTIL_LOG_E("create rb_player fail");
        c_dump_audio_deinit();
        return UTIL_ERR_UNEXPECT;
    }

    _dump_info.fd = util_open(DUMP_FILE_NAME, O_RDWR | O_CREAT | O_TRUNC);
    if (_dump_info.fd == NULL) {
        UTIL_LOG_E("open save file fail");
        c_dump_audio_deinit();
        return UTIL_ERR_UNEXPECT;
    }

    _dump_info.task = util_task_create("dump_audio", DUMP_TASK_PRIORITY, DUMP_STACK_SIZE, _dump_task_entry, NULL);

    return UTIL_SUCCESS;
}

int32_t c_dump_audio_deinit(void)
{
    if (_dump_info.rb_record) {
        util_ringbuffer_delete(_dump_info.rb_record);
    }

    if (_dump_info.rb_player) {
        util_ringbuffer_delete(_dump_info.rb_player);
    }

    if (_dump_info.fd) {
        util_sync(_dump_info.fd);
        util_close(_dump_info.fd);
    }

    if (_dump_info.task) {
        util_task_delete(_dump_info.task);
        _dump_info.task = NULL;
    }

    memset(&_dump_info, 0, sizeof(_dump_info));

    return UTIL_SUCCESS;
}

int32_t c_dump_audio_record(uint8_t *data, uint32_t size)
{
    util_ringbuffer_put(_dump_info.rb_record, data, size);
    if (size < AUDIO_DATA_FRAME) {
        uint8_t *tmp_data;

        tmp_data = util_malloc(AUDIO_DATA_FRAME - size);
        if (tmp_data) {
            UTIL_LOG_D("fill record %d", AUDIO_DATA_FRAME - size);
            memset(tmp_data, 0, AUDIO_DATA_FRAME - size);
            util_ringbuffer_put(_dump_info.rb_record, tmp_data, AUDIO_DATA_FRAME - size);
            util_free(tmp_data);
        }
    }

    return UTIL_SUCCESS;
}

int32_t c_dump_audio_player(uint8_t *data, uint32_t size)
{
    util_ringbuffer_put(_dump_info.rb_player, data, size);
    if (size < AUDIO_DATA_FRAME) {
        uint8_t *tmp_data;

        tmp_data = util_malloc(AUDIO_DATA_FRAME - size);
        if (tmp_data) {
            UTIL_LOG_D("fill player %d", AUDIO_DATA_FRAME - size);
            memset(tmp_data, 0, AUDIO_DATA_FRAME - size);
            util_ringbuffer_put(_dump_info.rb_player, tmp_data, AUDIO_DATA_FRAME - size);
            util_free(tmp_data);
        }
    }

    return UTIL_SUCCESS;
}
#endif