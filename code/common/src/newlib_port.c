#include <fcntl.h>
#include <reent.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include "irqflags.h"
#include "im_heap.h"
#include "lds_symbol.h"
#include "im_config.h"
#include "im_error.h"
#include "im_time.h"
#include "newlib_port.h"

#if defined(CONFIG_DFS)
#include "dfs.h"
#include "dfs_posix.h"
#endif

#if defined(CONFIG_DRIVER_CONSOLE)
#include "driver_console.h"
#endif

#if !defined(CONFIG_OS_FREERTOS_USE_HEAP4)
static char *s_newlib_heap_break;
#endif
static irq_flags_t s_newlib_malloc_irq_flags;
static uint32_t s_newlib_malloc_lock_nesting;

#define NEWLIB_ERRNO_UNAVAILABLE (-1)

/* newlib gettimeofday() uses the boot-relative timebase, not calendar time. */
int __attribute__((weak)) _gettimeofday(struct timeval *tv, void *tz)
{
    uint64_t time_us;

    time_us = sys_time_get_us();
    if (tv != NULL) {
        tv->tv_sec = (time_t)(time_us / 1000000ULL);
        tv->tv_usec = (suseconds_t)(time_us % 1000000ULL);
    }

    if (tz != NULL) {
        struct timezone *timezone = (struct timezone *)tz;

        timezone->tz_minuteswest = 0;
        timezone->tz_dsttime = 0;
    }

    return 0;
}

/* Keep the legacy clock_gettime() entry point available without POSIX. */
int __attribute__((weak)) clock_gettime(clockid_t clock_id,
                                        struct timespec *tp)
{
    uint64_t time_us;

    (void)clock_id;
    time_us = sys_time_get_us();
    if (tp != NULL) {
        tp->tv_sec = (time_t)(time_us / 1000000ULL);
        tp->tv_nsec = (long)((time_us % 1000000ULL) * 1000ULL);
    }

    return 0;
}

int __attribute__((weak)) getpagesize(void)
{
    return 4096;
}

static void newlib_record_errno(struct _reent *reent, int err)
{
    if (_impure_ptr != NULL) {
        _impure_ptr->_errno = err;
    }
    if (reent != NULL) {
        reent->_errno = err;
    }
}

static int newlib_get_recorded_errno(void)
{
    if (_impure_ptr == NULL) {
        return NEWLIB_ERRNO_UNAVAILABLE;
    }

    return _impure_ptr->_errno;
}

#if defined(CONFIG_DFS)
static int newlib_errno_from_im_status(int status)
{
    int err;

    err = status;
    if (err < 0) {
        err = -err;
    }

    if ((err <= IM_OK) || (err >= IM_ERR_CODE_LAST)) {
        return 0;
    }

    return err;
}

static int newlib_record_dfs_errno(struct _reent *reent,
                                   int ret,
                                   bool ret_is_error_code)
{
    int err;

    err = newlib_errno_from_im_status(im_dfs_get_errno());
    if ((err == 0) && ret_is_error_code) {
        err = newlib_errno_from_im_status(ret);
    }
    if (err == 0) {
        err = IM_ERR_IO;
    }

    newlib_record_errno(reent, err);
    return -1;
}
#endif

ssize_t __attribute__((weak)) newlib_port_stdout_write(const void *ptr,
                                                       size_t len)
{
#if defined(CONFIG_DRIVER_CONSOLE)
    error_code_t ret;

    ret = driver_console_write_buffer((const uint8_t *)ptr, len);
    if (ret == IM_OK) {
        return (ssize_t)len;
    }

    newlib_record_errno(NULL, IM_ERR_IO);
    return -1;
#else
    (void)ptr;
    (void)len;
    newlib_record_errno(NULL, IM_ERR_UNSUPPORTED);
    return -1;
#endif
}

ssize_t __attribute__((weak)) newlib_port_stdin_read(void *ptr, size_t len)
{
#if defined(CONFIG_DRIVER_CONSOLE)
    uint8_t *buffer;
    size_t index;
    error_code_t ret;

    if ((ptr == NULL) && (len != 0U)) {
        newlib_record_errno(NULL, IM_ERR_INVALID_PARAM);
        return -1;
    }

    buffer = (uint8_t *)ptr;
    for (index = 0U; index < len; index++) {
        do {
            ret = driver_console_read_byte(&buffer[index]);
        } while (ret == IM_ERR_NOT_READY);

        if (ret != IM_OK) {
            newlib_record_errno(NULL, IM_ERR_IO);
            return (index == 0U) ? -1 : (ssize_t)index;
        }
    }

    return (ssize_t)len;
#else
    (void)ptr;
    (void)len;
    newlib_record_errno(NULL, IM_ERR_UNSUPPORTED);
    return -1;
#endif
}

static int newlib_fd_is_stdio(int file)
{
    return (file == STDIN_FILENO) ||
           (file == STDOUT_FILENO) ||
           (file == STDERR_FILENO);
}

ssize_t _write(int file, const void *ptr, size_t len)
{
    ssize_t written;

    if ((ptr == NULL) && (len != 0U)) {
        newlib_record_errno(NULL, IM_ERR_INVALID_PARAM);
        return -1;
    }

    if ((file == STDOUT_FILENO) || (file == STDERR_FILENO)) {
        newlib_record_errno(NULL, 0);
        written = newlib_port_stdout_write(ptr, len);
        if (written < 0) {
            if (newlib_get_recorded_errno() <= 0) {
                newlib_record_errno(NULL, IM_ERR_IO);
            }
            return -1;
        }

        return written;
    }

#if defined(CONFIG_DFS)
    if (file >= DFS_FD_OFFSET) {
        written = write(file, ptr, len);
        if (written < 0) {
            return newlib_record_dfs_errno(NULL, (int)written, false);
        }
        return written;
    }
#endif

    newlib_record_errno(NULL, IM_ERR_BAD_FILE);
    return -1;
}

ssize_t _read(int file, void *ptr, size_t len)
{
    ssize_t read_count;

    if ((ptr == NULL) && (len != 0U)) {
        newlib_record_errno(NULL, IM_ERR_INVALID_PARAM);
        return -1;
    }

    if (file == STDIN_FILENO) {
        newlib_record_errno(NULL, 0);
        read_count = newlib_port_stdin_read(ptr, len);
        if (read_count < 0) {
            if (newlib_get_recorded_errno() <= 0) {
                newlib_record_errno(NULL, IM_ERR_IO);
            }
            return -1;
        }

        return read_count;
    }

#if defined(CONFIG_DFS)
    if (file >= DFS_FD_OFFSET) {
        read_count = read(file, ptr, len);
        if (read_count < 0) {
            return newlib_record_dfs_errno(NULL, (int)read_count, false);
        }
        return read_count;
    }
#endif

    newlib_record_errno(NULL, IM_ERR_BAD_FILE);
    return -1;
}

int _close(int file)
{
    if (newlib_fd_is_stdio(file)) {
        return 0;
    }

#if defined(CONFIG_DFS)
    int ret;

    ret = close(file);
    if (ret < 0) {
        return newlib_record_dfs_errno(NULL, ret, false);
    }
    return 0;
#else
    newlib_record_errno(NULL, IM_ERR_BAD_FILE);
    return -1;
#endif
}

off_t _lseek(int file, off_t ptr, int dir)
{
    if (newlib_fd_is_stdio(file)) {
        newlib_record_errno(NULL, IM_ERR_ILLEGAL_SEEK);
        return (off_t)-1;
    }

#if defined(CONFIG_DFS)
    off_t ret;

    ret = lseek(file, ptr, dir);
    if (ret < 0) {
        (void)newlib_record_dfs_errno(NULL, (int)ret, false);
        return (off_t)-1;
    }
    return ret;
#else
    (void)ptr;
    (void)dir;
    newlib_record_errno(NULL, IM_ERR_BAD_FILE);
    return (off_t)-1;
#endif
}

int _fstat(int file, struct stat *buf)
{
    if (buf == NULL) {
        newlib_record_errno(NULL, IM_ERR_INVALID_PARAM);
        return -1;
    }

    if (newlib_fd_is_stdio(file)) {
        buf->st_mode = S_IFCHR;
        buf->st_blksize = 0;
        buf->st_size = 0;
        return 0;
    }

#if defined(CONFIG_DFS)
    int ret;

    ret = fstat(file, buf);
    if (ret < 0) {
        return newlib_record_dfs_errno(NULL, ret, false);
    }
    return 0;
#else
    newlib_record_errno(NULL, IM_ERR_BAD_FILE);
    return -1;
#endif
}

int _isatty(int file)
{
    if (newlib_fd_is_stdio(file)) {
        return 1;
    }

    newlib_record_errno(NULL, IM_ERR_NOT_TTY);
    return 0;
}

void *_sbrk(ptrdiff_t incr)
{
#if defined(CONFIG_OS_FREERTOS_USE_HEAP4)
    (void)incr;

    newlib_record_errno(NULL, IM_ERR_NO_MEMORY);
    return (void *)-1;
#else
    uintptr_t heap_start;
    uintptr_t heap_end;
    uintptr_t current_break;
    uintptr_t next_break;

    heap_start = (uintptr_t)&_user_heap_start;
    /*
     * Allocations can happen before core_v1_early_init(), for example when
     * newlib initializes a recursive stdio lock. Resolve the runtime PSRAM
     * size here as well so such early allocations still get the full heap.
     * im_heap_init() is idempotent.
     */
    (void)im_heap_init();
    heap_end = im_heap_get_end();

#if defined(CONFIG_RAMDISK_DEVICE_MAPPED_PRE_LOAD)
    if ((heap_end >= heap_start) &&
        ((uintptr_t)_mapped_rtosdata_size <= (heap_end - heap_start))) {
        heap_end -= (uintptr_t)_mapped_rtosdata_size;
    }
#endif

    if (s_newlib_heap_break == NULL) {
        s_newlib_heap_break = (char *)heap_start;
    }

    current_break = (uintptr_t)s_newlib_heap_break;

    if (incr >= 0) {
        if ((uintptr_t)incr > (heap_end - current_break)) {
            newlib_record_errno(NULL, IM_ERR_NO_MEMORY);
            return (void *)-1;
        }
    } else {
        if ((uintptr_t)(-incr) > (current_break - heap_start)) {
            newlib_record_errno(NULL, IM_ERR_NO_MEMORY);
            return (void *)-1;
        }
    }

    next_break = current_break + (uintptr_t)incr;
    s_newlib_heap_break = (char *)next_break;
    return (void *)current_break;
#endif
}

void _exit(int exit_status)
{
    (void)exit_status;

    for (;;) {
        __asm__ volatile("wfi");
    }
}

void _exit_r(struct _reent *reent, int exit_status)
{
    (void)reent;
    _exit(exit_status);
}

int _kill(int pid, int sig)
{
    (void)pid;
    (void)sig;

    newlib_record_errno(NULL, IM_ERR_UNSUPPORTED);
    return -1;
}

int _getpid(void)
{
    return 1;
}

int _open(const char *name, int flags, int mode)
{
#if defined(CONFIG_DFS)
    int fd;

    fd = open(name, flags, (mode_t)mode);
    if (fd < 0) {
        return newlib_record_dfs_errno(NULL, fd, false);
    }

    return fd;
#else
    (void)name;
    (void)flags;
    (void)mode;

    newlib_record_errno(NULL, IM_ERR_UNSUPPORTED);
    return -1;
#endif
}

int _stat(const char *path, struct stat *buf)
{
#if defined(CONFIG_DFS)
    int ret;

    ret = stat(path, buf);
    if (ret < 0) {
        return newlib_record_dfs_errno(NULL, ret, false);
    }
    return 0;
#else
    (void)path;
    (void)buf;
    newlib_record_errno(NULL, IM_ERR_UNSUPPORTED);
    return -1;
#endif
}

int _unlink(const char *path)
{
#if defined(CONFIG_DFS)
    int ret;

    ret = unlink(path);
    if (ret < 0) {
        return newlib_record_dfs_errno(NULL, ret, false);
    }
    return 0;
#else
    (void)path;
    newlib_record_errno(NULL, IM_ERR_UNSUPPORTED);
    return -1;
#endif
}

int _rmdir(const char *path)
{
#if defined(CONFIG_DFS)
    int ret;

    ret = rmdir(path);
    if (ret < 0) {
        return newlib_record_dfs_errno(NULL, ret, false);
    }
    return 0;
#else
    return _unlink(path);
#endif
}

int _rmdir_r(struct _reent *reent, const char *path)
{
    int err;
    int ret;

    ret = _rmdir(path);
    if (ret < 0) {
        err = newlib_get_recorded_errno();
        if (err <= 0) {
            err = IM_ERR_IO;
        }
        newlib_record_errno(reent, err);
    }

    return ret;
}

int _rename(const char *old_path, const char *new_path)
{
#if defined(CONFIG_DFS)
    int ret;

    ret = rename(old_path, new_path);
    if (ret < 0) {
        return newlib_record_dfs_errno(NULL, ret, false);
    }
    return 0;
#else
    (void)old_path;
    (void)new_path;
    newlib_record_errno(NULL, IM_ERR_UNSUPPORTED);
    return -1;
#endif
}

int _mkdir(const char *path, mode_t mode)
{
#if defined(CONFIG_DFS)
    int ret;

    ret = mkdir(path, mode);
    if (ret < 0) {
        return newlib_record_dfs_errno(NULL, ret, false);
    }
    return 0;
#else
    (void)path;
    (void)mode;
    newlib_record_errno(NULL, IM_ERR_UNSUPPORTED);
    return -1;
#endif
}

void __malloc_lock(struct _reent *reent)
{
    irq_flags_t flags;

    (void)reent;

    local_irq_save(flags);

    if (s_newlib_malloc_lock_nesting == 0U) {
        s_newlib_malloc_irq_flags = flags;
    }
    s_newlib_malloc_lock_nesting++;
}

void __malloc_unlock(struct _reent *reent)
{
    (void)reent;

    if (s_newlib_malloc_lock_nesting == 0U) {
        return;
    }

    s_newlib_malloc_lock_nesting--;
    if (s_newlib_malloc_lock_nesting == 0U) {
        local_irq_restore(s_newlib_malloc_irq_flags);
    }
}
