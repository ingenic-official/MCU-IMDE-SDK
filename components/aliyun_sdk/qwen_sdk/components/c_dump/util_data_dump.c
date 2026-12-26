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

#include "hal_util_fs.h"
#include "util_data_dump.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#define MAX_DUMP_FILE_COUNT     (5)

static FILE* _dump_file[MAX_DUMP_FILE_COUNT] = { 0 };

int32_t util_data_dump_init(uint8_t index, char *file)
{
    if (index >= MAX_DUMP_FILE_COUNT) {
        UTIL_LOG_E("index error");
        return UTIL_ERR_INVALID_PARAM;
    }

    if (_dump_file[index] == NULL) {
        UTIL_LOG_I("save to %s", file);
        _dump_file[index] = util_open(file, O_RDWR | O_CREAT | O_TRUNC);
        if (_dump_file[index]) {
            UTIL_LOG_D("create save file, %p", _dump_file[index]);
        } else {
            _dump_file[index] = NULL;
            UTIL_LOG_E("open save file fail");
            return UTIL_ERR_UNEXPECT;
        }
    }

    return UTIL_SUCCESS;
}

int32_t util_data_dump_close(uint8_t index)
{
    if (index >= MAX_DUMP_FILE_COUNT) {
        UTIL_LOG_E("index error");
        return -UTIL_ERR_INVALID_PARAM;
    }

    if (_dump_file[index] && _dump_file[index] != NULL) {
        UTIL_LOG_D("close save file");
        util_close(_dump_file[index]);
        _dump_file[index] = NULL;
    } else {
        UTIL_LOG_E("no save file, %d", index);
    }

    return UTIL_SUCCESS;
}

int32_t util_data_dump_save(uint8_t index, uint8_t *data, uint32_t size)
{
    // static uint32_t count = 0;
    if (index >= MAX_DUMP_FILE_COUNT) {
        UTIL_LOG_E("index error");
        return -UTIL_ERR_INVALID_PARAM;
    }

    if (_dump_file[index]) {
        util_write(_dump_file[index], data, size);
        util_sync(_dump_file[index]);
        // UTIL_LOG_D("save data %d, %d", index, size);
    } else {
        UTIL_LOG_E("no save file, %d", index);
        return UTIL_ERR_UNEXPECT;
    }

    // if (count > 32000 * 4) {
    //     util_data_dump_close(index);
    // } else {
    //     count += size;
    // }
    return UTIL_SUCCESS;
}

int32_t util_img_dump(uint8_t *data, uint32_t size)
{
    char file[256] = { 0 };
    static uint32_t index = 0;
    FILE* fd;

    snprintf(file, sizeof(file), "/Users/" USERNAME "/Desktop/tmp/img_%d.jpg", index++);
    fd = util_open(file, O_RDWR | O_CREAT | O_TRUNC);
    if (fd) {
        util_write(fd, data, size);
        util_close(fd);
        UTIL_LOG_D("done");
    }

    return UTIL_SUCCESS;
}
