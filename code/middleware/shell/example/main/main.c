/**
 * @file main.c
 * @brief Shell middleware example application.
 *
 * The SDK startup path (main/core_v1/init.c) calls im_shell_init() and
 * im_shell_start() before main() runs. im_shell_init() registers the built-in
 * commands and then calls the weak im_shell_custom_commands_register() hook;
 * the strong definition below adds the example commands to the console shell.
 */

#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdlib.h>

#include "im_error.h"
#include "im_log.h"
#include "im_shell.h"

/**
 * @brief Print a greeting.
 *
 * Usage: example_hello [name]
 */
static int shell_example_hello_handler(int argc, char *argv[], void *user_ctx)
{
    const char *name = (argc > 1) ? argv[1] : (const char *)user_ctx;

    im_shell_printf("hello %s\r\n", (name != NULL) ? name : "world");
    return 0;
}

/**
 * @brief Parse one signed integer argument.
 */
static bool shell_example_parse_int(const char *text, int *value_out)
{
    char *end = NULL;
    long value;

    if ((text == NULL) || (text[0] == '\0')) {
        return false;
    }

    errno = 0;
    value = strtol(text, &end, 0);
    if ((end == NULL) || (*end != '\0') || (errno == ERANGE) ||
        (value < INT_MIN) || (value > INT_MAX)) {
        return false;
    }

    *value_out = (int)value;
    return true;
}

/**
 * @brief Add two integer arguments.
 *
 * Usage: example_add <left> <right>
 */
static int shell_example_add_handler(int argc, char *argv[], void *user_ctx)
{
    int left;
    int right;

    (void)user_ctx;

    if ((argc != 3) ||
        !shell_example_parse_int(argv[1], &left) ||
        !shell_example_parse_int(argv[2], &right)) {
        im_shell_printf("usage: example_add <left> <right>\r\n");
        return -1;
    }

    im_shell_printf("%d + %d = %d\r\n", left, right, left + right);
    return 0;
}

static const im_shell_command_t s_shell_example_commands[] = {
    {
        .name = "example_hello",
        .usage = "example_hello [name]",
        .help = "print a greeting from the shell example",
        .handler = shell_example_hello_handler,
        .user_ctx = (void *)"shell",
    },
    {
        .name = "example_add",
        .usage = "example_add <left> <right>",
        .help = "add two integer values",
        .handler = shell_example_add_handler,
        .user_ctx = NULL,
    },
};

error_code_t im_shell_custom_commands_register(void)
{
    uint32_t command_count = sizeof(s_shell_example_commands) /
                             sizeof(s_shell_example_commands[0]);
    uint32_t index;

    for (index = 0U; index < command_count; index++) {
        error_code_t ret;

        ret = im_shell_register_command(&s_shell_example_commands[index]);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}

int main(void)
{
    IM_LOGI("shell example running; try example_hello or example_add 1 2");
    return 0;
}
