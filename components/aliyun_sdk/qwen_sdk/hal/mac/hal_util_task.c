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
#include "c_utils.h"
#include "hal_util_task.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <pthread.h>

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#if 1
#define util_task_malloc    malloc
#define util_task_free      free
#else
#define util_task_malloc    util_malloc
#define util_task_free      util_free
#endif

#define UTIL_MSG_TASK_NAME          "MSG_TASK"
#define UTIL_MSG_TASK_PRIO          (13)
#define UTIL_MSG_STACK_SIZE         (1024 * 6)

// 创建任务
util_task_t * util_task_create(char *name, uint8_t prio, uint32_t stack_size, util_task_entry_func entry, void *p1)
{
    util_task_t *task = util_task_malloc(sizeof(util_task_t));

    UTIL_LOG_D("create task[%s](%d) [%p]", name, prio, task);
    if (task == NULL) {
        UTIL_LOG_E("malloc task failed");
        return NULL;
    }
    task->task_handle = util_task_malloc(sizeof(pthread_t));
    if (task->task_handle == NULL) {
        UTIL_LOG_E("malloc task_handle failed");
        util_task_free(task);
        return NULL;
    }

    // 设置线程属性
    pthread_attr_t attr;
    if (pthread_attr_init(&attr) != 0) {
        UTIL_LOG_E("pthread_attr_init failed: %s", strerror(errno));
        util_task_free(task->task_handle);
        util_task_free(task);
        return NULL;
    }

    // 获取默认栈大小
    size_t default_stack_size;
    if (pthread_attr_getstacksize(&attr, &default_stack_size) != 0) {
        UTIL_LOG_E("pthread_attr_getstacksize failed");
        pthread_attr_destroy(&attr);
        return NULL;
    }
    UTIL_LOG_D("Default stack size: " PRI_SIZET " bytes", default_stack_size);

    // 设置栈大小（可选）
    if (stack_size > default_stack_size && pthread_attr_setstacksize(&attr, stack_size) != 0) {
        UTIL_LOG_E("pthread_attr_setstacksize failed: %s", strerror(errno));
        pthread_attr_destroy(&attr);
        util_task_free(task->task_handle);
        util_task_free(task);
        return NULL;
    }

    // 创建线程
    if (pthread_create(task->task_handle, &attr, (void *)entry, p1) != 0) {
        UTIL_LOG_E("pthread_create failed: %s", strerror(errno));
        pthread_attr_destroy(&attr);
        util_task_free(task->task_handle);
        util_task_free(task);
        return NULL;
    }

    pthread_attr_destroy(&attr);
    return task;
}

// 创建静态任务（macOS 不支持静态线程栈，因此与动态创建相同）
util_task_t *util_task_create_static(char *name, uint8_t prio, uint32_t stack_size, util_task_entry_func entry, void *p1, uint8_t *stack) {
    UTIL_LOG_D("stack %p", stack);
    // 在 macOS 上，静态线程栈无法直接实现，因此调用动态创建函数
    return util_task_create(name, prio, stack_size, entry, p1);
}

// 删除任务
void util_task_delete(util_task_t *task) {
    if (task == NULL || task->task_handle == NULL) {
        return;
    }

    // 取消线程
    if (pthread_cancel(*(pthread_t *)task->task_handle) != 0) {
        UTIL_LOG_E("pthread_cancel failed: %s", strerror(errno));
    }

    // 等待线程结束
    if (pthread_join(*(pthread_t *)task->task_handle, NULL) != 0) {
        UTIL_LOG_E("pthread_join failed: %s", strerror(errno));
    }

    util_task_free(task->task_handle);
    util_task_free(task);
    util_msleep(1000); // 等待线程资源释放
}

// 创建消息任务
util_task_t *util_msg_task_create(util_task_entry_func entry, void *p1) {
    return util_task_create(UTIL_MSG_TASK_NAME, UTIL_MSG_TASK_PRIO, UTIL_MSG_STACK_SIZE, entry, p1);
}
