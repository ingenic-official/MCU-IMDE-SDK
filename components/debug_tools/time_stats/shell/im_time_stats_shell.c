/**
 * @file im_time_stats_shell.c
 * @brief Shell command for the time_stats component.
 *
 * The handler runs in the shell task, so it may call the printing API directly.
 * Output goes to stdout through printf, the same channel the shell uses.
 */
#include <stdio.h>
#include <string.h>

#include "im_shell.h"

#include "time_statistics.h"
#include "im_time_stats_shell.h"

static void im_time_stats_shell_help(void)
{
    printf("Usage: time_stats [module | clean <module> | help]\n");
    printf("  time_stats                  print every registered module\n");
    printf("  time_stats <module>         print one module\n");
    printf("  time_stats clean <module>   clear the counters of one module\n");
}

static int im_time_stats_shell_handler(int argc, char *argv[], void *user_ctx)
{
    (void)user_ctx;

    if (argc < 2) {
        im_time_stats_print_all();
        return 0;
    }

    if (strcmp(argv[1], "help") == 0) {
        im_time_stats_shell_help();
        return 0;
    }

    if (strcmp(argv[1], "clean") == 0) {
        if (argc < 3) {
            im_time_stats_shell_help();
            return -1;
        }
        im_time_stats_clean_module_count(argv[2]);
        return 0;
    }

    if (im_time_stats_print_module(argv[1]) != 0) {
        printf("module not registered: %s\n", argv[1]);
        return -1;
    }
    return 0;
}

static const im_shell_command_t s_im_time_stats_command = {
    .name    = "time_stats",
    .usage   = "time_stats [module | clean <module> | help]",
    .help    = "print per-stage timing statistics",
    .handler = im_time_stats_shell_handler,
    .user_ctx = NULL,
};

error_code_t im_shell_cmd_time_stats_register(void)
{
    return im_shell_register_command(&s_im_time_stats_command);
}
