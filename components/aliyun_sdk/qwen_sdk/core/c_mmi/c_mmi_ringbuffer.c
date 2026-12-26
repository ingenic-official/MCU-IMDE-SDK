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

#include "c_mmi.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#define MMI_RB_WAIT_TIME_OUT_MS         (1000)

typedef struct _c_mmi_ringbuffer_node_t {
    uint32_t finish_flag : 1;
    uint32_t node_size : 31;
} c_mmi_ringbuffer_node_t;

c_mmi_ringbuffer_t *c_mmi_ringbuffer_init(uint32_t size, uint8_t write_mode, uint8_t list_flag)
{
    c_mmi_ringbuffer_t *rb;

    rb = util_malloc(sizeof(c_mmi_ringbuffer_t));
    if (rb == NULL) {
        UTIL_LOG_E("malloc fail");
        goto exit;
    }

    rb->write_mode = write_mode;
    rb->list_flag = list_flag;

    rb->rb = util_ringbuffer_create(size);
    if (rb->rb == NULL) {
        UTIL_LOG_E("ringbuffer create failed, %d", size);
        goto exit;
    }

    if (rb->list_flag) {
        rb->list = util_list_init(LIST_MAX_COUNT);
        if (rb->list == NULL) {
            UTIL_LOG_E("create list failed");
            goto exit;
        }
    } else {
        rb->list = NULL;
    }

    rb->mutex = util_mutex_create();
    if (rb->mutex == NULL) {
        UTIL_LOG_E("create mutex failed");
        goto exit;
    }
    
    UTIL_LOG_I("rb_p[%p] rb_rb[%p] write_mode[%d] list_flag[%d]", rb, rb->rb, rb->write_mode, rb->list_flag);
    return rb;

exit:
    c_mmi_ringbuffer_deinit(rb);
    return NULL;
}

int32_t c_mmi_ringbuffer_deinit(c_mmi_ringbuffer_t *rb)
{
    if (rb != NULL) {
        if (rb->rb) {
            util_ringbuffer_delete(rb->rb);
        }
        if (rb->list) {
            util_list_destroy_with_data(rb->list, util_free);
        }
        if (rb->mutex) {
            util_mutex_delete(rb->mutex);
        }
        util_free(rb);
    } else {
        UTIL_LOG_W("rb is NULL");
        return UTIL_SUCCESS;
    }

    return UTIL_SUCCESS;
}

uint32_t c_mmi_ringbuffer_put(c_mmi_ringbuffer_t* rb, uint8_t* data, uint32_t size, uint8_t finish_flag)
{
    c_mmi_ringbuffer_node_t *node_info;
    int32_t err;

    if (rb == NULL || rb->rb == NULL) {
        UTIL_LOG_E("rb is null");
        return 0;
    }
    if (rb->list_flag && rb->list == NULL) {
        UTIL_LOG_E("list is null");
        return 0;
    }
    if (size > rb->rb->size) {
        UTIL_LOG_E("size is too large [%p] [%d > %d]", rb, size, rb->rb->size);
        return 0;
    }

    switch (rb->write_mode) {
        case C_MMI_RINGBUFFER_OVERWRITE:
        {
            if (rb->list_flag) {
                while(!util_ringbuffer_writeable(rb->rb, size)) {
                    if (rb->list->head == NULL) {
                        UTIL_LOG_E("may no run to here, list is empty");
                        break;
                    }
                        
                    node_info = rb->list->head->data;
                    UTIL_LOG_W("overwrite, drop [%d]", node_info->node_size);
    
                    // lock mutex
                    UTIL_LOG_W("lock>>>");
                    err = util_mutex_lock(rb->mutex, 100);
                    if (err) {
                        UTIL_LOG_E("mutex lock failed");
                        return 0;
                    }

                    rb->rb->offset_read = (rb->rb->offset_read + node_info->node_size) % rb->rb->size;
                    rb->rb->remain_size += node_info->node_size;
                    util_list_remove(rb->list, node_info);

                    // unlock
                    util_mutex_unlock(rb->mutex);
                    UTIL_LOG_W("unlock>>>");
                    util_free(node_info);
                }
            }
            util_ringbuffer_put(rb->rb, data, size);
            break;
        }
        case C_MMI_RINGBUFFER_WAIT_FOR_WRITE:
        {
            int64_t pre_time = util_now_ms();
            while (1) {
                if (util_now_ms() - pre_time > MMI_RB_WAIT_TIME_OUT_MS) {
                    UTIL_LOG_W("timeout, wait for writeable size %d", size);
                    return 0;
                }
                if (util_ringbuffer_writeable(rb->rb, size)) {
                    util_ringbuffer_put(rb->rb, data, size);
                    break;
                } else {
                    util_msleep(1);
                }
            }
            break;
        }
        case C_MMI_RINGBUFFER_DROP:
        default:
            UTIL_LOG_E("write mode error, mode:%d", rb->write_mode);
            return 0;
    }

    if (rb->list_flag) {
        uint8_t create_node = 1;
        // 检查list最后一个节点finish是否为1
        if (rb->list->tail) {
            node_info = rb->list->tail->data;
            if (node_info && node_info->finish_flag == 0) {
                // lock mutex
                UTIL_LOG_W("lock2>>>");
                err = util_mutex_lock(rb->mutex, 100);
                if (err) {
                    UTIL_LOG_E("mutex lock failed");
                    return 0;
                }

                node_info->node_size += size;
                node_info->finish_flag = finish_flag;

                // unlock
                util_mutex_unlock(rb->mutex);
                UTIL_LOG_W("unlock>>>");
                create_node = 0;
            }
        }
        
        if (create_node) {
            node_info = util_malloc(sizeof(c_mmi_ringbuffer_node_t));
            if (node_info == NULL) {
                UTIL_LOG_E("malloc node error");
                return 0;
            }
            node_info->node_size = size;
            node_info->finish_flag = finish_flag;

            // lock mutex
            err = util_mutex_lock(rb->mutex, 100);
            if (err) {
                UTIL_LOG_E("mutex lock failed");
                return 0;
            }

            err = util_list_add(rb->list, node_info);
            util_mutex_unlock(rb->mutex);
            if (err) {
                UTIL_LOG_E("add node error");
                return 0;
            }
        }
    }

    // UTIL_LOG_D("put size: %d", size);
    return size;
}

uint32_t c_mmi_ringbuffer_get(c_mmi_ringbuffer_t* rb, uint8_t* data, uint32_t size)
{
    c_mmi_ringbuffer_node_t *node_info;
    uint32_t data_size;
    int32_t err;

    if (rb == NULL || rb->rb == NULL) {
        UTIL_LOG_E("rb is null");
        return 0;
    }
    if (rb->list_flag && rb->list == NULL) {
        UTIL_LOG_E("list is null");
        return 0;
    }

    if (rb->list_flag) {
        if (rb->list->head == NULL) {
            // UTIL_LOG_E("list is empty");
            return 0;
        }

        node_info = rb->list->head->data;
        if (node_info->finish_flag == 0) {
            // UTIL_LOG_W("data no finish");
            return 0;
        }

        data_size = node_info->node_size;
        if (data_size > size) {
            UTIL_LOG_E("data size too small, %d > %d", data_size, size);
            return 0;
        }

        // lock mutex
        err = util_mutex_lock(rb->mutex, 100);
        if (err) {
            UTIL_LOG_E("mutex lock failed");
            return 0;
        }

        util_list_remove(rb->list, node_info);
        util_free(node_info);

        util_mutex_unlock(rb->mutex);
    } else {
        data_size = size;
    }

    size = util_ringbuffer_get(rb->rb, data, data_size);
    // UTIL_LOG_D("get size: %d", size);

    return size;
}

int32_t c_mmi_ringbuffer_reset(c_mmi_ringbuffer_t *rb)
{
    util_list_node_t *node;
    int32_t err;

    if (rb == NULL || rb->rb == NULL) {
        UTIL_LOG_E("rb is null");
        return UTIL_ERR_INVALID_PARAM;
    }

    util_ringbuffer_reset(rb->rb);

    if (rb->list_flag && rb->list) {
        // lock mutex
        err = util_mutex_lock(rb->mutex, 100);
        if (err) {
            UTIL_LOG_E("mutex lock failed");
            return 0;
        }

        // util_list_destroy_with_data(rb->list, util_free);
        // rb->list = util_list_init(LIST_MAX_COUNT);
        // if (rb->list == NULL) {
        //     UTIL_LOG_E("create list failed");
        // }
        node = rb->list->head;
        while (node && node->data) {
            util_free(node->data);
            util_list_remove(rb->list, node->data);
            node = rb->list->head;
        }

        util_mutex_unlock(rb->mutex);
    }

    return UTIL_SUCCESS;
}

void c_mmi_ringbuffer_test(void)
{
    c_mmi_ringbuffer_t* rb = c_mmi_ringbuffer_init(1024, C_MMI_RINGBUFFER_WAIT_FOR_WRITE, 0);
    UTIL_LOG_D("**********************c_mmi_ringbuffer_test***********************");
    if(rb == NULL) {
        UTIL_LOG_E("c_mmi_ringbuffer_test init error");
    }
    UTIL_LOG_D("c_mmi_ringbuffer_test init success");
    UTIL_LOG_D("c_mmi_ringbuffer: rb: [%p], write mode: [%d], list flag: [%d]", rb, rb->write_mode, rb->list_flag);
    uint8_t* in_data = util_malloc(1024);
    uint8_t* out_data = util_malloc(1024);
    UTIL_NULL_CHECK(in_data, );
    UTIL_NULL_CHECK(out_data, );
    memset(in_data, 0xff, 1024);
    c_mmi_ringbuffer_put(rb, in_data, 1024, 1);
    c_mmi_ringbuffer_get(rb, out_data, 1024);
    if(memcmp(in_data, out_data, 1024) != 0) {
        UTIL_LOG_E("c_mmi_ringbuffer write test error");
    }
    UTIL_LOG_D("c_mmi_ringbuffer write test success");
    if (c_mmi_ringbuffer_deinit(rb)) {
        UTIL_LOG_E("c_mmi_ringbuffer deinit test error");
    }
    UTIL_LOG_D("c_mmi_ringbuffer deinit test success");

    rb = NULL;
    rb = c_mmi_ringbuffer_init(2080, C_MMI_RINGBUFFER_OVERWRITE, 1);
    if(rb == NULL) {
        UTIL_LOG_E("c_mmi_ringbuffer init test error");
    }
    UTIL_LOG_D("c_mmi_ringbuffer: rb: [%p], write mode: [%d], list flag: [%d]", rb, rb->write_mode, rb->list_flag);
    for (int i = 0; i < 1023; i++) {
        c_mmi_ringbuffer_put(rb, in_data, 1, 0);
    }
    c_mmi_ringbuffer_put(rb, in_data, 1, 1);
    for (int i = 0; i < 1022; i++) {
        c_mmi_ringbuffer_put(rb, in_data, 1, 0);
    }
    c_mmi_ringbuffer_put(rb, in_data, 1, 1);
    

    UTIL_LOG_D("c_mmi_ringbuffer write sharding test: list_count: [%d]", rb->list->node_count);
    memset(out_data, 0, 1024);
    c_mmi_ringbuffer_get(rb, out_data, 1024);
    if(memcmp(in_data, out_data, 1024) != 0) {
        UTIL_LOG_E("c_mmi_ringbuffer write sharding test error");
    }
    UTIL_LOG_D("c_mmi_ringbuffer write sharding test success");

    uint8_t* _outdata = util_malloc(2048);
    uint32_t _size = 0;
    _size = c_mmi_ringbuffer_get(rb, _outdata, 2048);
    UTIL_LOG_D("c_mmi_ringbuffer get frame size : %d", _size);
    if(memcmp(in_data, _outdata, _size) != 0) {
        UTIL_LOG_E("c_mmi_ringbuffer get frame test error");
    }
    UTIL_LOG_D("c_mmi_ringbuffer get frame test success");

    if (c_mmi_ringbuffer_reset(rb)) {
        UTIL_LOG_E("c_mmi_ringbuffer_write_test reset error");
    }
    UTIL_LOG_D("c_mmi_ringbuffer reset test success");
    if (c_mmi_ringbuffer_deinit(rb)) {
        UTIL_LOG_E("c_mmi_ringbuffer deinit test error");
    }
    util_free(in_data);
    util_free(out_data);
    util_free(_outdata);
    UTIL_LOG_D("***********************c_mmi_ringbuffer_test end***********************");
    return;
}