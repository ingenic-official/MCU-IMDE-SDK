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
#include <stdio.h>
#include <errno.h>
#include <time.h>
#include <pthread.h>

#include "c_utils.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#if 1
#define util_mutex_malloc    malloc
#define util_mutex_free      free
#else
#define util_mutex_malloc    util_malloc
#define util_mutex_free      util_free
#endif

// 定义带超时的互斥锁结构体
typedef struct {
    pthread_mutex_t mutex;       // 互斥锁
    pthread_cond_t cond;         // 条件变量
    int is_locked;               // 锁的状态 (0: 未锁定, 1: 已锁定)
} timed_mutex_t;

// 创建互斥锁
util_mutex_t * util_mutex_create(void)
{
    util_mutex_t *mutex = util_mutex_malloc(sizeof(util_mutex_t));
    if (mutex == NULL) {
        UTIL_LOG_E("malloc failed");
        return NULL;
    }
    mutex->mutex_handle = util_mutex_malloc(sizeof(timed_mutex_t));
    if (mutex->mutex_handle == NULL) {
        UTIL_LOG_E("malloc mutex_handle failed");
        util_mutex_free(mutex);
        return NULL;
    }
    timed_mutex_t *p_mutex = mutex->mutex_handle;

    // 初始化互斥锁
    pthread_mutex_init(&p_mutex->mutex, NULL);
    pthread_cond_init(&p_mutex->cond, NULL);
    p_mutex->is_locked = 0;

    return mutex;
}

// 删除互斥锁
void util_mutex_delete(util_mutex_t *mutex)
{
    timed_mutex_t *p_mutex;

    if (mutex == NULL || mutex->mutex_handle == NULL) {
        return;
    }

    p_mutex = mutex->mutex_handle;
    // 销毁互斥锁
    pthread_mutex_destroy(&p_mutex->mutex);
    pthread_cond_destroy(&p_mutex->cond);
    util_mutex_free(mutex->mutex_handle);
    util_mutex_free(mutex);
}

// 加锁
int32_t util_mutex_lock(util_mutex_t *mutex, int32_t timeout)
{
    timed_mutex_t *p_mutex;
    struct timespec ts;
    int32_t ret;

    if (mutex == NULL) {
        return UTIL_ERR_NO_INIT;
    }

    // 带超时的加锁
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0) {
        UTIL_LOG_E("clock_gettime failed: %s", strerror(errno));
        return UTIL_ERR_UNEXPECT;
    }
    ts.tv_sec += timeout / 1000;                  // 秒部分
    ts.tv_nsec += (timeout % 1000) * 1000000L;    // 纳秒部分
    if (ts.tv_nsec >= 1000000000L) {
        ts.tv_sec += 1;
        ts.tv_nsec -= 1000000000L;
    }

    p_mutex = mutex->mutex_handle;
    // UTIL_LOG_D("mutex lock %p/%p/%p", mutex, p_mutex, &p_mutex->mutex);
    // 加锁互斥锁
    pthread_mutex_lock(&p_mutex->mutex);

    // 如果锁已经被占用，则等待条件变量
    while (p_mutex->is_locked) {
        ret = pthread_cond_timedwait(&p_mutex->cond, &p_mutex->mutex, &ts);
        if (ret == ETIMEDOUT) {
            // 超时退出
            pthread_mutex_unlock(&p_mutex->mutex);
            return UTIL_ERR_TIMEOUT;
        }
    }

    // 成功获取锁
    p_mutex->is_locked = 1;
    pthread_mutex_unlock(&p_mutex->mutex);
    // UTIL_LOG_D("mutex unlock %p/%p/%p", mutex, p_mutex, &p_mutex->mutex);

    return UTIL_SUCCESS;
}

// 解锁
int32_t util_mutex_unlock(util_mutex_t *mutex)
{
    timed_mutex_t *p_mutex;

    if (mutex == NULL) {
        return UTIL_ERR_NO_INIT;
    }

    p_mutex = mutex->mutex_handle;
    pthread_mutex_lock(&p_mutex->mutex);
    p_mutex->is_locked = 0;
    pthread_cond_signal(&p_mutex->cond);  // 唤醒等待的线程
    pthread_mutex_unlock(&p_mutex->mutex);

    return UTIL_SUCCESS;
}
