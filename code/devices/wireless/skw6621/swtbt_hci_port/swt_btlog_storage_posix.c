/*
 * swt_btlog_storage_posix.c — POSIX storage reference for swtbt_hcilog.h
 *
 * Reference only — NOT linked into libswtbt_drv.a (see CMakeLists.txt).
 * COPY into your project for Linux, newlib, or any C library with POSIX I/O.
 *
 * Register before swtbt_open():
 *   #include "logapi/swtbt_hcilog.h"
 *   swt_btlog_register_storage(&swt_btlog_storage_posix);
 *
 * On Ingenic FreeRTOS with RT-Thread DFS, see demo_btstack/hci_log/hci_log_storage.c
 * (compiled into libbtstack_skw_app.a when CONFIG_BT_BTSTACK_DEMO=y).
 */
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "swtbt_hcilog.h"

typedef struct
{
    int fd;
} log_file_ctx_t;

static void* _open(const char* path, int append)
{
    log_file_ctx_t* ctx;
    int flags;

    if (path == NULL)
    {
        return NULL;
    }

    ctx = (log_file_ctx_t*)malloc(sizeof(*ctx));
    if (ctx == NULL)
    {
        return NULL;
    }

    flags = O_WRONLY | O_CREAT;
    if (append)
    {
        flags |= O_APPEND;
    }
    else
    {
        flags |= O_TRUNC;
    }

    ctx->fd = open(path, flags, 0666);
    if (ctx->fd < 0)
    {
        free(ctx);
        return NULL;
    }
    return (void*)ctx;
}

static int _write(void* handle, const void* buf, size_t len)
{
    log_file_ctx_t* ctx = (log_file_ctx_t*)handle;
    ssize_t n;

    if (ctx == NULL || ctx->fd < 0 || buf == NULL)
    {
        return -1;
    }
    n = write(ctx->fd, buf, len);
    return (n < 0) ? -1 : (int)n;
}

static int _size(const char* path)
{
    struct stat st;

    if (path == NULL)
    {
        return -1;
    }
    if (stat(path, &st) != 0)
    {
        return -1;
    }
    return (int)st.st_size;
}

static void _close(void* handle)
{
    log_file_ctx_t* ctx = (log_file_ctx_t*)handle;

    if (ctx == NULL)
    {
        return;
    }
    if (ctx->fd >= 0)
    {
        close(ctx->fd);
    }
    free(ctx);
}

const swt_btlog_storage_t swt_btlog_storage_posix =
{
    .open   = _open,
    .write  = _write,
    .size   = _size,
    .close  = _close,
};
