/**
 * @file im_net_ble_proto.c
 * @brief Parse, dispatch and reply on the framed BLE service protocol.
 *
 * One write carries one frame (8-byte header plus JSON body). The command id
 * selects a handler in a switch compiled for the capabilities enabled in this
 * build; every reply is framed the same way, echoing the request's command so
 * the phone can match it without a sequence field.
 */

#include "im_net_ble_proto.h"

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "im_ble.h"
#include "im_log.h"
#include "os/mutex.h"
#include "os/semaphore.h"
#include "os/thread.h"

#ifdef CONFIG_NET_BLE_WIFI_PROV
#include "im_net_ble_wifi_prov.h"
#endif

/*
 * Debug-only test switch: set to 1 to drop the 8-byte header on both sides.
 * A write is then taken as the JSON body of the provisioning command, and every
 * reply goes out as bare JSON text. Leave at 0 for production.
 */
#ifndef IM_NET_BLE_PROTO_RAW_TEST
#define IM_NET_BLE_PROTO_RAW_TEST 0
#endif

#if IM_NET_BLE_PROTO_RAW_TEST && !defined(CONFIG_NET_BLE_WIFI_PROV)
#error "IM_NET_BLE_PROTO_RAW_TEST needs CONFIG_NET_BLE_WIFI_PROV"
#endif

/* Reject pathological nesting before cJSON's recursive parser sees it. */
#define IM_NET_BLE_PROTO_MAX_DEPTH 16U

#if !IM_NET_BLE_PROTO_RAW_TEST
/*
 * Wire layout of the 8-byte header; the JSON body starts right after rsv.
 * Multi-byte fields stay little-endian on the wire, so they are read and
 * written through the LE helpers rather than by direct field assignment.
 */
typedef struct __attribute__((packed)) {
    uint16_t cmd;
    uint8_t ver;
    uint16_t len;
    uint8_t rsv[3];
} im_net_ble_proto_hdr_t;

_Static_assert(sizeof(im_net_ble_proto_hdr_t) == IM_NET_BLE_PROTO_HDR_LEN,
               "BLE proto header must be 8 bytes");
#endif

static DEFINE_MUTEX(g_net_ble_proto_lock);
#if !IM_NET_BLE_PROTO_RAW_TEST
/* Shared transmit frame: avoids a 512-byte stack buffer on the worker. */
static uint8_t g_net_ble_tx_frame[IM_NET_BLE_PROTO_MAX_FRAME];
#endif

/*
 * The driver delivers a write on its host task, where blocking on file I/O or
 * on the Wi-Fi service would stall the BLE stack. The callback therefore only
 * copies the frame here; the worker started by im_net_ble_proto_init() parses,
 * dispatches and replies. One write is one complete frame and the phone sends
 * one provisioning command at a time, so a shallow queue only has to absorb a
 * retry that arrives while the previous one is being handled.
 */
#define IM_NET_BLE_PROTO_QUEUE_DEPTH 4U
#define IM_NET_BLE_PROTO_WORKER_STACK (6U * 1024U)

typedef struct {
    uint16_t len;
    uint8_t data[IM_NET_BLE_PROTO_MAX_FRAME];
} im_net_ble_proto_job_t;

static im_net_ble_proto_job_t g_net_ble_proto_jobs[IM_NET_BLE_PROTO_QUEUE_DEPTH];
static unsigned int g_net_ble_proto_head;
static unsigned int g_net_ble_proto_tail;
static DEFINE_MUTEX(g_net_ble_proto_queue_lock);
/* Counting semaphore: one token per queued frame. */
static semaphore_t g_net_ble_proto_sem;
static thread_ptr_t g_net_ble_proto_thread;
static bool g_net_ble_proto_started;

#if !IM_NET_BLE_PROTO_RAW_TEST
static uint16_t im_net_ble_proto_get_le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static void im_net_ble_proto_put_le16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)(value & 0xFFU);
    p[1] = (uint8_t)(value >> 8);
}
#endif

static const char *im_net_ble_proto_error_msg(error_code_t code)
{
    switch (code) {
    case IM_OK:
        return "ok";
    case IM_ERR_INVALID_PARAM:
        return "invalid_param";
    case IM_ERR_NOT_READY:
        return "not_ready";
    case IM_ERR_TIMEOUT:
        return "timeout";
    case IM_ERR_BUSY:
        return "busy";
    case IM_ERR_NO_MEMORY:
        return "no_memory";
    case IM_ERR_NOT_FOUND:
        return "not_found";
    case IM_ERR_ALREADY_EXISTS:
        return "already_exists";
    case IM_ERR_UNSUPPORTED:
        return "unsupported";
    case IM_ERR_ALREADY_REGISTERED:
        return "already_registered";
    case IM_ERR_IO:
        return "io";
    case IM_ERR_INVALID_STATE:
        return "invalid_state";
    case IM_ERR_UNKNOWN:
    default:
        return "error";
    }
}

/**
 * Stamp the handler's result onto the response object.
 *
 * The handler owns the leading business fields (typically "status"). This layer
 * appends "code" and then "msg", detaching any "msg" the handler wrote and
 * re-adding it last, so every reply ends with the same pair in the same order:
 * business fields, then "code", then "msg". "code" always comes from the
 * handler's return value.
 */
static void im_net_ble_proto_set_result(cJSON *resp, error_code_t code)
{
    cJSON *msg = cJSON_DetachItemFromObjectCaseSensitive(resp, "msg");
    cJSON *stale = cJSON_DetachItemFromObjectCaseSensitive(resp, "code");

    cJSON_Delete(stale);
    cJSON_AddNumberToObject(resp, "code", (double)code);
    if (msg != NULL) {
        cJSON_AddItemToObject(resp, "msg", msg);
    } else {
        cJSON_AddStringToObject(resp, "msg", im_net_ble_proto_error_msg(code));
    }
}

/**
 * Run the handler that claims cmd. Returns false when no capability built into
 * this image handles the id; otherwise *ret holds the handler's result.
 */
static bool im_net_ble_proto_dispatch(uint16_t cmd, const cJSON *req, cJSON *resp,
                           error_code_t *ret)
{
    switch (cmd) {
#ifdef CONFIG_NET_BLE_WIFI_PROV
    case IM_NET_BLE_PROTO_CMD_WIFI_PROV_SET_CREDENTIALS:
        *ret = im_net_ble_wifi_prov_handle_set_credentials(req, resp);
        return true;
#endif
    default:
        /* Unused when no capability in this image claims the id. */
        (void)req;
        (void)resp;
        (void)ret;
        return false;
    }
}

/* Cheap depth scan: braces/brackets outside strings, escapes honoured. */
static bool im_net_ble_proto_depth_ok(const uint8_t *body, uint16_t len)
{
    uint16_t i;
    uint8_t depth = 0;
    bool in_string = false;
    bool escaped = false;

    for (i = 0; i < len; i++) {
        uint8_t ch = body[i];

        if (in_string) {
            if (escaped) {
                escaped = false;
            } else if (ch == '\\') {
                escaped = true;
            } else if (ch == '"') {
                in_string = false;
            }
            continue;
        }

        if (ch == '"') {
            in_string = true;
        } else if (ch == '{' || ch == '[') {
            if (++depth > IM_NET_BLE_PROTO_MAX_DEPTH) {
                return false;
            }
        } else if ((ch == '}' || ch == ']') && depth > 0U) {
            depth--;
        }
    }

    return true;
}

error_code_t im_net_ble_proto_notify(uint16_t cmd, uint8_t ver, cJSON *body)
{
    error_code_t ret;
    char *json;
    uint16_t body_len;
#if !IM_NET_BLE_PROTO_RAW_TEST
    im_net_ble_proto_hdr_t hdr;
#else
    (void)ver;
#endif

    if (body == NULL) {
        body = cJSON_CreateObject();
        if (body == NULL) {
            IM_LOGE("ble proto reply alloc failed, cmd 0x%04x",
                    (unsigned int)cmd);
            return IM_ERR_NO_MEMORY;
        }
    }

    os_mutex_lock(&g_net_ble_proto_lock);

    json = cJSON_PrintUnformatted(body);
    if (json == NULL) {
        IM_LOGE("ble proto reply print failed, cmd 0x%04x",
                (unsigned int)cmd);
        ret = IM_ERR_NO_MEMORY;
        goto out;
    }

    body_len = (uint16_t)strlen(json);
    if (body_len > IM_NET_BLE_PROTO_MAX_BODY) {
        IM_LOGE("ble proto reply too large: %u bytes", (unsigned int)body_len);
        ret = IM_ERR_INVALID_PARAM;
        goto out_free;
    }

#if IM_NET_BLE_PROTO_RAW_TEST
    /* Test mode: the body goes out as bare JSON text. */
    ret = im_ble_prov_notify((const uint8_t *)json, body_len);
#else
    im_net_ble_proto_put_le16((uint8_t *)&hdr.cmd, cmd);
    hdr.ver = ver;
    im_net_ble_proto_put_le16((uint8_t *)&hdr.len, body_len);
    memset(hdr.rsv, 0, sizeof(hdr.rsv));
    memcpy(g_net_ble_tx_frame, &hdr, sizeof(hdr));
    memcpy(&g_net_ble_tx_frame[IM_NET_BLE_PROTO_HDR_LEN], json, body_len);

    ret = im_ble_prov_notify(g_net_ble_tx_frame,
                             (uint16_t)(IM_NET_BLE_PROTO_HDR_LEN + body_len));
#endif
    if (ret != IM_OK) {
        IM_LOGE("ble proto notify failed cmd 0x%04x len %u ret %d",
                (unsigned int)cmd, (unsigned int)body_len, (int)ret);
    }

out_free:
    cJSON_free(json);
out:
    cJSON_Delete(body);
    os_mutex_unlock(&g_net_ble_proto_lock);

    return ret;
}

error_code_t im_net_ble_proto_notify_status(uint16_t cmd, uint8_t ver,
                                        error_code_t code, const char *msg,
                                        const char *status)
{
    cJSON *body = cJSON_CreateObject();

    if (body == NULL) {
        IM_LOGE("ble proto status alloc failed, cmd 0x%04x",
                (unsigned int)cmd);
        return IM_ERR_NO_MEMORY;
    }

    /* Same field order as im_net_ble_proto_set_result(): business field, code, msg. */
    if (status != NULL) {
        cJSON_AddStringToObject(body, "status", status);
    }
    cJSON_AddNumberToObject(body, "code", (double)code);
    cJSON_AddStringToObject(body, "msg",
                            msg != NULL ? msg : im_net_ble_proto_error_msg(code));

    return im_net_ble_proto_notify(cmd, ver, body);
}

/* Runs on the protocol worker: JSON, handler and reply. */
static void im_net_ble_proto_process(const uint8_t *data, uint16_t len)
{
#if IM_NET_BLE_PROTO_RAW_TEST
    /* Test mode: the write is the provisioning command's JSON body. */
    uint16_t cmd = IM_NET_BLE_PROTO_CMD_WIFI_PROV_SET_CREDENTIALS;
    uint8_t ver = IM_NET_BLE_PROTO_VERSION;
#else
    im_net_ble_proto_hdr_t hdr;
    uint16_t cmd = 0;
    uint8_t ver = IM_NET_BLE_PROTO_VERSION;
#endif
    const uint8_t *body;
    uint16_t body_len;
    cJSON *req = NULL;
    cJSON *resp;
    error_code_t ret = IM_ERR_UNSUPPORTED;

    if (data == NULL) {
        /* Driver contract violation: the write callback always passes a buffer. */
        IM_LOGE("ble proto null buffer, len %u", (unsigned int)len);
        return;
    }

#if IM_NET_BLE_PROTO_RAW_TEST
    body = data;
    body_len = len;
#else
    if (len < IM_NET_BLE_PROTO_HDR_LEN) {
        IM_LOGW("ble proto short frame: %u bytes", (unsigned int)len);
        (void)im_net_ble_proto_notify_status(cmd, ver, IM_ERR_INVALID_PARAM,
                                         "short_frame", NULL);
        return;
    }

    /* Copy first: the driver buffer is byte-aligned, the struct is not. */
    memcpy(&hdr, data, sizeof(hdr));
    cmd = im_net_ble_proto_get_le16((const uint8_t *)&hdr.cmd);
    ver = hdr.ver;

    body_len = im_net_ble_proto_get_le16((const uint8_t *)&hdr.len);
    if ((uint32_t)body_len + IM_NET_BLE_PROTO_HDR_LEN != len) {
        IM_LOGW("ble proto length mismatch: hdr %u, write %u",
                (unsigned int)body_len, (unsigned int)len);
        (void)im_net_ble_proto_notify_status(cmd, ver, IM_ERR_INVALID_PARAM,
                                         "length_mismatch", NULL);
        return;
    }

    body = &data[IM_NET_BLE_PROTO_HDR_LEN];
#endif

    if (body_len > IM_NET_BLE_PROTO_MAX_BODY) {
        IM_LOGW("ble proto body too large: %u", (unsigned int)body_len);
        (void)im_net_ble_proto_notify_status(cmd, ver, IM_ERR_INVALID_PARAM,
                                         "too_large", NULL);
        return;
    }

#if !IM_NET_BLE_PROTO_RAW_TEST
    if (ver != IM_NET_BLE_PROTO_VERSION) {
        /* For now: warn only and keep processing. The reply echoes the
         * request's version, so the phone can still match it. */
        IM_LOGW("ble proto unsupported version: %u", (unsigned int)ver);
    }
#endif

    if (body_len > 0U) {
        if (!im_net_ble_proto_depth_ok(body, body_len)) {
            IM_LOGW("ble proto body nested too deep");
            (void)im_net_ble_proto_notify_status(cmd, ver, IM_ERR_INVALID_PARAM,
                                             "too_deep", NULL);
            return;
        }

        req = cJSON_ParseWithLength((const char *)body, body_len);
        if (req == NULL) {
            IM_LOGW("ble proto bad json, len %u", (unsigned int)body_len);
            (void)im_net_ble_proto_notify_status(cmd, ver, IM_ERR_INVALID_PARAM,
                                             "bad_json", NULL);
            return;
        }
    }

    resp = cJSON_CreateObject();
    if (resp == NULL) {
        IM_LOGE("ble proto response alloc failed, cmd 0x%04x",
                (unsigned int)cmd);
        cJSON_Delete(req);
        (void)im_net_ble_proto_notify_status(cmd, ver, IM_ERR_NO_MEMORY,
                                         "no_memory", NULL);
        return;
    }

    if (!im_net_ble_proto_dispatch(cmd, req, resp, &ret)) {
        IM_LOGW("ble proto unknown cmd 0x%04x", (unsigned int)cmd);
        cJSON_Delete(req);
        cJSON_Delete(resp);
        (void)im_net_ble_proto_notify_status(cmd, ver, IM_ERR_UNSUPPORTED,
                                         "unknown_cmd", NULL);
        return;
    }

    im_net_ble_proto_set_result(resp, ret);

    /* Takes ownership of resp on every path. */
    (void)im_net_ble_proto_notify(cmd, ver, resp);
    cJSON_Delete(req);
}

static void im_net_ble_proto_worker(void *arg)
{
    unsigned int index;

    (void)arg;

    while(1) {
        os_semaphore_wait(&g_net_ble_proto_sem);

        os_mutex_lock(&g_net_ble_proto_queue_lock);
        index = g_net_ble_proto_tail;
        os_mutex_unlock(&g_net_ble_proto_queue_lock);

        /* The slot stays owned by this worker until the tail is advanced, so
         * the producer cannot overwrite it while it is being handled. */
        im_net_ble_proto_process(g_net_ble_proto_jobs[index].data,
                                 g_net_ble_proto_jobs[index].len);

        os_mutex_lock(&g_net_ble_proto_queue_lock);
        g_net_ble_proto_tail =
            (g_net_ble_proto_tail + 1U) % IM_NET_BLE_PROTO_QUEUE_DEPTH;
        os_mutex_unlock(&g_net_ble_proto_queue_lock);
    }
}

error_code_t im_net_ble_proto_init(void)
{
    if (g_net_ble_proto_started) {
        return IM_OK;
    }

    g_net_ble_proto_head = 0U;
    g_net_ble_proto_tail = 0U;

    if (os_semaphore_init(&g_net_ble_proto_sem, 0U) != 0) {
        IM_LOGE("ble proto queue semaphore init failed");
        return IM_ERR_NO_MEMORY;
    }

    g_net_ble_proto_thread = os_thread_create("ble_proto",
                                              IM_NET_BLE_PROTO_WORKER_STACK,
                                              im_net_ble_proto_worker, NULL);
    if (g_net_ble_proto_thread == NULL) {
        os_semaphore_uninit(&g_net_ble_proto_sem);
        IM_LOGE("create ble proto worker failed");
        return IM_ERR_NO_MEMORY;
    }

    g_net_ble_proto_started = true;

    return IM_OK;
}

void im_net_ble_proto_handle_write(const uint8_t *data, uint16_t len)
{
    unsigned int next;

    if (data == NULL) {
        /* Driver contract violation: the write callback always passes a buffer. */
        IM_LOGE("ble proto null buffer, len %u", (unsigned int)len);
        return;
    }

    if ((len == 0U) || (len > IM_NET_BLE_PROTO_MAX_FRAME)) {
        IM_LOGW("ble proto invalid write length %u", (unsigned int)len);
        return;
    }

    os_mutex_lock(&g_net_ble_proto_queue_lock);
    if (!g_net_ble_proto_started) {
        os_mutex_unlock(&g_net_ble_proto_queue_lock);
        IM_LOGE("ble proto worker not started, dropping %u bytes",
                (unsigned int)len);
        return;
    }

    next = (g_net_ble_proto_head + 1U) % IM_NET_BLE_PROTO_QUEUE_DEPTH;
    if (next == g_net_ble_proto_tail) {
        os_mutex_unlock(&g_net_ble_proto_queue_lock);
        IM_LOGW("ble proto queue full, dropping %u bytes", (unsigned int)len);
        return;
    }

    /* Copy: the driver's buffer is only valid for this callback. */
    memcpy(g_net_ble_proto_jobs[g_net_ble_proto_head].data, data, len);
    g_net_ble_proto_jobs[g_net_ble_proto_head].len = len;
    g_net_ble_proto_head = next;
    os_mutex_unlock(&g_net_ble_proto_queue_lock);

    os_semaphore_post(&g_net_ble_proto_sem);
}
