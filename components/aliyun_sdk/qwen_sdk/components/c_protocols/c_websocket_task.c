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
#include "mbedtls/base64.h"
#include "mbedtls/sha1.h"

// static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;
extern uint8_t _log_level;

#define WEBSOCKET_HEARTBEAT_DELAY_DETECT    0

#define WEBSOCKET_MAGIC_STRING          "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"

#define WEBSOCKET_RECV_TASK_PRIORITY    (C_UTIL_TASK_PRIO_BASE + 3)
#define WEBSOCKET_SEND_TASK_PRIORITY    (C_UTIL_TASK_PRIO_BASE + 3)
#define WEBSOCKET_STACK_SIZE            (8 * 1024)

// #define WEBSOCKET_RECV_BUF_SIZE     (32 * 1024 + 1)
#define WEBSOCKET_RECV_BUF_SIZE         (wss->rsp_buf_size + 1)

#define WEBSOCKET_HEARTBEAT_TIME_MS     (10000)
#define WEBSOCKET_HEARTBEAT_STRING      "{ping}"

#if WEBSOCKET_HEARTBEAT_DELAY_DETECT
// 通过心跳包进行网络测试所用变量
static int32_t _hb_pre_time = 0;     // 测量心跳包发送时的时间戳
static uint8_t _heartbeat_state = 0; // 心跳包是否发送，保证心跳包发送和接收成对出现
#endif

static void _gen_wss_str(char *req, char *host, char *api, char *sec_websocket_key, char *update_header)
{
    uint16_t offset = 0;

    UTIL_LOG_D("host [%s][%s]", host, api);

    offset += sprintf(req + offset, "GET %s HTTP/1.1\r\n", api);
    offset += sprintf(req + offset, "Host: %s\r\n", host);
    offset += sprintf(req + offset, "Upgrade: websocket\r\n");
    offset += sprintf(req + offset, "Connection: Upgrade\r\n");
    offset += sprintf(req + offset, "Sec-WebSocket-Key: %s\r\n", sec_websocket_key);
    offset += sprintf(req + offset, "Sec-WebSocket-Version: 13\r\n");
    if (update_header) {
        offset += sprintf(req + offset, "%s", update_header);
    }
    offset += sprintf(req + offset, "\r\n");
    req[offset] = '\0';
}

uint32_t c_websocket_frame_package(uint8_t *buf, uint32_t buf_size, uint8_t opcode, uint8_t *data, uint32_t data_size)
{
    uint8_t header[14];
    bool mask = true;
    const uint8_t mask_key[4] = {0x12, 0x34, 0x56, 0x78};
    const uint32_t headlen = 2 + (data_size >= 126 ? 2 : 0) + (data_size >= 65536 ? 6 : 0) + (mask ? 4 : 0);

    if (buf == NULL || buf_size == 0 || data == NULL || data_size == 0) {
        UTIL_LOG_E("invalid param");
        return 0;
    }

    if (headlen + data_size > buf_size) {
        UTIL_LOG_E("data too big");
        return 0;
    }

    header[0] = 0x80 | opcode;
    if (data_size < 126) {
        header[1] = (data_size & 0xff) | (mask ? 0x80 : 0);
        if (mask) {
            memcpy(header + 2, mask_key, 4);
        }
    } else if (data_size < 65536) {
        header[1] = 126 | (mask ? 0x80 : 0);
        header[2] = (data_size >> 8) & 0xff;
        header[3] = data_size & 0xff;
        if (mask) {
            memcpy(header + 4, mask_key, 4);
        }
    } else {
        // UTIL_LOG_E("data_size too big");
        // return 0;
        header[1] = 127 | (mask ? 0x80 : 0);
        header[2] = ((uint64_t)data_size >> 56) & 0xff;
        header[3] = ((uint64_t)data_size >> 48) & 0xff;
        header[4] = ((uint64_t)data_size >> 40) & 0xff;
        header[5] = ((uint64_t)data_size >> 32) & 0xff;
        header[6] = ((uint64_t)data_size >> 24) & 0xff;
        header[7] = ((uint64_t)data_size >> 16) & 0xff;
        header[8] = ((uint64_t)data_size >> 8) & 0xff;
        header[9] = (uint64_t)data_size & 0xff;
        if (mask) {
            memcpy(header + 10, mask_key, 4);
        }
    }

    memcpy(buf, header, headlen);

    if (mask) {
        for (uint32_t i = 0; i < data_size; i++) {
            buf[headlen + i] = data[i] ^ mask_key[i & 0x3];
        }
    } else {
        memcpy(buf + headlen, data, data_size);
    }

    return headlen + data_size;
}

static uint8_t *_websocket_frame_unpackage(uint8_t *buf, uint32_t buf_size, uint32_t *analyze_size, uint8_t *opcode)
{
    // bool mask;
    // uint8_t mask_key[4];
    uint32_t headlen;

    if (buf == NULL || buf_size == 0 || analyze_size == NULL || opcode == NULL) {
        UTIL_LOG_E("invalid param");
        return NULL;
    }

    if ((buf[0] & 0x70) != 0) {
        UTIL_LOG_E("rev is not 0, buf_size %d", buf_size);
        // return NULL;
        UTIL_LOG_H("buf", buf, 16);
    }

    // UTIL_LOG_H("recv data raw", buf, 8);
    if ((buf[0] & 0x80) == 0) {
        *analyze_size = 0;
        UTIL_LOG_E("unsupported FIN, buf_size %d", buf_size);
        UTIL_LOG_H("buf", buf, 16);
        return NULL;
    }
    *opcode = buf[0] & 0x0f;

    // mask = buf[1] >> 7;
    // UTIL_LOG_D("mask %d", mask);
    if ((buf[1] & 0x7F) == 126) {
        *analyze_size = buf[2] << 8 | buf[3];
        // headlen = 2 + 2 + (mask ? 4 : 0);
        headlen = 4;
    } else if ((buf[1] & 0x7F) == 127) {
        UTIL_LOG_E("unsupported data size");
        *analyze_size = 0;
        return NULL;
    } else {
        *analyze_size = (buf[1] & 0x7F);
        // headlen = 2 + (mask ? 4 : 0);
        headlen = 2;
    }
    // if (mask) {
    //     memcpy(mask_key, buf + headlen, 4);
    //     headlen += 4;
    //     for (uint32_t i = 0; i < buf_size - headlen; i++) {
    //         buf[headlen + i] ^= mask_key[i & 0x3];
    //     }
    // }
    // UTIL_LOG_D("headlen %d", headlen);

    return buf + headlen;
}

static int32_t _websocket_init(websocket_info_t *wss)
{
    int32_t err;

    UTIL_LOG_D("create mutex");
    wss->mutex = util_mutex_create();
    UTIL_NULL_CHECK(wss->mutex, UTIL_ERR_NO_MEMORY);
    wss->ws_state = WS_STATE_DISCONNECT;

    wss->req_buf = util_malloc(wss->req_buf_size);
    wss->rsp_buf = util_malloc(wss->rsp_buf_size);
    wss->wss_recv_buf = util_malloc(WEBSOCKET_RECV_BUF_SIZE);

    if (wss->req_buf == NULL || wss->rsp_buf == NULL || wss->wss_recv_buf == NULL) {
        UTIL_LOG_E("malloc failed %p %p %p", wss->req_buf, wss->rsp_buf, wss->wss_recv_buf);
        if (wss->req_buf) {
            util_free(wss->req_buf);
        }
        if (wss->rsp_buf) {
            util_free(wss->rsp_buf);
        }
        if (wss->wss_recv_buf) {
            util_free(wss->wss_recv_buf);
        }
        return UTIL_ERR_NO_MEMORY;
    }
    wss->wss_recv_data_size = 0;

    UTIL_LOG_I("mbedtls init");
    wss->client.ca_data = wss->ca_data;
    err = mbedtls_init_client(&wss->client, wss->host);
    if (err) {
        UTIL_LOG_E("mbedtls_init_client failed, err: %d", err);
        return UTIL_ERR_FAIL;
    }

    UTIL_LOG_I("done");
    return UTIL_SUCCESS;
}

static void _websocket_set_state(websocket_info_t *wss, uint8_t state)
{
    util_mutex_lock(wss->mutex, MUTEX_WAIT_FOREVER);
    wss->ws_state = state;
    util_mutex_unlock(wss->mutex);
}

static int32_t _websocket_connect(websocket_info_t *wss)
{
    int32_t err;

    uint16_t i = 0;
    uint32_t random[4];
    char sec_websocket_key[61];
    uint32_t recv_size;
    size_t o_len;
    uint8_t sha1[20];
    char sec_websocket_accept[29];

    if (wss->ws_state == WS_STATE_CONNECTING) {
        UTIL_LOG_D("already connecting");
        return UTIL_ERR_BUSY;
    } else if (wss->ws_state == WS_STATE_CONNECTED) {
        UTIL_LOG_D("already connected");
        return UTIL_SUCCESS;
    } else if (wss->ws_state == WS_STATE_WANT_DISCONNECT) {
        UTIL_LOG_D("disconnect first");
        return UTIL_ERR_BUSY;
    }

    _websocket_set_state(wss, WS_STATE_CONNECTING);

    err = mbedtls_connect(&wss->client, wss->host, wss->port);
    if (err) {
        UTIL_LOG_E("connect err %d", err);
        _websocket_set_state(wss, WS_STATE_DISCONNECT);
        return UTIL_ERR_FAIL;
    }

    UTIL_LOG_I("wss update");
    srand((unsigned int)util_get_timestamp());
    for (i = 0; i < 4; i++) {
        random[i] = rand();
        // UTIL_LOG_D("random[%d] = %08x", i, random[i]);
    }
    // 进行Base64编码
    mbedtls_base64_encode((unsigned char *)sec_websocket_key, sizeof(sec_websocket_key), &o_len, (const unsigned char *)random, 16);
    sec_websocket_key[24] = '\0';
    // UTIL_LOG_D("sec_websocket_key[%s]", sec_websocket_key);
    _gen_wss_str((char *)wss->req_buf, wss->host, wss->api, sec_websocket_key, wss->update_header);
    UTIL_LOG_I("request[" PRI_SIZET "][%s]", strlen((char *)wss->req_buf), (char *)wss->req_buf);
    mbedtls_send_request(wss->client.ssl, wss->req_buf, strlen((char *)wss->req_buf), &err);
    if (err) {
        _websocket_set_state(wss, WS_STATE_DISCONNECT);
        return UTIL_ERR_FAIL;
    }

    UTIL_LOG_I("Reading response...");
    memset(wss->rsp_buf, 0, wss->rsp_buf_size);
    recv_size = mbedtls_recv_response(wss->client.ssl, wss->rsp_buf, wss->rsp_buf_size - 1, &err);
    UTIL_LOG_I("response[%s][%d][%s]", wss->tag, recv_size, (char *)wss->rsp_buf);
    // UTIL_LOG_D("response[%s][%d]", wss->tag, recv_size);
    // 拼接字串
    memcpy(sec_websocket_key + 24, WEBSOCKET_MAGIC_STRING, 36);
    sec_websocket_key[60] = '\0';
    // 计算 SHA-1 哈希
    mbedtls_sha1((const unsigned char *)sec_websocket_key, 60, sha1);
    // 进行Base64编码
    mbedtls_base64_encode((unsigned char *)sec_websocket_accept, sizeof(sec_websocket_accept), &o_len, (const unsigned char *)sha1, 20);
    // UTIL_LOG_D("Base64[%s]", sec_websocket_accept);

    char *recv_accept = strstr((char *)wss->rsp_buf, "sec-websocket-accept: ");
    if (recv_accept == NULL) {
        recv_accept = strstr((char *)wss->rsp_buf, "Sec-WebSocket-Accept:");
    }
    UTIL_LOG_D("Accept [%s]/[%s]", recv_accept + 22, sec_websocket_accept);
    if (recv_accept == NULL || strncmp(recv_accept + 22, sec_websocket_accept, o_len) != 0) {
        UTIL_LOG_E("accept mismatch");
        // mbedtls_deinit_client(&wss->client);
        _websocket_set_state(wss, WS_STATE_DISCONNECT);
        return UTIL_ERR_FAIL;
    }

    if (wss->event_cb) {
        wss->event_cb(wss, WS_EVENT_CONNECTED, NULL);
    }

    _websocket_set_state(wss, WS_STATE_CONNECTED);
    UTIL_LOG_I("[%s]done", wss->tag);

    return UTIL_SUCCESS;
}

static int32_t _websocket_deinit(websocket_info_t *wss)
{
    wss->task_runing = 0;
    while (1) {
        if (wss->task_recv == NULL && wss->task_recv == NULL) {
            if (wss->mutex) {
                util_mutex_delete(wss->mutex);
                wss->mutex = NULL;
            }
            if (wss->req_buf) {
                util_free(wss->req_buf);
                wss->req_buf = NULL;
            }
            if (wss->rsp_buf) {
                util_free(wss->rsp_buf);
                wss->rsp_buf = NULL;
            }
            if (wss->wss_recv_buf) {
                util_free(wss->wss_recv_buf);
                wss->wss_recv_buf = NULL;
            }
            mbedtls_deinit_client(&wss->client);

            if (wss->event_cb) {
                wss->event_cb(wss, WS_EVENT_DEINIT, NULL);
            }

            UTIL_LOG_D("done");
            break;
        }
        else {
            // UTIL_LOG_D("wait all task exit");
            util_msleep(10);
        }
    }

    return UTIL_SUCCESS;
}

static int32_t _websocket_send_heartbeat(websocket_info_t *wss)
{
    uint8_t hb_data[64];
    uint32_t send_size;
    char *hb_str;
    int32_t err;

    // 16字节为socket数据包头最大长度
    hb_str = (char *)hb_data + 16;
    memcpy(hb_str, WEBSOCKET_HEARTBEAT_STRING, strlen(WEBSOCKET_HEARTBEAT_STRING));
    send_size = c_websocket_frame_package(hb_data, sizeof(hb_data) - 1, WEBSOCKET_OPCODE_PING,
                                        (uint8_t *)hb_str, strlen(WEBSOCKET_HEARTBEAT_STRING));

    mbedtls_send_request(wss->client.ssl, hb_data, send_size, &err);

    // UTIL_LOG_D("[%s]send heartbeat", wss->tag);

    return UTIL_SUCCESS;
}

int32_t c_websocket_disconnect(websocket_info_t *wss)
{
    UTIL_LOG_D("[%s]check %d", wss->tag, wss->ws_state);
    if (wss->ws_state == WS_STATE_CONNECTED) {
        _websocket_set_state(wss, WS_STATE_WANT_DISCONNECT);
    }

    UTIL_LOG_I("[%s]done %d", wss->tag, wss->ws_state);
    return UTIL_SUCCESS;
}

static int32_t _wss_disconnect_active(websocket_info_t *wss)
{
    // while (wss->send_busy) {
    //     util_msleep(1);
    //     UTIL_LOG_D("wait send free");
    // }
    UTIL_LOG_D("[%s]disconnect", wss->tag);
    wss->task_runing = 0;
    mbedtls_disconnect(&wss->client);
    UTIL_LOG_D("[%s]disconnect done", wss->tag);
    if (wss->event_cb) {
        wss->event_cb(wss, WS_EVENT_DISCONNECTED, NULL);
    }
    UTIL_LOG_D("[%s]event_cb done", wss->tag);

    wss->ws_state = WS_STATE_DISCONNECT;

    return UTIL_SUCCESS;
}

static void _websocket_task_send(void *param)
{
    websocket_info_t *wss = param;
    int32_t err = 0;
    int64_t cur_time;
    // util_list_node_t *node;

    // UTIL_LOG_D("tag %s", wss->tag);
    while (wss->task_runing) {
        if (wss->ws_state == WS_STATE_WANT_DISCONNECT) {
            _wss_disconnect_active(wss);
            util_msleep(500);
            break;
        } else if (wss->ws_state != WS_STATE_CONNECTED) {
            // 当wss不是连接状态不做发送处理
            util_msleep(10);
            continue;
        }

        // wss->send_busy = 1;
        // 发送心跳包
        cur_time = util_now_ms();
        // UTIL_LOG_D("time %" PRId64 "/%" PRId64, cur_time, heartbeat_time);
        if (cur_time -  wss->heartbeat_time > WEBSOCKET_HEARTBEAT_TIME_MS) {
            wss->heartbeat_time = cur_time;
#if WEBSOCKET_HEARTBEAT_DELAY_DETECT
            if (_heartbeat_state == 0) {
                _hb_pre_time = util_now_ms();
                _heartbeat_state = 1;
            }
#endif
            _websocket_send_heartbeat(wss);
        }

        uint32_t send_size = 0;
        if (wss->event_cb) {
            wss->event_cb(wss, WS_EVENT_DATA_PREPARE, &send_size);
        }

        if (send_size) {
            // UTIL_LOG_D("[%s]send_size %d", wss->tag, send_size);
            mbedtls_send_request(wss->client.ssl, wss->req_buf, send_size, &err);
            if (err) {
                UTIL_LOG_E("send err -0x%04x, reconnect", (uint32_t)-err);
                c_websocket_disconnect(wss);
            }
        }
        // wss->send_busy = 0;
        util_msleep(1);
    }

    util_task_t *del_task = wss->task_send;
    wss->task_send = NULL;
    UTIL_LOG_W("%s exit", wss->tag);
    _websocket_deinit(wss);
    util_task_delete(del_task);
    UTIL_LOG_W("%s exit done", wss->tag);
}

// 返回1直接进入下一次循环，返回0继续直接后续的业务逻辑
static uint8_t _websocket_wss_state_check(websocket_info_t *wss)
{
    // 首先检查wss连接状态
    switch (wss->ws_state) {
        case WS_STATE_DISCONNECT:
        {
            UTIL_LOG_D("[%s]goto _websocket_connect", wss->tag);
            _websocket_connect(wss);
            return 1;
        }
        case WS_STATE_CONNECTING:
        {
            UTIL_LOG_D("connecting");
            util_msleep(500);
            return 1;
        }
        case WS_STATE_CONNECTED:
            return 0;
        case WS_STATE_WANT_DISCONNECT:
            // 由send线程来负责disconnect
            // _wss_disconnect_active(wss);
            util_msleep(100);
            return 1;
        default:
            UTIL_LOG_E("unknown state %d", wss->ws_state);
            return 1;
    }
}

static void _websocket_task_recv(void *param)
{
    websocket_info_t *wss = param;
    uint32_t recv_data_size;
    int32_t err = 0;
    uint32_t delay_time = 0;

    while (wss->task_runing) {
        // 首先检查wss连接状态
        if (_websocket_wss_state_check(wss)) {
            util_msleep(100);
            continue;
        }

        recv_data_size = mbedtls_recv_response(wss->client.ssl, wss->wss_recv_buf + wss->wss_recv_data_size,
                                            WEBSOCKET_RECV_BUF_SIZE - wss->wss_recv_data_size - 1, &err);
        // wss->recv_size = mbedtls_recv_response(wss->client.ssl, wss->rsp_buf, wss->rsp_buf_size - 1, &err);
        // UTIL_LOG_I("[%s]recv %d", wss->tag, recv_data_size);
        if (recv_data_size) {
            uint8_t *analyze_data;
            uint32_t analyze_size;
            uint8_t header_size;

            // UTIL_LOG_D("[%s]Reading data, offset %d, recv %d", wss->tag, wss->wss_recv_data_size, recv_data_size);
            if (recv_data_size > WEBSOCKET_RECV_BUF_SIZE - wss->wss_recv_data_size - 1) {
                UTIL_LOG_E("!!!>>>recv_data_size err %d", recv_data_size);
                continue;
            }
            wss->wss_recv_data_size += recv_data_size;
            while (1) {
                analyze_data = _websocket_frame_unpackage(wss->wss_recv_buf, wss->wss_recv_data_size, &analyze_size, &wss->opcode);
                if (analyze_data == NULL) {
                    // 继续接收，不断开连接
                    // err = UTIL_ERR_UNEXPECT;
                    err = UTIL_SUCCESS;
                    continue;
                }

                header_size = analyze_data - wss->wss_recv_buf;

                if (analyze_size > wss->wss_recv_data_size - header_size) {
                    UTIL_LOG_D("wait more data, %d %d %d", analyze_size, wss->wss_recv_data_size, header_size);
                    break;
                }
                if (analyze_size == 0) {
                    wss->wss_recv_data_size -= recv_data_size;
                    UTIL_LOG_W("analyze_size 0, drop recv data");
                    break;
                }

                if (wss->ws_state == WS_STATE_WANT_DISCONNECT) {
                    UTIL_LOG_W("want disconnect");
                    break;
                } else if (wss->opcode == WEBSOCKET_OPCODE_DISCONNECT) {
                    UTIL_LOG_W("disconnect");
                    _websocket_set_state(wss, WS_STATE_WANT_DISCONNECT);
                    break;
                } else if (wss->opcode == WEBSOCKET_OPCODE_PONG) {
#if WEBSOCKET_HEARTBEAT_DELAY_DETECT
                    if (_heartbeat_state == 1) {
                        int32_t _cur_time = util_now_ms();
                        _heartbeat_state = 0;
                        UTIL_LOG_I("Measured by heartbeat, network delay delta %d ms", _cur_time - _hb_pre_time);
                    }
#endif
                        // recv hb response, do nothing
                        // UTIL_LOG_I("recv ping pong");
                } else {
                    // 完整收到websocket数据包
                    memset(wss->rsp_buf, 0, wss->rsp_buf_size);
                    memcpy(wss->rsp_buf, analyze_data, analyze_size);
                    wss->recv_size = analyze_size;
                    UTIL_LOG_D("[%s]recv data[%d]", wss->tag, wss->recv_size);
                    // UTIL_LOG_D("[%s]recv data[%d][%s]", wss->tag, wss->recv_size, wss->rsp_buf);
                    // UTIL_LOG_H("recv data", wss->rsp_buf, (int)wss->recv_size);

                    if (wss->event_cb) {
                        delay_time = 0;
                        wss->event_cb(wss, WS_EVENT_DATA_RECV, &delay_time);
                    }
                }

                if (wss->wss_recv_data_size && wss->wss_recv_data_size >= analyze_size + header_size) {
                    wss->wss_recv_data_size -= analyze_size + header_size;
                    if (wss->wss_recv_data_size) {
                        memmove(wss->wss_recv_buf, analyze_data + analyze_size, wss->wss_recv_data_size);
                    } else {
                        break;
                    }
                } else {
                    UTIL_LOG_D("wss_recv_data_size reset by other task, %d", wss->wss_recv_data_size);
                    wss->wss_recv_data_size = 0;
                    err = 0;
                    break;
                }
            }
        }

        if (err && err != MBEDTLS_ERR_SSL_TIMEOUT) {
            /* TLS already logs the peer's close notification. */
            if (err != MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) {
                UTIL_LOG_E("[%s]recv err -0x%x", wss->tag, -err);
            }
            // c_websocket_disconnect(wss);
        } else {
            if (delay_time) {
                util_msleep(delay_time);
            } else {
                util_msleep(1);
            }
        }
    }

    util_task_t *del_task = wss->task_recv;
    wss->task_recv = NULL;
    UTIL_LOG_W("%s exit", wss->tag);
    // _websocket_deinit(wss); // send线程释放，不要重复释放
    util_task_delete(del_task);
    UTIL_LOG_W("%s exit done", wss->tag);
}

int32_t c_websocket_task_init(websocket_info_t *wss)
{
    char task_name[20];
    int32_t err;

    err = _websocket_init(wss);
    if (err) {
        UTIL_LOG_E("Failed to init websocket client");
        return UTIL_ERR_INIT_FAIL;
    }
    
    wss->task_runing = 1;
    snprintf(task_name, sizeof(task_name), "ws_send_%s", wss->tag);
    wss->task_send = util_task_create(task_name, WEBSOCKET_SEND_TASK_PRIORITY, WEBSOCKET_STACK_SIZE, _websocket_task_send, wss);
    UTIL_LOG_I("[%s] send task [%p]", task_name, wss->task_send);
    snprintf(task_name, sizeof(task_name), "ws_recv_%s", wss->tag);
    wss->task_recv = util_task_create(task_name, WEBSOCKET_RECV_TASK_PRIORITY, WEBSOCKET_STACK_SIZE, _websocket_task_recv, wss);
    UTIL_LOG_I("[%s] recv task [%p]", task_name, wss->task_recv);

    if (wss->task_send == NULL || wss->task_recv == NULL) {
        c_websocket_task_deinit(wss);
        UTIL_LOG_E("task create failed");
        return UTIL_ERR_INIT_FAIL;
    }

    if (wss->event_cb) {
        wss->event_cb(wss, WS_EVENT_INIT, (void *)(intptr_t)err);
    }

    return UTIL_SUCCESS;
}

int32_t c_websocket_task_deinit(websocket_info_t *wss)
{
    wss->task_runing = 0;

    return UTIL_SUCCESS;
}
