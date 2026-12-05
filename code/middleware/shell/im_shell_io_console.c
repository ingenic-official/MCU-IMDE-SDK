#include "im_shell_internal.h"

#include "driver_console.h"

static error_code_t im_shell_console_read_byte(uint8_t *data_out, void *user_ctx)
{
    (void)user_ctx;

    return driver_console_read_byte(data_out);
}

static error_code_t im_shell_console_write(const uint8_t *data,
                                           size_t data_len,
                                           void *user_ctx)
{
    (void)user_ctx;

    return driver_console_write_buffer(data, data_len);
}

static const im_shell_io_t s_shell_console_io = {
    .read_byte = im_shell_console_read_byte,
    .write = im_shell_console_write,
    .user_ctx = NULL,
};

const im_shell_io_t *im_shell_console_io_get(void)
{
    return &s_shell_console_io;
}
