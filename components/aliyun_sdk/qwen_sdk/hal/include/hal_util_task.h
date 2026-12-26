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

#ifndef _HAL_UTIL_TASK_H_
#define _HAL_UTIL_TASK_H_

#include "c_utils.h"

#define C_UTIL_TASK_PRIO_BASE       16

/* task struct */
typedef struct _util_task_t {
    void *task_handle;
} util_task_t;

typedef void (*util_task_entry_func)(void *p1);

/*****************************************************
 * task create function
 * param: name --- task name, string format
 * param: prio --- priority
 * param: stack_size --- task stack size
 * param: entry --- task handler function
 * param: p1 --- task handler fucntion paramter1
 * return: util_task_t *---struct adress
 ****************************************************/
util_task_t * util_task_create(char *name, uint8_t prio, uint32_t stack_size, util_task_entry_func entry, void *p1);

/*****************************************************
 * task delete function
 * param: task --- struct adress
 * return: none
 ****************************************************/
void util_task_delete(util_task_t *task);

/*****************************************************
 * msg task create function
 * param: entry --- task handler function
 * param: p1 --- task handler fucntion paramter1
 * return: util_task_t *---struct adress
 ****************************************************/
util_task_t * util_msg_task_create(util_task_entry_func entry, void *p1);

// util_task_t *util_task_create_static(char *name, uint8_t prio, uint32_t stack_size, util_task_entry_func entry, void *p1, uint8_t *stack);

#endif
