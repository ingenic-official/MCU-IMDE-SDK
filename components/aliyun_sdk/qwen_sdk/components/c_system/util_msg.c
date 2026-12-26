/*
 * Copyright C 2024 Alibaba Group Holding Ltd.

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

#include "c_utils.h"
#include "util_msg.h"
#include "hal_util_sem.h"
#include "hal_util_task.h"

#define msg_malloc  util_malloc
#define msg_free    util_free

static uint8_t _log_level = UTIL_LOG_LV_WARN;

typedef struct _msg_node_t {
    void *msg;
    struct _msg_node_t *next;
    int64_t time_end;
} msg_node_t;

typedef struct _msg_queue_t {
    util_sem_t *msg_sem;
    util_mutex_t *msg_mutex;

    msg_node_t *head;
    int32_t msg_count;

    int32_t timeout;
} msg_queue_t;

typedef struct _util_msg_info_t {
    util_task_t *task;

    msg_queue_t msg_queue;

    msg_match_func match_func;
    msg_free_func free_func;
    msg_callback callback;
    // msg_queue_timeout_callback timeout_callback;
} util_msg_info_t;

static util_msg_info_t util_msg_info;

static inline util_msg_info_t *_get_util_msg_info(void)
{
    return &util_msg_info;
}

int32_t util_msg_queue_post_remove(void *remove_msg)
{
    util_msg_info_t *msg_info = _get_util_msg_info();
    msg_queue_t *msg_queue = &(msg_info->msg_queue);
    msg_node_t *cur_node = msg_queue->head;
    msg_node_t *last_node = NULL;
    msg_node_t *remove_node = NULL;
    bool queue_refresh = 0;

    if (msg_info->match_func == NULL) {
        UTIL_LOG_E("match func is null");
        return UTIL_ERR_UNEXPECT;
    }

    UTIL_LOG_D(">>> remove node");
    util_mutex_lock(msg_queue->msg_mutex, msg_queue->timeout);
    cur_node = msg_queue->head;
    while (cur_node) {
        if (msg_info->match_func(cur_node->msg, remove_msg)) {
            // UTIL_LOG_D("match, time_end %d, queue_count %d", cur_node->time_end, msg_queue->msg_count);
            remove_node = cur_node;

            if (last_node) {
                last_node->next = remove_node->next;
            } else {
                // remove node from the head of the queue
                msg_queue->head = remove_node->next;
                // refresh queue in this case
                queue_refresh = 1;
            }
            msg_queue->msg_count--;
            
            // free node
            if (msg_info->free_func) {
                msg_info->free_func(remove_node->msg);
            }
            cur_node = cur_node->next;
            msg_free(remove_node);
        } else {
            last_node = cur_node;
            cur_node = cur_node->next;
        }
    }
    util_mutex_unlock(msg_queue->msg_mutex);
    UTIL_LOG_D(">>> remove node done, %p", remove_node);

    if (queue_refresh) {
        // UTIL_LOG_D(">>> sem remove");
        util_sem_give(msg_queue->msg_sem);
    }

    return UTIL_SUCCESS;
}

static bool _msg_queue_add_node(msg_node_t *new_node)
{
    util_msg_info_t *msg_info = _get_util_msg_info();
    msg_queue_t *msg_queue = &(msg_info->msg_queue);
    msg_node_t *cur_node = msg_queue->head;
    msg_node_t *last_node = NULL;
    bool queue_refresh = 0;
    
    while (cur_node) {
        if (new_node->time_end < cur_node->time_end) {
            break;
        } else {
            last_node = cur_node;
            cur_node = cur_node->next;
        }
    }

    new_node->next = cur_node;
    if (last_node == NULL) {
        // add node to the head of the queue
        msg_queue->head = new_node;
        // refresh queue in this case
        queue_refresh = 1;
    } else {
        last_node->next = new_node;
    }

    msg_queue->msg_count++;

    return queue_refresh;
}

int32_t util_msg_queue_post_delayed(void *msg, int32_t timeout)
{
    util_msg_info_t *msg_info = _get_util_msg_info();
    msg_queue_t *msg_queue = &(msg_info->msg_queue);
    msg_node_t *msg_node;
    bool queue_refresh;

    msg_node = msg_malloc(sizeof(msg_node_t));
    if (msg_node == NULL) {
        return UTIL_ERR_NO_MEMORY;
    }

    // set msg node 
    msg_node->msg = msg;
    msg_node->time_end = util_now_ms() + timeout;
    // UTIL_LOG_D("msg_node->time_end %" PRId64, msg_node->time_end);

    // add to queue
    UTIL_LOG_D(">>> add node");
    util_mutex_lock(msg_queue->msg_mutex, msg_queue->timeout);
    queue_refresh = _msg_queue_add_node(msg_node);
    util_mutex_unlock(msg_queue->msg_mutex);
    UTIL_LOG_D(">>> add node done %p %p", msg_node, msg_node->next);
    if (msg_node->next) {
        UTIL_LOG_D(">>> get next next %p", msg_node->next->next);
    }

    if (queue_refresh) {
        UTIL_LOG_D(">>> sem post");
        util_sem_give(msg_queue->msg_sem);
    }

    return UTIL_SUCCESS;
}

int32_t util_msg_queue_post(void *msg)
{
    return util_msg_queue_post_delayed(msg, 0);
}

static int32_t _get_next_msg_time()
{
    util_msg_info_t *msg_info = _get_util_msg_info();
    msg_queue_t *msg_queue = &(msg_info->msg_queue);

    if (msg_queue->msg_count == 0) {
        return msg_queue->timeout;
    } else {
        int64_t time_now = util_now_ms();
        if (time_now > msg_queue->head->time_end) {
#if CONFIG_UBLUE_UTIL_LOG_ENABLE
            uint8_t *event = msg_queue->head->msg;
            UTIL_LOG_D("time_end %d", msg_queue->head->time_end);
            UTIL_LOG_D("event %d %d", event[0], event[1]);
            UTIL_LOG_D("msg_count %d", msg_queue->msg_count);
#endif
            return 0;
        } else {
            return msg_queue->head->time_end - time_now;
        }
    }
}

int32_t util_msg_queue_update_delayed(void *p_msg, int32_t timeout)
{
    util_msg_info_t *msg_info = _get_util_msg_info();
    msg_queue_t *msg_queue = &(msg_info->msg_queue);
    msg_node_t *cur_node;
    msg_node_t *last_node;
    msg_node_t *msg_node;
    bool queue_refresh;

    // UTIL_LOG_D(">>> enter");
    util_mutex_lock(msg_queue->msg_mutex, msg_queue->timeout);
    if (msg_info->match_func) {
        // UTIL_LOG_D(">>> update node");
        cur_node = msg_queue->head;
        last_node = NULL;
        while (cur_node) {
            if (cur_node->msg == NULL) {
                UTIL_LOG_D(">>> break when msg is null, %p", cur_node);
                break;
            }
            if (msg_info->match_func(cur_node->msg, p_msg)) {
                // UTIL_LOG_D("match, time_end %d, queue_count %d", cur_node->time_end, msg_queue->msg_count);
                if (cur_node->time_end - timeout == util_now_ms()) {
                    UTIL_LOG_D("no change");
                    util_mutex_unlock(msg_queue->msg_mutex);
                    return UTIL_ERR_ALREADY;
                } else {
                    msg_node_t *remove_node = cur_node;
                    // UTIL_LOG_D(">>> remove node");
                    if (last_node) {
                        last_node->next = remove_node->next;
                    } else {
                        // remove node from the head of the queue
                        msg_queue->head = remove_node->next;
                    }
                    msg_queue->msg_count--;
                    // UTIL_LOG_D(">>> remove node done");
                    // free node
                    if (msg_info->free_func) {
                        msg_info->free_func(remove_node->msg);
                    }
                    cur_node = cur_node->next;
                    msg_free(remove_node);
                }

            } else {
                last_node = cur_node;
                cur_node = cur_node->next;
            }
            // UTIL_LOG_D(">>> node info %p %p %p", last_node, cur_node, cur_node->next);
        }
    }

    msg_node = msg_malloc(sizeof(msg_node_t));
    if (msg_node == NULL) {
        util_mutex_unlock(msg_queue->msg_mutex);
        return UTIL_ERR_NO_MEMORY;
    }

    // set msg node 
    msg_node->msg = p_msg;
    msg_node->time_end = util_now_ms() + timeout;
    // UTIL_LOG_D("msg_node->time_end %" PRId64, msg_node->time_end);

    // add to queue
    queue_refresh = _msg_queue_add_node(msg_node);
    util_mutex_unlock(msg_queue->msg_mutex);
    // UTIL_LOG_D("add_node %p %p", msg_node, msg_node->next);

    if (queue_refresh) {
        // UTIL_LOG_D(">>> sem post");
        util_sem_give(msg_queue->msg_sem);
    }

    return UTIL_SUCCESS;
}

static void * _get_msg_from_queue()
{
    util_msg_info_t *msg_info = _get_util_msg_info();
    msg_queue_t *msg_queue = &(msg_info->msg_queue);
    msg_node_t *msg_node = msg_queue->head;
    int64_t time_now;
    void *msg = NULL;

    if (msg_queue->msg_count <= 0 || msg_node == NULL) {
        UTIL_LOG_D("msg_count %d, %p", msg_queue->msg_count, msg_node);
        return NULL;
    }

    time_now = util_now_ms();

    UTIL_LOG_D("time %" PRId64 "/%" PRId64, time_now, msg_node->time_end);
    if (time_now >= msg_node->time_end) {
        UTIL_LOG_D(">>> get node");
        util_mutex_lock(msg_queue->msg_mutex, msg_queue->timeout);
        msg_node = msg_queue->head;
        if (msg_queue->msg_count <= 0 || msg_node == NULL) {
            UTIL_LOG_E(">>> get node release, %d %p", msg_queue->msg_count, msg_node);
            util_mutex_unlock(msg_queue->msg_mutex);
            return NULL;
        }
        msg_queue->head = msg_node->next;
        msg_queue->msg_count--;
        util_mutex_unlock(msg_queue->msg_mutex);
        UTIL_LOG_D(">>> get node done %p %p", msg_node, msg_node->next);
        if (msg_node->next) {
            UTIL_LOG_D(">>> get next next %p", msg_node->next->next);
        }

        msg = msg_node->msg;
        msg_free(msg_node);
    }

    return msg;
}

static void _msg_task_handle(void *p_args)
{
    util_msg_info_t *msg_info = _get_util_msg_info();
    msg_queue_t *msg_queue = &(msg_info->msg_queue);

    int32_t sem_ret;
    int32_t timeout = msg_queue->timeout;
    void *msg;

    UTIL_LOG_D("p_args is %p", p_args);
    while (1) {
        UTIL_LOG_D("msg wait sem in %d ms", timeout);
        sem_ret = util_sem_take(msg_info->msg_queue.msg_sem, timeout);
        UTIL_LOG_D("take sem %d", sem_ret);

        msg = _get_msg_from_queue();
        UTIL_LOG_D("msg is %p", msg);
        if (msg) {
            // recv msg from queue, or update the timeout
            if (msg_info->callback) {
                msg_info->callback(msg);
            }
        }

        // update timeout
        timeout = _get_next_msg_time();

        if (sem_ret == UTIL_ERR_TIMEOUT) {
            // call msg_timeout_callback
            // if (msg_info->timeout_callback) {
            //     timeout = msg_info->timeout_callback(timeout);
            // }
            UTIL_LOG_D("reset sem before next sync");
            util_sem_reset(msg_info->msg_queue.msg_sem);
        }
    }
}

static int32_t _msg_queue_init(int32_t timeout)
{
    util_msg_info_t *msg_info = _get_util_msg_info();
    msg_queue_t *msg_queue = &(msg_info->msg_queue);

    msg_queue->msg_mutex = util_mutex_create();
    if (msg_queue->msg_mutex == NULL) {
        UTIL_LOG_E("msg queue mutex init failed");
        return UTIL_ERR_INIT_FAIL;
    }

    msg_queue->msg_sem = util_msg_sem_create();
    if (msg_queue->msg_sem == NULL) {
        UTIL_LOG_E("msg queue sem init failed");
        return UTIL_ERR_INIT_FAIL;
    }

    msg_queue->head = NULL;
    msg_queue->msg_count = 0;
    msg_queue->timeout = timeout;

    return UTIL_SUCCESS;
}

int32_t util_msg_init(int32_t task_timeout)
{
    int32_t err;
    util_msg_info_t *msg_info = _get_util_msg_info();

    if (msg_info->task == NULL) {
        msg_info->match_func = NULL;
        msg_info->callback = NULL;
        // msg_info->timeout_callback = NULL;

        err = _msg_queue_init(task_timeout);
        if (err) {
            UTIL_LOG_E("msg queue init failed");
            return UTIL_ERR_INIT_FAIL;
        }

        msg_info->task = util_msg_task_create(_msg_task_handle, NULL);
        if (msg_info->task == NULL) {
            UTIL_LOG_E("msg task init failed");
            return UTIL_ERR_INIT_FAIL;
        }

    } else {
        UTIL_LOG_D("already inited");
    }

    return UTIL_SUCCESS;
}

int32_t util_msg_register_match_func(msg_match_func match_func)
{
    util_msg_info_t *msg_info = _get_util_msg_info();

    if (msg_info->task == NULL) {
        UTIL_LOG_E("msg task is not inited");
        return UTIL_ERR_INIT_FAIL;
    }

    msg_info->match_func = match_func;

    return UTIL_SUCCESS;
}

int32_t util_msg_register_free_func(msg_free_func free_func)
{
    util_msg_info_t *msg_info = _get_util_msg_info();

    if (msg_info->task == NULL) {
        UTIL_LOG_E("msg task is not inited");
        return UTIL_ERR_INIT_FAIL;
    }

    msg_info->free_func = free_func;

    return UTIL_SUCCESS;
}

int32_t util_msg_register_callback(msg_callback callback)
{
    util_msg_info_t *msg_info = _get_util_msg_info();

    if (msg_info->task == NULL) {
        UTIL_LOG_E("msg task is not inited");
        return UTIL_ERR_INIT_FAIL;
    }

    msg_info->callback = callback;

    return UTIL_SUCCESS;
}

// int32_t util_msg_register_timeout_callback(msg_timeout_callback timeout_callback)
// {
//     util_msg_info_t *msg_info = _get_util_msg_info();

//     if (msg_info->task == NULL) {
//         UTIL_LOG_E("msg task is not inited");
//         return UTIL_ERR_INIT_FAIL;
//     }

//     msg_info->timeout_callback = timeout_callback;

//     return UTIL_SUCCESS;
// }

