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

#ifndef _C_HTTPS_TASK_H_
#define _C_HTTPS_TASK_H_

#include "c_utils.h"
#include "hal_util_task.h"

#define C_HTTPS_DEFAULT_HEADER  ("Accept: */*\r\nContent-Type: application/json\r\n")

enum {
    C_HTTPS_STATE_NO_INIT,
    C_HTTPS_STATE_READY,
};

// 当函数返回1时继续接收数据，当函数返回0时停止接收数据
typedef uint8_t (*https_response_handle)(void *req, uint8_t *rsp, uint32_t rsp_len);

typedef struct _https_task_info_t {
    char *name;
    uint8_t req_work;
    uint32_t rsp_data_size;
    uint8_t *rsp_data;
    util_task_t* task;
    uint8_t task_work;
    util_list_t* req_list;
} https_task_info_t;

typedef struct _https_req_t {
    https_response_handle async_cb;
    char *host;
    char *port;
    char *ca_data;
    void *user_data;
    char request[];
} __attribute__((packed)) https_req_t;

https_task_info_t *c_https_task_create(char *name);
int32_t c_https_task_destroy(https_task_info_t *task_info);
int32_t c_https_gen_req(char *req_str, char *type, char *api, char *host, char *header, char *body);
int32_t c_https_request(https_task_info_t *task_info, https_req_t *req);
uint8_t c_https_state(https_task_info_t *task_info);
int32_t c_https_reset(https_task_info_t *task_info);

#endif
