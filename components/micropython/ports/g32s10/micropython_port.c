#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/stat.h>

#ifndef NO_QSTR
#include <os/os.h>
#include "driver_console.h"
#include "im_time.h"
#include <dfs_posix.h>
#if defined(CONFIG_IMVF)
#include "modimvf.h"
#endif
#endif

#include "py/builtin.h"
#include "py/compile.h"
#include "py/gc.h"
#include "py/mperrno.h"
#include "py/misc.h"
#include "py/mpstate.h"
#include "py/runtime.h"
#include "py/stream.h"
#include "py/stackctrl.h"
#include "shared/runtime/pyexec.h"

#include "micropython_port.h"

#ifndef CONFIG_MICROPYTHON_HEAP_SIZE
#define CONFIG_MICROPYTHON_HEAP_SIZE (128 * 1024)
#endif

#ifndef CONFIG_MICROPYTHON_STACK_LIMIT
#define CONFIG_MICROPYTHON_STACK_LIMIT (64 * 1024)
#endif

#ifndef CONFIG_MICROPYTHON_SCRIPT_MAX_SIZE
#define CONFIG_MICROPYTHON_SCRIPT_MAX_SIZE (64 * 1024)
#endif

static unsigned char g_micropython_heap[CONFIG_MICROPYTHON_HEAP_SIZE];

#if defined(CONFIG_APPLICATION_MICROPYTHON)
static bool g_micropython_running;
#endif

typedef struct {
    mp_obj_base_t base;
    int fd;
} mp_ingenic_file_obj_t;

static const mp_obj_type_t mp_ingenic_file_type;

static int micropython_errno_from_ret(void)
{
    return MP_EIO;
}

static mp_uint_t mp_ingenic_file_read(mp_obj_t self_in, void *buf, mp_uint_t size, int *errcode)
{
    mp_ingenic_file_obj_t *self = MP_OBJ_TO_PTR(self_in);

    if (self->fd < 0) {
        *errcode = MP_EBADF;
        return MP_STREAM_ERROR;
    }

    int ret = read(self->fd, buf, size);
    if (ret < 0) {
        *errcode = micropython_errno_from_ret();
        return MP_STREAM_ERROR;
    }

    return ret;
}

static mp_uint_t mp_ingenic_file_write(mp_obj_t self_in, const void *buf, mp_uint_t size, int *errcode)
{
    mp_ingenic_file_obj_t *self = MP_OBJ_TO_PTR(self_in);
    const char *data = buf;
    mp_uint_t done = 0;

    if (self->fd < 0) {
        *errcode = MP_EBADF;
        return MP_STREAM_ERROR;
    }

    while (done < size) {
        int ret = write(self->fd, data + done, size - done);
        if (ret < 0) {
            *errcode = micropython_errno_from_ret();
            return MP_STREAM_ERROR;
        }

        if (ret == 0) {
            *errcode = MP_EIO;
            return MP_STREAM_ERROR;
        }

        done += ret;
    }

    return done;
}

static mp_uint_t mp_ingenic_file_ioctl(mp_obj_t self_in, mp_uint_t request, uintptr_t arg, int *errcode)
{
    mp_ingenic_file_obj_t *self = MP_OBJ_TO_PTR(self_in);

    switch (request) {
    case MP_STREAM_FLUSH:
        if (self->fd >= 0 && fsync(self->fd) < 0) {
            *errcode = micropython_errno_from_ret();
            return MP_STREAM_ERROR;
        }
        return 0;

    case MP_STREAM_CLOSE:
        if (self->fd >= 0) {
            int fd = self->fd;
            self->fd = -1;
            if (close(fd) < 0) {
                *errcode = micropython_errno_from_ret();
                return MP_STREAM_ERROR;
            }
        }
        return 0;

    case MP_STREAM_SEEK: {
        if (self->fd < 0) {
            *errcode = MP_EBADF;
            return MP_STREAM_ERROR;
        }

        struct mp_stream_seek_t *seek = (struct mp_stream_seek_t *)arg;
        off_t ret = lseek(self->fd, seek->offset, seek->whence);
        if (ret < 0) {
            *errcode = micropython_errno_from_ret();
            return MP_STREAM_ERROR;
        }

        seek->offset = ret;
        return 0;
    }

    default:
        *errcode = MP_EINVAL;
        return MP_STREAM_ERROR;
    }
}

static const mp_stream_p_t mp_ingenic_file_stream_p = {
    .read = mp_ingenic_file_read,
    .write = mp_ingenic_file_write,
    .ioctl = mp_ingenic_file_ioctl,
};

static const mp_rom_map_elem_t mp_ingenic_file_locals_table[] = {
    { MP_ROM_QSTR(MP_QSTR_read), MP_ROM_PTR(&mp_stream_read_obj) },
    { MP_ROM_QSTR(MP_QSTR_write), MP_ROM_PTR(&mp_stream_write_obj) },
    { MP_ROM_QSTR(MP_QSTR_flush), MP_ROM_PTR(&mp_stream_flush_obj) },
    { MP_ROM_QSTR(MP_QSTR_close), MP_ROM_PTR(&mp_stream_close_obj) },
    { MP_ROM_QSTR(MP_QSTR_seek), MP_ROM_PTR(&mp_stream_seek_obj) },
    { MP_ROM_QSTR(MP_QSTR_tell), MP_ROM_PTR(&mp_stream_tell_obj) },
    { MP_ROM_QSTR(MP_QSTR___enter__), MP_ROM_PTR(&mp_identity_obj) },
    { MP_ROM_QSTR(MP_QSTR___exit__), MP_ROM_PTR(&mp_stream___exit___obj) },
    { MP_ROM_QSTR(MP_QSTR___del__), MP_ROM_PTR(&mp_stream_close_obj) },
};
static MP_DEFINE_CONST_DICT(mp_ingenic_file_locals, mp_ingenic_file_locals_table);

static MP_DEFINE_CONST_OBJ_TYPE(
    mp_ingenic_file_type,
    MP_QSTR_File,
    MP_TYPE_FLAG_NONE,
    protocol, &mp_ingenic_file_stream_p,
    locals_dict, &mp_ingenic_file_locals
);

static int micropython_execute_str(const char *str, size_t len)
{
    int ret;
    vstr_t vstr;

    vstr_init(&vstr, len + 1);
    vstr_add_strn(&vstr, str, len);
    ret = pyexec_vstr(&vstr, false) == PYEXEC_NORMAL_EXIT ? 0 : -1;
    vstr_clear(&vstr);

    return ret;
}

static int micropython_execute_file(const char *path)
{
    struct stat st;
    char *buf;
    int fd;
    int ret = -1;
    int offset = 0;

    if (stat(path, &st) < 0) {
        printf("micropython: stat %s failed\n", path);
        return -1;
    }

    if (st.st_size <= 0 || st.st_size > CONFIG_MICROPYTHON_SCRIPT_MAX_SIZE) {
        printf("micropython: invalid script size %ld: %s\n", (long)st.st_size, path);
        return -1;
    }

    fd = open(path, O_RDONLY, 0);
    if (fd < 0) {
        printf("micropython: open %s failed\n", path);
        return -1;
    }

    buf = malloc(st.st_size + 1);
    if (!buf) {
        printf("micropython: no memory for %s\n", path);
        close(fd);
        return -1;
    }

    while (offset < st.st_size) {
        int n = read(fd, buf + offset, st.st_size - offset);
        if (n <= 0) {
            printf("micropython: read %s failed\n", path);
            goto out;
        }
        offset += n;
    }

    buf[st.st_size] = '\0';
    ret = micropython_execute_str(buf, st.st_size);

out:
    free(buf);
    close(fd);
    return ret;
}

static int micropython_execute(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "-c") == 0) {
        return micropython_execute_str(argv[2], strlen(argv[2]));
    }

    if (argc >= 2) {
        return micropython_execute_file(argv[1]);
    }

    return pyexec_friendly_repl() == 0 ? 0 : -1;
}

int micropython_port_run(int argc, char **argv)
{
    int ret = -1;

#if defined(CONFIG_APPLICATION_MICROPYTHON)
    os_enter_critical();
    if (g_micropython_running) {
        os_exit_critical();
        return -1;
    }
    g_micropython_running = true;
    os_exit_critical();
#endif

    mp_stack_ctrl_init();
    mp_stack_set_limit(CONFIG_MICROPYTHON_STACK_LIMIT);

    gc_init(g_micropython_heap, g_micropython_heap + sizeof(g_micropython_heap));
    mp_init();

    nlr_buf_t nlr;
    if (nlr_push(&nlr) == 0) {
        ret = micropython_execute(argc, argv);
        nlr_pop();
    } else {
        mp_obj_print_exception(&mp_plat_print, MP_OBJ_FROM_PTR(nlr.ret_val));
        ret = -1;
    }

    mp_deinit();
#if defined(CONFIG_IMVF)
    micropython_imvf_cleanup();
#endif

#if defined(CONFIG_APPLICATION_MICROPYTHON)
    os_enter_critical();
    g_micropython_running = false;
    os_exit_critical();
#endif

    return ret;
}

mp_uint_t mp_hal_stdout_tx_strn(const char *str, size_t len)
{
    size_t out_len = len;

    while (len--) {
        driver_console_write_buffer((const uint8_t *)str++, 1);
    }

    return out_len;
}

int mp_hal_stdin_rx_chr(void)
{
    uint8_t ch;

    while (driver_console_read_byte(&ch) != IM_OK) {
        os_msleep(1);
    }

    return ch;
}

uintptr_t mp_hal_stdio_poll(uintptr_t poll_flags)
{
    return poll_flags;
}

mp_import_stat_t mp_import_stat(const char *path)
{
    struct stat st;

    if (stat(path, &st) < 0) {
        return MP_IMPORT_STAT_NO_EXIST;
    }

    return S_ISDIR(st.st_mode) ? MP_IMPORT_STAT_DIR : MP_IMPORT_STAT_FILE;
}

mp_obj_t mp_builtin_open(size_t n_args, const mp_obj_t *args, mp_map_t *kwargs)
{
    mp_arg_check_num(n_args, kwargs ? kwargs->used : 0, 1, 2, false);

    const char *path = mp_obj_str_get_str(args[0]);
    const char *mode = n_args >= 2 ? mp_obj_str_get_str(args[1]) : "r";
    int flags;

    if (strcmp(mode, "r") == 0 || strcmp(mode, "rb") == 0) {
        flags = O_RDONLY;
    } else if (strcmp(mode, "w") == 0 || strcmp(mode, "wb") == 0) {
        flags = O_WRONLY | O_CREAT | O_TRUNC;
    } else if (strcmp(mode, "a") == 0 || strcmp(mode, "ab") == 0) {
        flags = O_WRONLY | O_CREAT | O_APPEND;
    } else if (strcmp(mode, "r+") == 0 || strcmp(mode, "rb+") == 0 || strcmp(mode, "r+b") == 0) {
        flags = O_RDWR;
    } else if (strcmp(mode, "w+") == 0 || strcmp(mode, "wb+") == 0 || strcmp(mode, "w+b") == 0) {
        flags = O_RDWR | O_CREAT | O_TRUNC;
    } else if (strcmp(mode, "a+") == 0 || strcmp(mode, "ab+") == 0 || strcmp(mode, "a+b") == 0) {
        flags = O_RDWR | O_CREAT | O_APPEND;
    } else {
        mp_raise_ValueError(MP_ERROR_TEXT("unsupported file mode"));
    }

    int fd = open(path, flags, 0666);
    if (fd < 0) {
        mp_raise_OSError(MP_EIO);
    }

    mp_ingenic_file_obj_t *file = mp_obj_malloc_with_finaliser(mp_ingenic_file_obj_t, &mp_ingenic_file_type);
    file->fd = fd;

    return MP_OBJ_FROM_PTR(file);
}
MP_DEFINE_CONST_FUN_OBJ_KW(mp_builtin_open_obj, 1, mp_builtin_open);

mp_uint_t mp_hal_ticks_ms(void)
{
    return (mp_uint_t)sys_time_get_ms();
}

mp_uint_t mp_hal_ticks_us(void)
{
    return (mp_uint_t)sys_time_get_us();
}

mp_uint_t mp_hal_ticks_cpu(void)
{
    return (mp_uint_t)sys_time_get_us();
}

void mp_hal_delay_ms(mp_uint_t ms)
{
    os_msleep(ms);
}

#if defined(MICROPY_G32S10_ASYNCIO)
void mp_hal_wait_for_event(mp_int_t timeout_ms)
{
    if (timeout_ms == 0) {
        return;
    }

    /* There is no port event notifier yet. Yield in bounded slices so pending
     * interpreter events are checked without busy-spinning in select.poll(). */
    const mp_int_t max_wait_ms = 10;
    mp_int_t wait_ms = timeout_ms;
    if (wait_ms < 0 || wait_ms > max_wait_ms) {
        wait_ms = max_wait_ms;
    }
    os_msleep((unsigned int)wait_ms);
}
#endif

void mp_hal_set_interrupt_char(int c)
{
    (void)c;
}

void gc_collect(void)
{
    void *stack_dummy;
    void *stack_top = MP_STATE_THREAD(stack_top);

    gc_collect_start();

    if ((uintptr_t)&stack_dummy < (uintptr_t)stack_top) {
        gc_collect_root(&stack_dummy, ((uintptr_t)stack_top - (uintptr_t)&stack_dummy) / sizeof(void *));
    }

    gc_collect_end();
}

void nlr_jump_fail(void *val)
{
    printf("micropython: nlr_jump_fail %p\n", val);
    for (;;) {
        os_msleep(1000);
    }
}

MP_NORETURN void __fatal_error(const char *msg)
{
    printf("micropython fatal: %s\n", msg);
    for (;;) {
        os_msleep(1000);
    }
}
