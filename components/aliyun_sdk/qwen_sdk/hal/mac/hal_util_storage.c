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

#include "hal_util_storage.h"

#include <stdlib.h>
#include <libgen.h>
#include <errno.h>

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#define SAVE_PATH "/tmp/device_data.bin"

static char *_get_storage_path(void)
{ 
    static char *path = NULL;
    uint32_t size = 200;

    if (path) {
        UTIL_LOG_D("path [%s]", path);
        return path;
    }

    path = malloc(size);
    if (path == NULL) {
        UTIL_LOG_E("malloc error");
        return NULL;
    }

    if (_NSGetExecutablePath(path, &size) != 0) {
        UTIL_LOG_E("get executable path failed");
        return NULL;
    }

    char *real = realpath(path, NULL);
    if (!real) return NULL;

    snprintf(path, size, "%s/device_data.bin", dirname(real));
    UTIL_LOG_D("get path [%s]", path);
    return path;
}

int32_t util_storage_erase(void)
{
    int32_t err;

    err = remove(_get_storage_path());
    if (err) {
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

    FILE *fp = fopen(_get_storage_path(), "wb");
    if (fp == NULL) {
        UTIL_LOG_E("Open [%s] for write failed: %s", _get_storage_path(), strerror(errno));
        return UTIL_ERR_FAIL;
    }

    size_t written = fwrite(data, 1, size, fp);
    if (written != size) {
        UTIL_LOG_E("Write incomplete (" PRI_SIZET "/%u)", written, size);
        fclose(fp);
        return UTIL_ERR_UNEXPECT;
    }

    if (fclose(fp) != 0) {
        UTIL_LOG_E("File close failed: %s", strerror(errno));
        return UTIL_ERR_FAIL;
    }

    return UTIL_SUCCESS;
}

int32_t util_storage_load(uint8_t *data, uint32_t size)
{
    UTIL_NULL_CHECK(data, UTIL_ERR_INVALID_PARAM);
    UTIL_NULL_CHECK(size, UTIL_ERR_INVALID_PARAM);

    FILE *fp = fopen(_get_storage_path(), "rb");
    if (fp == NULL) {
        UTIL_LOG_E("Open [%s] for read failed: %s", _get_storage_path(), strerror(errno));
        return UTIL_ERR_FAIL;
    }

    size_t read = fread(data, 1, size, fp);
    if (read != size && !feof(fp)) {
        UTIL_LOG_E("Read incomplete (" PRI_SIZET "/%u)", read, size);
        fclose(fp);
        return UTIL_ERR_UNEXPECT;
    }

    if (fclose(fp) != 0) {
        UTIL_LOG_E("File close failed: %s", strerror(errno));
        return UTIL_ERR_FAIL;
    }

    return UTIL_SUCCESS;
}
