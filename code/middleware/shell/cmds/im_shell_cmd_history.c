#include "../im_shell_internal.h"

static int im_shell_cmd_history_handler(int argc, char *argv[], void *user_ctx)
{
    uint32_t index;
    uint32_t count;

    (void)argc;
    (void)argv;
    (void)user_ctx;

    count = im_shell_history_get_count();
    for (index = 0U; index < count; index++) {
        const char *line;

        line = im_shell_history_get(index);
        if (line != NULL) {
            im_shell_printf("%lu: %s\r\n", (unsigned long)(index + 1U), line);
        }
    }

    return 0;
}

static const im_shell_command_t s_shell_history_command = {
    .name = "history",
    .usage = "history",
    .help = "show command history",
    .handler = im_shell_cmd_history_handler,
    .user_ctx = NULL,
};

error_code_t im_shell_cmd_history_register(void)
{
    return im_shell_register_command(&s_shell_history_command);
}
