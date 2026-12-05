#include "../im_shell_internal.h"

static int im_shell_cmd_echo_handler(int argc, char *argv[], void *user_ctx)
{
    int index;

    (void)user_ctx;

    for (index = 1; index < argc; index++) {
        if (index > 1) {
            im_shell_printf(" ");
        }
        im_shell_printf("%s", argv[index]);
    }
    im_shell_printf("\r\n");

    return 0;
}

static const im_shell_command_t s_shell_echo_command = {
    .name = "echo",
    .usage = "echo [args...]",
    .help = "print arguments",
    .handler = im_shell_cmd_echo_handler,
    .user_ctx = NULL,
};

error_code_t im_shell_cmd_echo_register(void)
{
    return im_shell_register_command(&s_shell_echo_command);
}
