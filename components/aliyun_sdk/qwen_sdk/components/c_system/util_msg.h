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

#ifndef _UTIL_MSG_H_
#define _UTIL_MSG_H_

#include "c_utils.h"

typedef bool (* msg_match_func)(void *p_queue_msg, void *p_match);
typedef void (* msg_free_func)(void *p_msg);
typedef void (* msg_callback)(void *p_msg);
// typedef int32_t (* msg_timeout_callback)(int32_t timeout);

int32_t util_msg_init(int32_t task_timeout);

int32_t util_msg_queue_post_remove(void *p_match);
int32_t util_msg_queue_post_delayed(void *p_msg, int32_t timeout);
int32_t util_msg_queue_post(void *p_msg);
int32_t util_msg_queue_update_delayed(void *p_msg, int32_t timeout);

int32_t util_msg_register_match_func(msg_match_func match_func);
int32_t util_msg_register_free_func(msg_free_func free_func);
int32_t util_msg_register_callback(msg_callback callback);
// int32_t util_msg_register_timeout_callback(msg_timeout_callback timeout_callback);

#endif
