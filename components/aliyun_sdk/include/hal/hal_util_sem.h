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

#ifndef _HAL_UTIL_SEM_H_
#define _HAL_UTIL_SEM_H_

#include "c_utils.h"

#define SEM_WAIT_FOREVER  0xFFFFFFFF

#define UTIL_SEM_MAX_COUNT  (1)
#define UTIL_SEM_INIT_COUNT (0)

/* sem struct */
typedef struct _util_sem_t {
    void *sem_handle;
} util_sem_t;

/*****************************************************
 * sem create function
 * param: max_count --- max sem count.
 * param: init_count --- init sem count.
 * return: util_sem_t *---struct adress
 ****************************************************/
util_sem_t * util_sem_create(uint32_t max_count, uint32_t init_count);

/*****************************************************
 * sem delete function
 * param: sem --- struct adress.
 * return: none
 ****************************************************/
void util_sem_delete(util_sem_t *sem);

/*****************************************************
 * sem take function
 * param: sem --- struct adress.
 * param: timeout --- sem take timeout, ms
 * return: int32 --- util_result_t
 ****************************************************/
int32_t util_sem_take(util_sem_t *sem, int32_t timeout);

/*****************************************************
 * sem give function
 * param: sem --- struct adress.
 * return: int32 --- util_result_t
 ****************************************************/
int32_t util_sem_give(util_sem_t * sem);

/*****************************************************
 * sem reset function
 * param: sem --- struct adress.
 * return: int32 --- util_result_t
 ****************************************************/
int32_t util_sem_reset(util_sem_t *sem);

/*****************************************************
 * msg sem create function
 * return: util_sem_t *---struct adress
 ****************************************************/
util_sem_t * util_msg_sem_create(void);

#endif
