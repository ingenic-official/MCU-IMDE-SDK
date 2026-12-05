/*
 * Copyright 2025 Alibaba Group Holding Ltd.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
#include <unistd.h>     
#include <fcntl.h>      
#include <sys/stat.h>   
#include <errno.h>  
#include "hal_util_storage.h"   

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#define SAVE_PATH "/tmp/device_data.bin"

int32_t util_storage_erase(void)
{
    int ret = unlink(SAVE_PATH);
    if (ret == -1) {
        if (errno == ENOENT) {
            // 文件不存在视为擦除成功
            return UTIL_SUCCESS;
        }
        UTIL_LOG_E("Erase failed: %s", strerror(errno));
        return UTIL_ERR_FAIL;
    }
    return UTIL_SUCCESS;
}

int32_t util_storage_storage(uint8_t *data, uint32_t size)
{
    UTIL_NULL_CHECK(data, UTIL_ERR_INVALID_PARAM);
    UTIL_NULL_CHECK(size, UTIL_ERR_INVALID_PARAM);

    int fd = open(SAVE_PATH, O_WRONLY | O_CREAT | O_TRUNC, S_IRUSR | S_IWUSR | S_IRGRP | S_IWGRP | S_IROTH | S_IWOTH);
    if (fd == -1) {
        UTIL_LOG_E("Open [%s] for write failed: %s", SAVE_PATH, strerror(errno));
        return UTIL_ERR_FAIL;
    }

    ssize_t written = write(fd, data, size);
    if (written != (ssize_t)size) {
        UTIL_LOG_E("Write incomplete (%zd/%u)", written, size);
        close(fd);
        return UTIL_ERR_UNEXPECT;
    }

    if (close(fd) != 0) {
        UTIL_LOG_E("File close failed: %s", strerror(errno));
        return UTIL_ERR_FAIL;
    }

    return UTIL_SUCCESS;
}

int32_t util_storage_load(uint8_t *data, uint32_t size)
{
    UTIL_NULL_CHECK(data, UTIL_ERR_INVALID_PARAM);
    UTIL_NULL_CHECK(size, UTIL_ERR_INVALID_PARAM);

    int fd = open(SAVE_PATH, O_RDONLY);
    if (fd == -1) {
        UTIL_LOG_E("Open [%s] for read failed: %s", SAVE_PATH, strerror(errno));
        return UTIL_ERR_FAIL;
    }

    ssize_t read_bytes = read(fd, data, size);
    if (read_bytes != (ssize_t)size) {
        UTIL_LOG_E("Read incomplete (%zd/%u)", read_bytes, size);
        close(fd);
        return UTIL_ERR_UNEXPECT;
    }

    if (close(fd) != 0) {
        UTIL_LOG_E("File close failed: %s", strerror(errno));
        return UTIL_ERR_FAIL;
    }

    return UTIL_SUCCESS;
}