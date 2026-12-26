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

#include <stdlib.h>

#include "c_utils.h"
#include "hal_util_task.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#define UTIL_MEM_DEBUG 0
#define UTIL_MEM_DEBUG_TASK 1

#if UTIL_MEM_DEBUG_TASK

#define MEM_DEBUG_TASK_PRIORITY     (C_UTIL_TASK_PRIO_BASE - 3)
#define SYS_ALIGN       (8)
#define MAGIC_WORD      (0x5A)
#define DEBUG_MIN_PRINT_SIZE     (4 * 1024)

typedef struct _mem_debug_t {
    void *p;
    uint32_t size;
    int64_t timestamp;
} mem_debug_t;

static util_task_t *_mem_debug_task = NULL;
static util_list_t *_mem_list = NULL;
static util_mutex_t *_mem_mutex = NULL;
static uint32_t _mem_used = 0;
static uint32_t _max_used = 0;

static int32_t _dump_flag = 0;
void _mem_dump_print(void)
{
    _dump_flag = 1;
    return;
}

static void _mem_debug_task_entry(void *arg)
{
    util_list_node_t *node = NULL;
    uint32_t count = 0;

    UTIL_LOG_D("arg %p", arg);

    while (1) {
        util_mutex_lock(_mem_mutex, MUTEX_WAIT_FOREVER);
        util_list_foreach(_mem_list, node) {
            mem_debug_t *data = node->data;
            uint8_t *p;

            p = data->p;
            for (uint8_t i = 0; i < SYS_ALIGN; i++) {
                if (*(p + i) != MAGIC_WORD) {
                    UTIL_LOG_E("[start]error, ptr[%p][%d][%016x]", data->p, data->size, *(uint32_t *)p);
                    break;
                }
            }

            p = (uint8_t *)data->p + data->size - SYS_ALIGN;
            for (uint8_t i = 0; i < SYS_ALIGN; i++) {
                if (*(p + i) != MAGIC_WORD) {
                    UTIL_LOG_E("[end]error, ptr[%p][%d], p[%p][%016x]", data->p, data->size, p, *(uint32_t *)p);
                    break;
                }
            }

            // UTIL_LOG_W("i am working %d", _mem_list->node_count);
        }
        if (_dump_flag == 1) {
            uint32_t count = 0;
            util_list_foreach(_mem_list, node)
            {
                mem_debug_t *data = node->data;
                UTIL_LOG_D("MEM DUMP CNT: [%04d], ptr[%08p], data:[%08d], create time: [%020llu]", ++count, data->p, data->size, data->timestamp);
            }
            _dump_flag = 0;
        }
        util_mutex_unlock(_mem_mutex);
        if (count++ > 50) {
            count = 0;
            UTIL_LOG_I("mem used %d/%d", _mem_used, _max_used);
        }
        util_msleep(100);
    }
}

void * util_malloc(int32_t size)
{
    void *p;
    mem_debug_t *new;
    int32_t err;

    if (_mem_debug_task == NULL) {
        _mem_list = util_list_init(LIST_MAX_COUNT);
        UTIL_NULL_CHECK(_mem_list, NULL);
        _mem_mutex = util_mutex_create();
        if (_mem_mutex == NULL) {
            UTIL_LOG_E("util_malloc: util_mutex_create failed");
            util_list_destroy(_mem_list);
            return NULL;
        }
        _mem_debug_task = util_task_create("mem_debug", MEM_DEBUG_TASK_PRIORITY, 1024 * 4, _mem_debug_task_entry, NULL);
        if (_mem_debug_task == NULL) {
            UTIL_LOG_E("util_malloc: util_task_create failed");
            util_list_destroy(_mem_list);
            // util_mutex_delete(_mem_mutex);
            return NULL;
        }
    }

    size += SYS_ALIGN * 2;

    p = malloc(size);
    if (p == NULL) {
        UTIL_LOG_E("malloc err");
        return NULL;
    }
    new = malloc(sizeof(mem_debug_t));
    if (new == NULL) {
        UTIL_LOG_E("malloc node err");
        free(p);
        return NULL;
    }
    memset(p, 0x5A, SYS_ALIGN);
    memset((uint8_t *)p + size - SYS_ALIGN, 0x5A, SYS_ALIGN);
    new->p = p;
    new->size = size;
    new->timestamp = util_now_ms();

    util_mutex_lock(_mem_mutex, MUTEX_WAIT_FOREVER);
    err = util_list_add(_mem_list, new);
    util_mutex_unlock(_mem_mutex);
    if (err) {
        UTIL_LOG_E("add node err");
        free(p);
        free(new);
        return NULL;
    }

    if (size >= DEBUG_MIN_PRINT_SIZE) {
        UTIL_LOG_I("ptr[%p], size %d", p, size);
    }
    _mem_used += size - SYS_ALIGN * 2;
    if (_max_used < _mem_used) {
        _max_used = _mem_used;
    }

    return p + SYS_ALIGN;
}

void util_free(void *ptr)
{
    util_list_node_t *node = NULL;
    void *remove = NULL;

    util_mutex_lock(_mem_mutex, MUTEX_WAIT_FOREVER);
    util_list_foreach(_mem_list, node) {
        mem_debug_t *data = node->data;

        if (data->p == ptr - SYS_ALIGN) {
            _mem_used -= data->size - SYS_ALIGN * 2;
            if (data->size >= DEBUG_MIN_PRINT_SIZE) {
                UTIL_LOG_I("ptr[%p], size %d", data->p, data->size);
            }
            free(data->p);
            remove = data;
            break;
        }
    }

    if (remove) {
        util_list_remove(_mem_list, remove);
        free(remove);
    }
    util_mutex_unlock(_mem_mutex);
}

void * util_realloc(void *ptr, int32_t size)
{
    util_list_node_t *node = NULL;
    int32_t old_size = 0;
    void *p;

    util_mutex_lock(_mem_mutex, MUTEX_WAIT_FOREVER);
    util_list_foreach(_mem_list, node) {
        mem_debug_t *data = node->data;

        if (data->p == ptr - SYS_ALIGN) {
            old_size = data->size - SYS_ALIGN * 2;
            break;
        }
    }
    util_mutex_unlock(_mem_mutex);

    p = util_malloc(size);
    if (p && old_size) {
        memcpy(p, ptr, min(old_size, size));
    }
    util_free(ptr);

    return p;
}

#elif UTIL_MEM_DEBUG
#define ARM_ALIGN (8)

/*****************************************************
 * malloc function
 * param: size --- malloc size.
 * return: void * --- malloc address, 0 when failed.
 ****************************************************/
void * util_malloc(int32_t size)
{
    // void *ptr = k_aligned_alloc(ARM_ALIGN, size);
    void *ptr = malloc(size);
    printf("===> malloc:%p\t[%d]\t%p\n", ptr, size, (uint8_t *)ptr + size);
    return ptr;
    // return k_malloc(size);
}

/*****************************************************
 * free function
 * param: ptr --- free address.
 * return: none.
 ****************************************************/
void util_free(void *ptr)
{
    printf("===> free:%p\n", ptr);
    free(ptr);
}
#else
void *util_malloc(int32_t size)
{
    if (size == 0) {
        UTIL_LOG_E("zero size");
        return NULL;
    } else if (size > 1024 * 10) {
        UTIL_LOG_I("size %d", size);
    }
    return malloc(size);
}

void util_free(void *ptr)
{
    free(ptr);
}
#endif
