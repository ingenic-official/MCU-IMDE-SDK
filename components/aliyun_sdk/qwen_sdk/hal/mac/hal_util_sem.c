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
#include "hal_util_sem.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <dispatch/dispatch.h>

static uint8_t _log_level = UTIL_LOG_LV_NONE;

util_sem_t * util_sem_create(uint32_t max_count, uint32_t init_count)
{
    UTIL_LOG_D("max_count %u", max_count);

    util_sem_t *sem = (util_sem_t *)malloc(sizeof(util_sem_t));
    if (sem == NULL) {
        UTIL_LOG_E("malloc sem failed");
        return NULL;
    }

    (sem->sem_handle) = dispatch_semaphore_create(init_count);
    if (sem->sem_handle == NULL) {
        util_free(sem);
        UTIL_LOG_E("malloc failed");
        return NULL;
    }

    return sem;
}

void util_sem_delete(util_sem_t *sem)
{
    if (sem == NULL) {
        return;
    }

    util_free(sem);
}

int32_t util_sem_take(util_sem_t *sem, int32_t timeout)
{
    if (sem == NULL) {
        return UTIL_ERR_NO_INIT;
    }

    dispatch_time_t when = DISPATCH_TIME_FOREVER;
    if (timeout != -1) {
        // 转换超时时间（毫秒）为 GCD 时间
        when = dispatch_time(DISPATCH_TIME_NOW, timeout * NSEC_PER_MSEC);
    }

    // 等待信号量
    UTIL_LOG_I("sem: waiting...");
    int64_t result = dispatch_semaphore_wait((dispatch_semaphore_t)(sem->sem_handle), when);
    UTIL_LOG_I("sem: waiting end");
    if (result != 0) { // 超时或失败
        UTIL_LOG_E("sem: unexpected result = %" PRId64, result);
        return UTIL_ERR_UNEXPECT;
    }

    return UTIL_SUCCESS;
}

int32_t util_sem_give(util_sem_t *sem)
{
    if (sem == NULL) {
        return UTIL_ERR_NO_INIT;
    }

    dispatch_semaphore_signal((dispatch_semaphore_t)(sem->sem_handle));

    return UTIL_SUCCESS;
}

// reset to 0
int32_t util_sem_reset(util_sem_t *sem)
{
    if (sem == NULL) {
        return UTIL_ERR_NO_INIT;
    }

    while (util_sem_take(sem, 0) == UTIL_SUCCESS) {;}

    return UTIL_SUCCESS;
}

util_sem_t *util_msg_sem_create(void)
{
    return util_sem_create(UTIL_SEM_MAX_COUNT, UTIL_SEM_INIT_COUNT);
}
