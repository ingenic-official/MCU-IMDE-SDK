/**
 * @file im_tftp.c
 * @brief TFTP network service over the lwIP TFTP application.
 *
 * Layering (matches the telnet service next door):
 *  - this file owns the DFS file callbacks, the single transfer slot of the lwIP
 *    TFTP app, the client worker thread and the last transfer record;
 *  - the `tftp` shell command (CONFIG_MIDDLEWARE_SHELL_CMD_TFTP) is a thin CLI
 *    on top of im_tftp_*();
 *  - roles are compile time, see CONFIG_MIDDLEWARE_NET_TFTP_CLIENT and
 *    CONFIG_MIDDLEWARE_NET_TFTP_SERVER.
 *
 * Locking contract:
 *  - s_tftp_inited, s_tftp_xfer, s_tftp_last, s_tftp_port and s_tftp_xfer->* are
 *    only read or written with LOCK_TCPIP_CORE() held. The TFTP callbacks run in
 *    the tcpip thread and therefore already hold that lock.
 *  - The client worker never holds the core lock while sleeping: it only reads
 *    the volatile snapshot variables that the callbacks publish, so it never
 *    dereferences a transfer that lwIP already closed.
 */

#include "im_tftp.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <dfs.h>
#include <dfs_device.h>
#include <dfs_file.h>
#include <dfs_fs.h>
#include <dfs_posix.h>

#include "im_log.h"
#include "lwip/apps/tftp_server.h"
#include "lwip/sys.h"
#include "lwip/tcpip.h"
#include "os/os.h"
#include "os/thread.h"

#ifndef CONFIG_MIDDLEWARE_NET_TFTP_ROOT_DIR
#define CONFIG_MIDDLEWARE_NET_TFTP_ROOT_DIR "/"
#endif

/* Must match TFTP_MAX_PAYLOAD_SIZE in code/third_party/lwip/apps/tftp/tftp.c. */
#define IM_TFTP_BLOCK_BYTES        512U
#define IM_TFTP_CLIENT_STACK_BYTES 4096U
#define IM_TFTP_POLL_MS            100U
#define IM_TFTP_REPORT_MS          1000U
#define IM_TFTP_REPORT_BYTES       (512U * 1024U)
#define IM_TFTP_STOP_WAIT_MS       3000U
#define IM_TFTP_EXTRA_TIMEOUT_MS   2000U

#if defined(CONFIG_MIDDLEWARE_NET_TFTP_CLIENT) && defined(CONFIG_MIDDLEWARE_NET_TFTP_SERVER)
#define IM_TFTP_INIT_MODE LWIP_TFTP_MODE_CLIENTSERVER
#elif defined(CONFIG_MIDDLEWARE_NET_TFTP_CLIENT)
#define IM_TFTP_INIT_MODE LWIP_TFTP_MODE_CLIENT
#elif defined(CONFIG_MIDDLEWARE_NET_TFTP_SERVER)
#define IM_TFTP_INIT_MODE LWIP_TFTP_MODE_SERVER
#else
#error "At least one TFTP role must be enabled"
#endif

/**
 * One transfer slot. The lwIP TFTP app keeps a single global transfer state, so
 * exactly one of these exists at a time; it is created by the server open
 * callback or by the client worker.
 */
typedef struct {
    int fd;
    bool server;
    bool write;
    bool terminal;
    bool peer_error;
    uint32_t bytes;
    uint32_t blocks;
    uint32_t reported_bytes;
    uint32_t start_ms;
    uint32_t last_report_ms;
    uint32_t terminal_ms;
    uint16_t error_code;
    char name[TFTP_MAX_FILENAME_LEN];
    char path[DFS_PATH_MAX];
    char peer[IM_TFTP_PEER_TEXT_MAX];
    char error[IM_TFTP_ERROR_TEXT_MAX];
} im_tftp_xfer_t;

#if defined(CONFIG_MIDDLEWARE_NET_TFTP_CLIENT)
/**
 * Client request, owned by the service and read by the worker thread.
 */
typedef struct {
    ip_addr_t peer;
    uint16_t peer_port;
    enum tftp_transfer_mode mode;
    bool write;
    im_tftp_done_callback_t done_cb;
    void *done_arg;
    char remote[TFTP_MAX_FILENAME_LEN];
    char local[DFS_PATH_MAX];
} im_tftp_client_param_t;
#endif

typedef struct {
    bool valid;
    bool ok;
    bool write;
    uint32_t bytes;
    uint32_t blocks;
    uint32_t elapsed_ms;
    uint16_t error_code;
    char name[TFTP_MAX_FILENAME_LEN];
    char peer[IM_TFTP_PEER_TEXT_MAX];
    char error[IM_TFTP_ERROR_TEXT_MAX];
} im_tftp_last_t;

/* Core-lock protected state. */
static bool s_tftp_inited;
static uint16_t s_tftp_port;
static im_tftp_xfer_t *s_tftp_xfer;
static im_tftp_last_t s_tftp_last;

#if defined(CONFIG_MIDDLEWARE_NET_TFTP_CLIENT)
/* Client transfer state: written by the caller before the worker starts. */
static thread_ptr_t s_tftp_client_thread;
static im_tftp_client_param_t s_tftp_client_param;
static volatile uint32_t s_tftp_client_active;
static volatile uint32_t s_tftp_client_abort;
static volatile uint32_t s_tftp_client_done;
static volatile uint32_t s_tftp_client_bytes;
#endif

static void im_tftp_abort(bool reinit);

/* ---------------------------------------------------------------- */
/* Helpers                                                          */
/* ---------------------------------------------------------------- */

const char *im_tftp_err_text(err_t err)
{
    switch (err) {
    case ERR_MEM:
        return "out of memory";
    case ERR_USE:
        return "udp port already in use";
    case ERR_VAL:
        return "invalid parameter";
    case ERR_ARG:
        return "invalid argument";
    case ERR_IF:
        return "network interface error";
    case ERR_TIMEOUT:
        return "timeout";
    default:
        return "error";
    }
}

bool im_tftp_name_valid(const char *name)
{
    size_t length;

    if ((name == NULL) || (name[0] == '\0')) {
        return false;
    }

    length = strlen(name);
    if ((length == 0U) || (length >= (size_t)TFTP_MAX_FILENAME_LEN)) {
        return false;
    }

    if ((strcmp(name, ".") == 0) || (strcmp(name, "..") == 0)) {
        return false;
    }

    if ((strchr(name, '/') != NULL) || (strchr(name, '\\') != NULL)) {
        return false;
    }

    return true;
}

bool im_tftp_path_build(const char *path, char *out_buffer, size_t out_size)
{
    const char *root = CONFIG_MIDDLEWARE_NET_TFTP_ROOT_DIR;
    size_t root_len;
    int written;

    if ((path == NULL) || (path[0] == '\0') || (out_buffer == NULL) || (out_size == 0U)) {
        return false;
    }

    if (root == NULL) {
        root = "/";
    }

    root_len = strlen(root);
    if (root_len == 0U) {
        root = "/";
        root_len = 1U;
    }

    if (path[0] == '/') {
        written = snprintf(out_buffer, out_size, "%s", path);
    } else if (root[root_len - 1U] == '/') {
        written = snprintf(out_buffer, out_size, "%s%s", root, path);
    } else {
        written = snprintf(out_buffer, out_size, "%s/%s", root, path);
    }

    return (written > 0) && ((size_t)written < out_size);
}

static void im_tftp_progress(im_tftp_xfer_t *xfer)
{
    uint32_t now;

    if (xfer == NULL) {
        return;
    }

    now = sys_now();

    if (!xfer->server) {
#if defined(CONFIG_MIDDLEWARE_NET_TFTP_CLIENT)
        /* The client worker thread owns the periodic progress output. */
        s_tftp_client_bytes = xfer->bytes;
#endif
        return;
    }

    if (((xfer->bytes - xfer->reported_bytes) < IM_TFTP_REPORT_BYTES) &&
        ((uint32_t)(now - xfer->last_report_ms) < IM_TFTP_REPORT_MS)) {
        return;
    }

    xfer->reported_bytes = xfer->bytes;
    xfer->last_report_ms = now;
    IM_LOGI("tftp: %s '%s' %lu bytes (%lu blocks)",
            xfer->write ? "receiving" : "sending",
            xfer->name,
            (unsigned long)xfer->bytes,
            (unsigned long)xfer->blocks);
}

static void im_tftp_last_record(const im_tftp_xfer_t *xfer, bool ok, uint32_t end_ms)
{
    im_tftp_last_t *last = &s_tftp_last;

    (void)memset(last, 0, sizeof(*last));
    last->valid = true;
    last->ok = ok;
    last->write = xfer->write;
    last->bytes = xfer->bytes;
    last->blocks = xfer->blocks;
    last->elapsed_ms = end_ms - xfer->start_ms;
    last->error_code = xfer->error_code;
    (void)snprintf(last->name, sizeof(last->name), "%s", xfer->name);
    (void)snprintf(last->peer, sizeof(last->peer), "%s", xfer->peer);
    (void)snprintf(last->error, sizeof(last->error), "%s", xfer->error);
}

static void im_tftp_log_result(const im_tftp_last_t *last)
{
    uint32_t seconds = last->elapsed_ms / 1000U;
    uint32_t millis = last->elapsed_ms % 1000U;

    if (last->ok) {
        IM_LOGI("tftp: %s '%s' done, %lu bytes, %lu blocks, %lu.%03lu s",
                last->write ? "received" : "sent",
                last->name,
                (unsigned long)last->bytes,
                (unsigned long)last->blocks,
                (unsigned long)seconds,
                (unsigned long)millis);
    } else {
        IM_LOGE("tftp: %s '%s' failed, %lu bytes, %lu.%03lu s%s%s",
                last->write ? "receive" : "send",
                last->name,
                (unsigned long)last->bytes,
                (unsigned long)seconds,
                (unsigned long)millis,
                (last->error[0] != '\0') ? ", peer error: " : "",
                last->error);
    }
}

/* ---------------------------------------------------------------- */
/* lwIP TFTP application callbacks                                  */
/* ---------------------------------------------------------------- */

#if defined(CONFIG_MIDDLEWARE_NET_TFTP_SERVER)
static void *im_tftp_ctx_open(const char *fname, const char *mode, u8_t write)
{
    im_tftp_xfer_t *xfer;
    int flags;
    int fd;

    if (!im_tftp_name_valid(fname)) {
        IM_LOGW("tftp: request '%s' rejected (invalid name)",
                (fname != NULL) ? fname : "(null)");
        return NULL;
    }

    xfer = (im_tftp_xfer_t *)calloc(1U, sizeof(*xfer));
    if (xfer == NULL) {
        IM_LOGE("tftp: no memory for request '%s'", fname);
        return NULL;
    }

    xfer->fd = -1;
    xfer->server = true;
    xfer->write = (write != 0U);
    xfer->start_ms = sys_now();
    xfer->last_report_ms = xfer->start_ms;
    (void)snprintf(xfer->name, sizeof(xfer->name), "%s", fname);

    if (!im_tftp_path_build(fname, xfer->path, sizeof(xfer->path))) {
        IM_LOGW("tftp: path for '%s' is too long", fname);
        free(xfer);
        return NULL;
    }

    flags = xfer->write ? (O_WRONLY | O_CREAT | O_TRUNC) : O_RDONLY;
    fd = open(xfer->path, flags, 0666);
    if (fd < 0) {
        IM_LOGW("tftp: open %s failed (%d)", xfer->path, im_dfs_get_errno());
        free(xfer);
        return NULL;
    }

    xfer->fd = fd;
    s_tftp_xfer = xfer;
    IM_LOGI("tftp: %s '%s' (%s)",
            xfer->write ? "receiving" : "sending",
            xfer->name,
            (mode != NULL) ? mode : "octet");
    return xfer;
}
#endif /* CONFIG_MIDDLEWARE_NET_TFTP_SERVER */

static int im_tftp_ctx_read(void *handle, void *buf, int bytes)
{
    im_tftp_xfer_t *xfer = (im_tftp_xfer_t *)handle;
    int ret;

    if ((xfer == NULL) || (xfer->fd < 0) || (buf == NULL) || (bytes <= 0)) {
        return -1;
    }

    ret = read(xfer->fd, buf, (size_t)bytes);
    if (ret < 0) {
        return -1;
    }

    if (ret < bytes) {
        xfer->terminal = true;
        xfer->terminal_ms = sys_now();
    }

    xfer->bytes += (uint32_t)ret;
    xfer->blocks++;
    im_tftp_progress(xfer);
    return ret;
}

static int im_tftp_ctx_write(void *handle, struct pbuf *p)
{
    im_tftp_xfer_t *xfer = (im_tftp_xfer_t *)handle;
    struct pbuf *q;
    int total = 0;

    if ((xfer == NULL) || (xfer->fd < 0) || (p == NULL)) {
        return -1;
    }

    for (q = p; q != NULL; q = q->next) {
        int ret;

        if (q->len == 0U) {
            continue;
        }

        ret = write(xfer->fd, q->payload, (size_t)q->len);
        if (ret != (int)q->len) {
            return -1;
        }

        total += ret;
    }

    if (p->tot_len < (u16_t)IM_TFTP_BLOCK_BYTES) {
        xfer->terminal = true;
        xfer->terminal_ms = sys_now();
    }

    xfer->bytes += (uint32_t)total;
    xfer->blocks++;
    im_tftp_progress(xfer);
    return total;
}

static void im_tftp_ctx_close(void *handle)
{
    im_tftp_xfer_t *xfer = (im_tftp_xfer_t *)handle;
    uint32_t now;
    bool ok = false;
    bool server;

    if (xfer == NULL) {
        return;
    }

    now = sys_now();
    server = xfer->server;

    if (xfer->fd >= 0) {
        (void)fsync(xfer->fd);
        (void)close(xfer->fd);
        xfer->fd = -1;
    }

    if (!xfer->peer_error && xfer->terminal) {
        if (xfer->write) {
            /* A peer upload ends with the final short (or empty) data block. */
            ok = true;
        } else {
            /* A peer download ends with the ACK of the final data block, which
               arrives within milliseconds on a LAN; lwIP closes the handle after
               TFTP_TIMEOUT_MSECS instead when the ACK never arrives. */
            ok = (uint32_t)(now - xfer->terminal_ms) < (uint32_t)(TFTP_TIMEOUT_MSECS / 2);
        }
    }

    im_tftp_last_record(xfer, ok, now);

    if (server) {
        /* No worker is waiting for a server transfer: log the summary here. */
        im_tftp_log_result(&s_tftp_last);
    } else {
#if defined(CONFIG_MIDDLEWARE_NET_TFTP_CLIENT)
        s_tftp_client_done = 1U;
#endif
    }

    if (s_tftp_xfer == xfer) {
        s_tftp_xfer = NULL;
    }

    free(xfer);
}

static void im_tftp_ctx_error(void *handle, int err, const char *msg, int size)
{
    im_tftp_xfer_t *xfer = (im_tftp_xfer_t *)handle;
    size_t copy = 0U;

    if (xfer == NULL) {
        return;
    }

    if ((msg != NULL) && (size > 0)) {
        copy = (size_t)size;
        if (copy >= sizeof(xfer->error)) {
            copy = sizeof(xfer->error) - 1U;
        }
        (void)memcpy(xfer->error, msg, copy);
    }

    xfer->error[copy] = '\0';
    /* The lwIP TFTP app passes the error code straight out of the packet, so it
       is still in network byte order: normalize it here (a peer code 4 would
       otherwise be reported as 1024 on a little endian target). */
    xfer->error_code = lwip_ntohs((u16_t)err);
    xfer->peer_error = true;
    IM_LOGW("tftp: peer error %u: %s", (unsigned)xfer->error_code, xfer->error);
}

static const struct tftp_context s_tftp_context = {
#if defined(CONFIG_MIDDLEWARE_NET_TFTP_SERVER)
    .open = im_tftp_ctx_open,
#else
    .open = NULL,
#endif
    .close = im_tftp_ctx_close,
    .read = im_tftp_ctx_read,
    .write = im_tftp_ctx_write,
    .error = im_tftp_ctx_error,
};

/* ---------------------------------------------------------------- */
/* Service lifecycle                                                */
/* ---------------------------------------------------------------- */

static error_code_t im_tftp_err_code(err_t err)
{
    switch (err) {
    case ERR_OK:
        return IM_OK;
    case ERR_MEM:
        return IM_ERR_NO_MEMORY;
    case ERR_USE:
        return IM_ERR_BUSY;
    case ERR_ALREADY:
        return IM_ERR_ALREADY_EXISTS;
    case ERR_VAL:
    case ERR_ARG:
        return IM_ERR_INVALID_PARAM;
    default:
        return IM_ERR_IO;
    }
}

error_code_t im_tftp_start(uint16_t port)
{
    err_t err = ERR_OK;

    LOCK_TCPIP_CORE();
    if (!s_tftp_inited) {
        err = tftp_init_common(IM_TFTP_INIT_MODE, &s_tftp_context);
        if (err == ERR_OK) {
            s_tftp_inited = true;
            s_tftp_port = port;
        }
    }
    UNLOCK_TCPIP_CORE();

    if (err != ERR_OK) {
        IM_LOGE("tftp: cannot start service on udp port %u (%s)",
                (unsigned)port,
                im_tftp_err_text(err));
        return im_tftp_err_code(err);
    }

    return IM_OK;
}

/**
 * Abort the service and any in-flight transfer, then optionally restart it.
 * Safe to call from a task; never call it from a TFTP callback.
 */
static void im_tftp_abort(bool reinit)
{
    im_tftp_xfer_t *orphan;
    bool was_inited;

    LOCK_TCPIP_CORE();
    was_inited = s_tftp_inited;
    if (s_tftp_inited) {
        /* tftp_cleanup() closes a live transfer through ctx->close(). */
        tftp_cleanup();
        s_tftp_inited = false;
    }
    orphan = s_tftp_xfer;
    s_tftp_xfer = NULL;
    UNLOCK_TCPIP_CORE();

    if (orphan != NULL) {
        /* Reaching here means lwIP never owned the handle (e.g. tftp_get()
           failed), so the service still owns the file descriptor. */
        if (orphan->fd >= 0) {
            (void)close(orphan->fd);
        }
        free(orphan);
    }

    if (reinit && was_inited) {
        (void)im_tftp_start(s_tftp_port);
    }
}

error_code_t im_tftp_stop(void)
{
#if defined(CONFIG_MIDDLEWARE_NET_TFTP_CLIENT)
    uint32_t waited = 0U;

    im_tftp_client_reap();

    if (s_tftp_client_active != 0U) {
        s_tftp_client_abort = 1U;
        IM_LOGI("tftp: waiting for the running transfer to stop ...");

        while ((s_tftp_client_active != 0U) && (waited < IM_TFTP_STOP_WAIT_MS)) {
            sys_arch_msleep(IM_TFTP_POLL_MS);
            waited += IM_TFTP_POLL_MS;
        }

        im_tftp_client_reap();
    }
#endif

    if (!im_tftp_is_running()) {
        return IM_OK;
    }

    im_tftp_abort(false);
    IM_LOGI("tftp: service stopped");
    return IM_OK;
}

bool im_tftp_is_running(void)
{
    bool running;

    LOCK_TCPIP_CORE();
    running = s_tftp_inited || (s_tftp_xfer != NULL);
    UNLOCK_TCPIP_CORE();

    return running;
}

void im_tftp_status_get(im_tftp_status_t *status_out)
{
    im_tftp_last_t last;
    bool inited;
    bool busy;

    if (status_out == NULL) {
        return;
    }

    (void)memset(status_out, 0, sizeof(*status_out));

    LOCK_TCPIP_CORE();
    inited = s_tftp_inited;
    busy = (s_tftp_xfer != NULL);
    last = s_tftp_last;
    status_out->port = s_tftp_port;
    UNLOCK_TCPIP_CORE();

    status_out->running = inited;
    status_out->transfer_active = busy;
    status_out->last_valid = last.valid;
    status_out->last_ok = last.ok;
    status_out->last_write = last.write;
    status_out->last_bytes = last.bytes;
    status_out->last_blocks = last.blocks;
    status_out->last_elapsed_ms = last.elapsed_ms;
    status_out->last_error_code = last.error_code;
    (void)snprintf(status_out->last_name, sizeof(status_out->last_name), "%s",
                   last.name);
    (void)snprintf(status_out->last_peer, sizeof(status_out->last_peer), "%s",
                   last.peer);
    (void)snprintf(status_out->last_error, sizeof(status_out->last_error),
                   "%s", last.error);

#if defined(CONFIG_MIDDLEWARE_NET_TFTP_CLIENT)
    status_out->client_active = (s_tftp_client_active != 0U);
    if (status_out->client_active) {
        status_out->transfer_active = true;
    }
#endif
}

/* ---------------------------------------------------------------- */
/* Client role                                                      */
/* ---------------------------------------------------------------- */

#if defined(CONFIG_MIDDLEWARE_NET_TFTP_CLIENT)
static void im_tftp_client_thread(void *param)
{
    im_tftp_client_param_t *cfg = (im_tftp_client_param_t *)param;
    im_tftp_xfer_t *xfer;
    const char *local_path;
    uint32_t start_ms;
    uint32_t deadline;
    uint32_t reported = 0U;
    uint32_t last_report_ms = 0U;
    err_t err;
    int fd;
    int flags;

    if (cfg == NULL) {
        s_tftp_client_active = 0U;
        return;
    }

    local_path = cfg->local;
    flags = cfg->write ? O_RDONLY : (O_WRONLY | O_CREAT | O_TRUNC);
    fd = open(local_path, flags, 0666);
    if (fd < 0) {
        IM_LOGE("tftp: open %s failed (%d)", local_path, im_dfs_get_errno());
        goto out;
    }

    xfer = (im_tftp_xfer_t *)calloc(1U, sizeof(*xfer));
    if (xfer == NULL) {
        IM_LOGE("tftp: no memory for '%s'", cfg->remote);
        (void)close(fd);
        goto out;
    }

    xfer->fd = fd;
    xfer->server = false;
    xfer->write = cfg->write;
    start_ms = sys_now();
    xfer->start_ms = start_ms;
    xfer->last_report_ms = start_ms;
    last_report_ms = start_ms;
    (void)snprintf(xfer->name, sizeof(xfer->name), "%s", cfg->remote);
    (void)snprintf(xfer->path, sizeof(xfer->path), "%s", local_path);

    if (ipaddr_ntoa_r(&cfg->peer, xfer->peer, sizeof(xfer->peer)) == NULL) {
        xfer->peer[0] = '\0';
    }

    LOCK_TCPIP_CORE();
    if (s_tftp_xfer != NULL) {
        UNLOCK_TCPIP_CORE();
        IM_LOGW("tftp: a transfer is already in progress");
        (void)close(fd);
        free(xfer);
        goto out;
    }

    s_tftp_xfer = xfer;
    err = cfg->write ? tftp_put(xfer, &cfg->peer, cfg->peer_port, cfg->remote, cfg->mode)
                     : tftp_get(xfer, &cfg->peer, cfg->peer_port, cfg->remote, cfg->mode);
    if (err != ERR_OK) {
        s_tftp_xfer = NULL;
    }
    UNLOCK_TCPIP_CORE();

    if (err != ERR_OK) {
        IM_LOGE("tftp: %s '%s' cannot start (%s)",
                cfg->write ? "put" : "get",
                cfg->remote,
                im_tftp_err_text(err));
        (void)close(fd);
        free(xfer);
        goto out;
    }

    /* xfer may already be closed and freed by the tcpip thread from here on, so
       only use the saved start timestamp and the volatile snapshots. */
    deadline = start_ms +
               ((uint32_t)TFTP_TIMEOUT_MSECS * (uint32_t)(TFTP_MAX_RETRIES + 2)) +
               IM_TFTP_EXTRA_TIMEOUT_MS;

    while (s_tftp_client_done == 0U) {
        if (s_tftp_client_abort != 0U) {
            IM_LOGW("tftp: transfer cancelled");
            im_tftp_abort(true);
            goto out;
        }

        if ((int32_t)(sys_now() - deadline) >= 0) {
            IM_LOGE("tftp: transfer timeout");
            im_tftp_abort(true);
            goto out;
        }

        sys_arch_msleep(IM_TFTP_POLL_MS);

        if ((s_tftp_client_bytes != reported) &&
            ((uint32_t)(sys_now() - last_report_ms) >= IM_TFTP_REPORT_MS)) {
            reported = s_tftp_client_bytes;
            last_report_ms = sys_now();
            IM_LOGI("tftp: %s '%s' %lu bytes",
                    cfg->write ? "sent" : "received",
                    cfg->remote,
                    (unsigned long)reported);
        }
    }

out:
    s_tftp_client_active = 0U;

    if (cfg->done_cb != NULL) {
        cfg->done_cb(cfg->done_arg);
    } else {
        im_tftp_last_t last;

        LOCK_TCPIP_CORE();
        last = s_tftp_last;
        UNLOCK_TCPIP_CORE();

        if (last.valid) {
            im_tftp_log_result(&last);
        }
    }
}

error_code_t im_tftp_client_start(const ip_addr_t *peer,
                                  uint16_t peer_port,
                                  const char *remote_name,
                                  const char *local_path,
                                  enum tftp_transfer_mode mode,
                                  bool put,
                                  im_tftp_done_callback_t done_cb,
                                  void *done_arg)
{
    im_tftp_client_param_t *cfg = &s_tftp_client_param;
    thread_ptr_t thread;

    if ((peer == NULL) || (remote_name == NULL) || (local_path == NULL) ||
        (!im_tftp_name_valid(remote_name))) {
        return IM_ERR_INVALID_PARAM;
    }

    if ((strlen(local_path) == 0U) || (strlen(local_path) >= sizeof(cfg->local))) {
        return IM_ERR_INVALID_PARAM;
    }

    im_tftp_client_reap();
    if (im_tftp_client_busy()) {
        return IM_ERR_BUSY;
    }

    /* The client needs the lwIP TFTP state as its local endpoint. */
    if (!im_tftp_is_running()) {
        error_code_t ret = im_tftp_start((uint16_t)TFTP_PORT);

        if (ret != IM_OK) {
            return ret;
        }
    }

    (void)memset(cfg, 0, sizeof(*cfg));
    cfg->peer = *peer;
    cfg->peer_port = peer_port;
    cfg->mode = mode;
    cfg->write = put;
    cfg->done_cb = done_cb;
    cfg->done_arg = done_arg;
    (void)snprintf(cfg->remote, sizeof(cfg->remote), "%s", remote_name);
    (void)snprintf(cfg->local, sizeof(cfg->local), "%s", local_path);

    s_tftp_client_abort = 0U;
    s_tftp_client_done = 0U;
    s_tftp_client_bytes = 0U;
    s_tftp_client_active = 1U;

    thread = os_thread_create("tftp_cli",
                           IM_TFTP_CLIENT_STACK_BYTES,
                           im_tftp_client_thread,
                           cfg);
    if (thread == NULL) {
        s_tftp_client_active = 0U;
        return IM_ERR_NO_MEMORY;
    }

    s_tftp_client_thread = thread;
    return IM_OK;
}

void im_tftp_client_cancel(void)
{
    s_tftp_client_abort = 1U;
}

bool im_tftp_client_busy(void)
{
    return (s_tftp_client_thread != NULL) || (s_tftp_client_active != 0U);
}

void im_tftp_client_reap(void)
{
    thread_ptr_t thread = s_tftp_client_thread;

    if ((thread != NULL) && (s_tftp_client_active == 0U)) {
        s_tftp_client_thread = NULL;
        (void)os_thread_join(thread, NULL);
    }
}
#endif /* CONFIG_MIDDLEWARE_NET_TFTP_CLIENT */
