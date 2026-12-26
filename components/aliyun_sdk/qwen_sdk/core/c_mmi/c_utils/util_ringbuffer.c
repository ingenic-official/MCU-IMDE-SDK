/*
 * Copyright 2025 Alibaba Group Holding Ltd.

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

static uint8_t _log_level = UTIL_LOG_LV_WARN;

util_ringbuffer_t *util_ringbuffer_create(uint32_t size)
{
    uint8_t *buffer;
    util_ringbuffer_t *rb;

    buffer = util_malloc(size);
    UTIL_NULL_CHECK(buffer, NULL);

    rb = util_malloc(sizeof(util_ringbuffer_t));
    if (rb == NULL) {
        UTIL_LOG_E("malloc rb failed");
        util_free(buffer);
        return NULL;
    }

#if RINGBUFFER_MUTEX_ENABLE
    rb->mutex = util_mutex_create();
    if (rb->mutex == NULL) {
        UTIL_LOG_E("mutex create failed");
        util_free(rb);
        util_free(buffer);
        return NULL;
    }
#endif

    rb->buffer = buffer;
    rb->size = size;
    rb->remain_size = size;
    rb->offset_read = 0;
    rb->offset_write = 0;
    
    return rb;
}

int32_t util_ringbuffer_delete(util_ringbuffer_t *rb)
{
    if (rb) {
        if (rb->buffer) {
            util_free(rb->buffer);
        }
#if RINGBUFFER_MUTEX_ENABLE
        if (rb->mutex) {
            util_mutex_delete(rb->mutex);
        }
#endif
        util_free(rb);
    }

    return UTIL_SUCCESS;
}

uint32_t util_ringbuffer_put(util_ringbuffer_t *rb, uint8_t *data, uint32_t size)
{
    if (rb == NULL || data == NULL || size == 0) {
        UTIL_LOG_E("para err %p %p %d", rb, data, size);
        return 0;
    }

    if (size > rb->size) {
        UTIL_LOG_E("size err, too large, input size [%d] > max size [%d]", size, rb->size);
        return 0;
    }

#if !UTIL_RINGBUFFER_OVERWRITE
    if (rb->remain_size == 0) {
        UTIL_LOG_E("rb full");
        return 0;
    }
#endif

#if RINGBUFFER_MUTEX_ENABLE
    if (rb == NULL || rb->mutex == NULL) {
        UTIL_LOG_E("mutex is null, %p", rb);
        return 0;
    }

    int32_t err = util_mutex_lock(rb->mutex, 100);
    if (err) {
        UTIL_LOG_E("mutex lock failed");
        return 0;
    }
#endif

#if UTIL_RINGBUFFER_OVERWRITE
    if (size > rb->remain_size) {
        rb->offset_read += size - rb->remain_size;
        if (rb->offset_read >= rb->size) {
            rb->offset_read -= rb->size;
        }
        rb->remain_size = 0;

        /* Warn on the first overwrite and every 250 overwrites thereafter. */
        static uint32_t overwrite_count;
        if (__atomic_fetch_add(&overwrite_count, 1U, __ATOMIC_RELAXED) % 250U == 0U) {
            UTIL_LOG_W("overwrite[%p] offset:%d, size:%d", rb, rb->offset_read, size - rb->remain_size);
        }
    } else {
        rb->remain_size -= size;
    }
#else
    if (size > rb->remain_size) {
        size = rb->remain_size;
    }
    rb->remain_size -= size;
#endif

    // uint32_t o_addr = rb->offset_write;
    if (rb->offset_write + size > rb->size) {
        uint32_t data_p1 = rb->size - rb->offset_write;
        uint32_t data_p2 = size - data_p1;
        if (data_p1) {
            memcpy(rb->buffer + rb->offset_write, data, data_p1);
            UTIL_LOG_D("put %d to %d", data_p1, rb->offset_write);
        }
        memcpy(rb->buffer, data + data_p1, data_p2);
        UTIL_LOG_D("put %d to head, remain %d", data_p2, rb->remain_size);
        rb->offset_write = data_p2;
    } else {
        memcpy(rb->buffer + rb->offset_write, data, size);
        UTIL_LOG_D("put %d to %d, remain %d", size, rb->offset_write, rb->remain_size);
        rb->offset_write += size;
    }
    // UTIL_LOG_H("start", data, 16);
    // UTIL_LOG_H("end", data+size-16, 16);
    // UTIL_LOG_I("[%p][%08ld~%08ld](%d) %d", rb->buffer, o_addr, rb->offset_write, size, rb->remain_size);
    // UTIL_LOG_D("aft %d => %d", size, rb->remain_size);

#if RINGBUFFER_MUTEX_ENABLE
    util_mutex_unlock(rb->mutex);
#endif
    return size;
}

uint32_t util_ringbuffer_get(util_ringbuffer_t *rb, uint8_t *data, uint32_t size)
{
    if (rb == NULL || data == NULL || size == 0) {
        UTIL_LOG_E("para err %p %p %d", rb, data, size);
        return 0;
    }

    if (rb->size == rb->remain_size) {
        UTIL_LOG_D("no data");
        return 0;
    }

#if RINGBUFFER_MUTEX_ENABLE
    int32_t err = util_mutex_lock(rb->mutex, 100);
    if (err) {
        UTIL_LOG_E("mutex lock failed");
        return 0;
    }
#endif
    // UTIL_LOG_D("%d/%d - %d", size, rb->size, rb->remain_size);
    size = min(size, rb->size - rb->remain_size);
    if (rb->offset_read + size > rb->size) {
        uint32_t data_p1 = rb->size - rb->offset_read;
        uint32_t data_p2 = size - data_p1;
        memcpy(data, rb->buffer + rb->offset_read, data_p1);
        memcpy(data + data_p1, rb->buffer, data_p2);
        UTIL_LOG_D("get %d from %d", data_p1, rb->offset_read);
        UTIL_LOG_D("get %d from head, remain %d", data_p2, rb->remain_size + size);
        rb->offset_read = data_p2;
    } else {
        memcpy(data, rb->buffer + rb->offset_read, size);
        UTIL_LOG_D("get %d from %d, remain %d", size, rb->offset_read, rb->remain_size + size);
        rb->offset_read += size;
    }
    rb->remain_size += size;
    // UTIL_LOG_I("offset_read %d, remain_size %d", rb->offset_read, rb->remain_size);

#if RINGBUFFER_MUTEX_ENABLE
    util_mutex_unlock(rb->mutex);
#endif

    return size;
}

uint8_t util_ringbuffer_writeable(util_ringbuffer_t *rb, uint32_t write_size)
{
    if (rb->remain_size >= write_size) {
        return 1;
    } else {
        return 0;
    }
}

int32_t util_ringbuffer_reset(util_ringbuffer_t *rb)
{
    if (rb == NULL) {
        UTIL_LOG_E("rb is null");
        return UTIL_ERR_INVALID_PARAM;
    }

#if RINGBUFFER_MUTEX_ENABLE
    int32_t err = util_mutex_lock(rb->mutex, 100);
    if (err) {
        UTIL_LOG_E("mutex lock failed");
        return UTIL_ERR_BUSY;
    }
#endif
    
    rb->remain_size = rb->size;
    rb->offset_read = 0;
    rb->offset_write = 0;


#if RINGBUFFER_MUTEX_ENABLE
    util_mutex_unlock(rb->mutex);
#endif

    return UTIL_SUCCESS;
}
