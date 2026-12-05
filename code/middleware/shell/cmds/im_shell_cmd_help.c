#include "../im_shell_internal.h"

static int im_shell_cmd_help_handler(int argc, char *argv[], void *user_ctx)
{
    uint32_t index;
    uint32_t count;

    (void)argc;
    (void)argv;
    (void)user_ctx;

    count = im_shell_command_get_count();
    im_shell_printf("commands:\r\n");

    for (index = 0U; index < count; index++) {
        const im_shell_command_t *command;
        const char *usage;
        const char *help;

        command = im_shell_command_get(index);
        if (command == NULL) {
            continue;
        }

        usage = (command->usage != NULL) ? command->usage : command->name;
        help = (command->help != NULL) ? command->help : "";
        im_shell_printf("  %-16s %s\r\n", usage, help);
    }

    return 0;
}

static const im_shell_command_t s_shell_help_command = {
    .name = "help",
    .usage = "help",
    .help = "show command list",
    .handler = im_shell_cmd_help_handler,
    .user_ctx = NULL,
};

error_code_t im_shell_cmd_help_register(void)
{
    return im_shell_register_command(&s_shell_help_command);
}
