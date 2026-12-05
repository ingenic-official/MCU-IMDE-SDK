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

#ifndef _C_WEBSOCKET_TASK_H_
#define _C_WEBSOCKET_TASK_H_

#include "c_api_mbedtls.h"

#include "c_utils.h"
#include "hal_util_task.h"

enum {
    WS_STATE_DISCONNECT,
    WS_STATE_CONNECTING,
    WS_STATE_CONNECTED,
    WS_STATE_WANT_DISCONNECT,
};

enum {
    WS_EVENT_INIT,
    WS_EVENT_CONNECTED,
    WS_EVENT_DATA_PREPARE,
    WS_EVENT_DATA_RECV,
    WS_EVENT_DISCONNECTED,
    WS_EVENT_DEINIT,
};

// 耗时的业务逻辑需要异步处理，在event里处理耗时业务可能导致通信异常阻塞
typedef int32_t(*ws_event_callback)(void *wss, uint32_t event, void *param);

typedef struct _websocket_info_t {
    // 下列参数需要在初始化前配置
    char *tag;
    char *host;
    char *port;
    char *api;
    char *ca_data;
    char *update_header;
    uint32_t req_buf_size;
    uint32_t rsp_buf_size;
    ws_event_callback event_cb;

    util_mutex_t *mutex;
    uint8_t ws_state;

    mbedtls_client_info_t client;
    uint8_t *req_buf;
    uint8_t *rsp_buf;
    uint32_t recv_size;
    uint8_t opcode;
    uint8_t task_runing;
    util_task_t *task_send;
    util_task_t *task_recv;

    uint8_t *wss_recv_buf;
    uint32_t wss_recv_data_size;

    int64_t heartbeat_time;
    // uint8_t send_busy;
} websocket_info_t;
//__attribute__((packed))

uint32_t c_websocket_frame_package(uint8_t *buf, uint32_t buf_size, uint8_t opcode, uint8_t *data, uint32_t data_size);

int32_t c_websocket_task_init(websocket_info_t *wss);
int32_t c_websocket_task_deinit(websocket_info_t *wss);
int32_t c_websocket_disconnect(websocket_info_t *wss);
// int32_t c_websocket_biz_register(websocket_info_t *wss, websocket_biz_func_t *biz);

#endif
