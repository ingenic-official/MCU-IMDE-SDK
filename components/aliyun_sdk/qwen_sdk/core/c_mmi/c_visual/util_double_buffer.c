/*
 * Copyright C 2024 Alibaba Group Holding Ltd.

 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at

 *     http://www.apache.org/licenses/LICENSE-2.0

 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "c_utils.h"
#include "util_double_buffer.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#define UTIL_DOUBLE_BUFFER_MUTEX_TIME_MS (100)

int32_t util_double_buffer_init(util_double_buffer_t *buffer, uint32_t buffer_size)
{
    if (buffer == NULL) {
        UTIL_LOG_E("buffer is NULL");
        return UTIL_ERR_INVALID_PARAM;
    }

    buffer->mutex = util_mutex_create();
    if (buffer->mutex == NULL) {
        UTIL_LOG_E("util_mutex_create failed");
        return UTIL_ERR_FAIL;
    }

    buffer->buffer_size = buffer_size;
    buffer->buffer[0] = util_malloc(buffer_size);
    buffer->buffer[1] = util_malloc(buffer_size);
    if (buffer->buffer[0] == NULL || buffer->buffer[1] == NULL) {
        UTIL_LOG_E("util_malloc failed");
        util_double_buffer_deinit(buffer);
        return UTIL_ERR_FAIL;
    }

    buffer->buffer_front = buffer->buffer[0];
    buffer->buffer_back = buffer->buffer[1];
    buffer->front_size = 0;
    buffer->back_used = 0;
    UTIL_LOG_D("buffer [%p/%p]", buffer->buffer_front, buffer->buffer_back);

    return UTIL_SUCCESS;
}

int32_t util_double_buffer_deinit(util_double_buffer_t *buffer)
{
    if (buffer->mutex) util_mutex_delete(buffer->mutex);
    if (buffer->buffer[0]) util_free(buffer->buffer[0]);
    if (buffer->buffer[1]) util_free(buffer->buffer[1]);
    memset(buffer, 0, sizeof(util_double_buffer_t));

    return UTIL_SUCCESS;
}

int32_t util_double_buffer_write(util_double_buffer_t *buffer, uint8_t *p_data, uint32_t *size)
{
    uint32_t write_size;

    if (buffer->buffer_back == NULL) {
        UTIL_LOG_E("buffer_back is NULL");
        *size = 0;
        return UTIL_ERR_FAIL;
    }

    write_size = min(*size, buffer->buffer_size - buffer->back_used);
    memcpy(buffer->buffer_back + buffer->back_used, p_data, write_size);
    UTIL_LOG_I("write [%p]", buffer->buffer_back);
    *size = write_size;

    return UTIL_SUCCESS;
}

int32_t util_double_buffer_read(util_double_buffer_t *buffer, uint8_t *p_data, uint32_t *size)
{
    uint32_t read_size;

    if (buffer->buffer_front == NULL) {
        UTIL_LOG_E("buffer_front is NULL");
        *size = 0;
        return UTIL_ERR_FAIL;
    }
    if (buffer->front_size == 0) {
        UTIL_LOG_W("front_size is 0");
        return UTIL_ERR_FAIL;
    }

    util_mutex_lock(buffer->mutex, UTIL_DOUBLE_BUFFER_MUTEX_TIME_MS);
    read_size = min(*size, buffer->front_size);
    memcpy(p_data, buffer->buffer_front, read_size);
    UTIL_LOG_I("copy [%p]", buffer->buffer_front);
    *size = read_size;
    buffer->buffer_front = 0;
    util_mutex_unlock(buffer->mutex);

    return UTIL_SUCCESS;
}

int32_t util_double_buffer_swap(util_double_buffer_t *buffer)
{
    uint8_t *tmp = NULL;

    if (buffer->mutex == NULL || buffer->buffer_front == NULL || buffer->buffer_back == NULL) {
        UTIL_LOG_E("buffer err");
        return UTIL_ERR_FAIL;
    }

    util_mutex_lock(buffer->mutex, UTIL_DOUBLE_BUFFER_MUTEX_TIME_MS);
    tmp = buffer->buffer_front;
    buffer->buffer_front = buffer->buffer_back;
    buffer->front_size = buffer->back_used;
    buffer->buffer_back = tmp;
    buffer->back_used = 0;
    util_mutex_unlock(buffer->mutex);

    // UTIL_LOG_D("done, front [%p]", buffer->buffer_front);
    return UTIL_SUCCESS;
}

int32_t util_double_buffer_reset(util_double_buffer_t *buffer)
{
    util_mutex_lock(buffer->mutex, UTIL_DOUBLE_BUFFER_MUTEX_TIME_MS);
    memset(buffer->buffer_front, 0, buffer->buffer_size);
    memset(buffer->buffer_back, 0, buffer->buffer_size);
    buffer->front_size = 0;
    buffer->back_used = 0;
    util_mutex_unlock(buffer->mutex);

    UTIL_LOG_D("done");
    return UTIL_SUCCESS;
}
