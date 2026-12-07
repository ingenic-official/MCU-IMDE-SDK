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

#include "c_protocols.h"

#include "mbedtls/platform.h"
#include "mbedtls/net_sockets.h"
#include "mbedtls/ssl.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/error.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#define HTTPS_TASK_NAME_SIZE_MAX    (16)
#define HTTPS_TASK_RSP_DATA_SIZE    (1024 * 4)
#define HTTPS_TASK_REQ_DATA_SIZE    (1024 * 4)

#define HTTPS_TASK_PRIORITY     (C_UTIL_TASK_PRIO_BASE + 1)
#define HTTPS_STACK_SIZE        (6 * 1024)
#define HTTPS_LIST_MAX_COUNT    (100)

// static uint8_t _https_runing = 0;
// static uint8_t _https_work = 0;
// static util_task_t *_http_task = NULL;
// static util_list_t *_https_list = NULL;
// static char _response_buf[1048 * 2];

static int32_t _https_task_deinit(https_task_info_t* task_info)
{
    if (task_info) {
        task_info->req_work = 0;
        if (task_info->rsp_data) {
            util_free(task_info->rsp_data);
            task_info->rsp_data = NULL;
        }

        if (task_info->req_list) {
            util_list_destroy(task_info->req_list);
            task_info->req_list = NULL;
        }

        if (task_info->name) {
            util_free(task_info->name);
            task_info->name = NULL;
        }

        util_task_t* _task = NULL;
        if (task_info->task) {
            _task = task_info->task;
            task_info->task = NULL;
        }

        util_free(task_info);
        if (_task) {
            util_task_delete(_task);
        }
    }

    UTIL_LOG_I("done");
    return UTIL_SUCCESS;
}

static int32_t _https_request(https_task_info_t *task_info)
{
    https_req_t *req;
    mbedtls_client_info_t https;
    int32_t err;

    req = task_info->req_list->head->data;
    https.ca_data = req->ca_data;

    err = mbedtls_init_client(&https, req->host);
    if (err) {
        UTIL_LOG_E("mbedtls_init_client failed, err: %d", err);
        return UTIL_ERR_INIT_FAIL;
    }

    err = mbedtls_connect(&https, req->host, req->port);
    if (err) {
        UTIL_LOG_E("mbedtls_connect failed, err: %d", err);
        mbedtls_deinit_client(&https);
        return UTIL_ERR_UNEXPECT;
    }

    UTIL_LOG_D("Writing HTTPS request...");
    // UTIL_LOG_D("request [%s]", req->request);
    UTIL_LOG_D("request [%.*s]",  HTTPS_TASK_REQ_DATA_SIZE, req->request);
    mbedtls_send_request(https.ssl, (uint8_t *)req->request, strlen(req->request), &err);
    if (err) {
        mbedtls_deinit_client(&https);
        return UTIL_ERR_UNEXPECT;
    }
    task_info->req_work = 1;

    UTIL_LOG_D("Reading HTTPS response...");
    // uint8_t recv_count = 0;
    err = UTIL_SUCCESS;
    do {
        uint32_t recv_size = 0;

        if (task_info->req_work == 0) {
            break;
        }

        // UTIL_LOG_D("%p %d", task_info->rsp_data, task_info->rsp_data_size);
        memset(task_info->rsp_data, 0, task_info->rsp_data_size);
        recv_size = mbedtls_recv_response(https.ssl, task_info->rsp_data, task_info->rsp_data_size, &err);
        if (recv_size == 0) {
            task_info->req_work = 0;
            break;
        }

        // UTIL_LOG_D("recv %d", recv_size);
        // task_info->rsp_data[recv_size] = '\0';
        // UTIL_LOG_D("recv[%s]", task_info->rsp_data);
        if (req->async_cb) {
            if (req->async_cb(req, task_info->rsp_data, recv_size)) {
                continue;
            } else {
                UTIL_LOG_D("https end");
                break;
            }
        } else {
            UTIL_LOG_W("no async_cb");
            err = UTIL_ERR_UNSUPPORT;
            break;
        }
    } while(task_info->task_work);

    mbedtls_deinit_client(&https);
    return err;
    // UTIL_LOG_D("Minimum free heap size: %d bytes\n", esp_get_minimum_free_heap_size());
}

static int32_t _http_request(https_task_info_t *task_info)
{
    https_req_t *req;
    mbedtls_net_context server_fd;
    int32_t send_size;
    int32_t err;

    req = task_info->req_list->head->data;

    mbedtls_net_init(&server_fd);

    UTIL_LOG_D("Connecting to %s:%s...", req->host, req->port);
    err = mbedtls_net_connect(&server_fd, req->host, req->port, MBEDTLS_NET_PROTO_TCP);
    if (err) {
        UTIL_LOG_E("mbedtls_net_connect failed, err: %d", err);
        err = UTIL_ERR_UNEXPECT;
        goto exit;
    }

    UTIL_LOG_D("Writing HTTP request...");
    // UTIL_LOG_D("request [%s]", req->request);
    UTIL_LOG_D("request [%.*s]",  HTTPS_TASK_REQ_DATA_SIZE, req->request);
    send_size = mbedtls_net_send(&server_fd, (uint8_t *)req->request, strlen(req->request));
    if (send_size < 0) {
        UTIL_LOG_E("send request err [%d]",  err);
        err = UTIL_ERR_UNEXPECT;
        goto exit;
    }
    task_info->req_work = 1;

    UTIL_LOG_D("Reading HTTP response...");
    // uint8_t recv_count = 0;
    err = UTIL_SUCCESS;
    do {
        int32_t recv_size = 0;

        if (task_info->req_work == 0) {
            break;
        }

        // UTIL_LOG_D("%p %d", task_info->rsp_data, task_info->rsp_data_size);
        memset(task_info->rsp_data, 0, task_info->rsp_data_size);
        recv_size = mbedtls_net_recv(&server_fd, task_info->rsp_data, task_info->rsp_data_size);
        if (recv_size == 0) {
            task_info->req_work = 0;
            break;
        } else if (recv_size < 0) {
            UTIL_LOG_E("mbedtls_net_recv error");
            task_info->req_work = 0;
            err = UTIL_ERR_UNEXPECT;
            break;
        }

        // UTIL_LOG_D("recv %d", recv_size);
        // task_info->rsp_data[recv_size] = '\0';
        // UTIL_LOG_D("recv[%s]", task_info->rsp_data);
        if (req->async_cb) {
            if (req->async_cb(req, task_info->rsp_data, recv_size)) {
                continue;
            } else {
                UTIL_LOG_D("https end");
                break;
            }
        } else {
            UTIL_LOG_W("no async_cb");
            err = UTIL_ERR_UNSUPPORT;
            break;
        }
    } while(task_info->task_work);

exit:
    mbedtls_net_free(&server_fd);
    return err;
    // UTIL_LOG_D("Minimum free heap size: %d bytes\n", esp_get_minimum_free_heap_size());
}

static int32_t _mbedtls_request(https_task_info_t *task_info)
{
    https_req_t *req;
    
    if (task_info->req_list->head == NULL || task_info->req_list->head->data == NULL) {
        UTIL_LOG_E("[%s] task err", task_info->name);
        return UTIL_ERR_INVALID_PARAM;
    }
    req = task_info->req_list->head->data;

    if (req->ca_data) {
        return _https_request(task_info);
    } else {
        return _http_request(task_info);
    }
}

static void _https_task_entry(void *param)
{
    https_task_info_t *task_info = param;
    int32_t err;

    while (task_info->task_work) {
        // 确保req_list不为NULL再访问
        if (task_info->req_list && task_info->req_list->node_count) {
            UTIL_LOG_D("node_count %d", task_info->req_list->node_count);
            err = _mbedtls_request(task_info);
            UTIL_LOG_D("remove %p/%p", task_info->req_list, task_info->req_list->head ? task_info->req_list->head->data : NULL);
            // 修复空指针解引用问题
            if (task_info->req_list && task_info->req_list->head && task_info->req_list->head->data) {
                util_list_remove(task_info->req_list, task_info->req_list->head->data);
            }
            if (err) {
                UTIL_LOG_E("[%s] https err: %d", task_info->name, err);
                break;
            }
        } else {
            util_msleep(20);
        }
    }
    _https_task_deinit(task_info);
}
https_task_info_t *c_https_task_create(char *name)
{
    https_task_info_t *task_info;
    uint8_t name_size;
    
    task_info = util_malloc(sizeof(https_task_info_t));
    UTIL_NULL_CHECK(task_info, NULL);

    task_info->rsp_data_size = HTTPS_TASK_RSP_DATA_SIZE;
    task_info->rsp_data = util_malloc(task_info->rsp_data_size);
    if (task_info->rsp_data == NULL) {
        UTIL_LOG_E("malloc rsp data failed");
        c_https_task_destroy(task_info);
        return NULL;
    }
    UTIL_LOG_D("rsp_data: %p %d", task_info->rsp_data, task_info->rsp_data_size);

    name_size = min(HTTPS_TASK_NAME_SIZE_MAX, strlen(name));
    task_info->name = util_malloc(name_size + 1);
    if (task_info->name == NULL) {
        UTIL_LOG_E("malloc failed");
        c_https_task_destroy(task_info);
        return NULL;
    }
    memcpy(task_info->name, name, name_size);
    task_info->name[name_size] = '\0';

    task_info->req_list = util_list_init(HTTPS_LIST_MAX_COUNT);
    if (task_info->req_list == NULL) {
        UTIL_LOG_E("util_list_init failed");
        c_https_task_destroy(task_info);
        return NULL;
    }
    UTIL_LOG_D("task_info->req_list [%p]", task_info->req_list);

    task_info->req_work = 0;
    task_info->task_work = 1;
    task_info->task = util_task_create(task_info->name, HTTPS_TASK_PRIORITY, HTTPS_STACK_SIZE, _https_task_entry, task_info);
    UTIL_LOG_D("[%s] task %p", task_info->name, task_info);

    return task_info;
}

int32_t c_https_task_destroy(https_task_info_t *task_info)
{
    if (task_info) {
        // 标记任务线程应该退出
        task_info->task_work = 0;
        
        // 等待任务线程结束，确保它不再访问task_info
        // 等待足够长的时间确保任务线程已经退出
        util_msleep(200);
    }
    
    return UTIL_SUCCESS;
}

int32_t c_https_gen_req(char *req_str, char *type, char *api, char *host, char *header, char *body)
{
    uint16_t offset = 0;

    if (req_str == NULL || type == NULL || api == NULL || host == NULL) {
        UTIL_LOG_E("invalid param %p %p %p %p", req_str, type, api, host);
        return UTIL_ERR_INVALID_PARAM;
    }

    offset += sprintf(req_str + offset, "%s %s HTTP/1.1\r\n", type, api);
    offset += sprintf(req_str + offset, "Host: %s\r\n", host);

    if (header == NULL && body) {
        header = C_HTTPS_DEFAULT_HEADER;
    }
    if (header) {
        offset += sprintf(req_str + offset, "%s", header);
    }

    if (body) {
        sprintf(req_str + offset, "Content-Length: " PRI_SIZET "\r\n\r\n%s\r\n\r\n", strlen(body), body);
    } else {
        sprintf(req_str + offset, "\r\n");
    }

    return UTIL_SUCCESS;
}

int32_t c_https_request(https_task_info_t *task_info, https_req_t *req)
{
    if (task_info == NULL || task_info->task == NULL) {
        UTIL_LOG_E("no task");
        return UTIL_ERR_NO_INIT;
    }

    return util_list_add(task_info->req_list, req);
}

uint8_t c_https_state(https_task_info_t *task_info)
{
    if (task_info->task == NULL) {
        UTIL_LOG_W("[%s] no task", task_info->name);
        return C_HTTPS_STATE_NO_INIT;
    } else {
        return C_HTTPS_STATE_READY;
    }
}

int32_t c_https_reset(https_task_info_t *task_info)
{
    if (task_info == NULL || task_info->task_work == 0) {
        return UTIL_SUCCESS;
    }
    if (task_info->req_work) {
        task_info->req_work = 0;
    }
    while (task_info->req_list && task_info->req_list->head) {
        util_list_remove(task_info->req_list, task_info->req_list->head->data);
    }

    UTIL_LOG_D("done");
    return UTIL_SUCCESS;
}
