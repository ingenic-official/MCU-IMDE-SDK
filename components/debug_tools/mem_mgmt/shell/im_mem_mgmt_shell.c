/**
 * @file im_mem_mgmt_shell.c
 * @brief Shell command for the mem_mgmt component.
 *
 * The handler runs in the shell task, so it may call the printing API directly.
 * Output goes to stdout through printf, the same channel the shell uses.
 */
#include <stdio.h>
#include <string.h>

#include "im_shell.h"

#include "mem_mgmt.h"
#include "im_mem_mgmt_shell.h"

static void im_mem_mgmt_shell_help(void)
{
    printf("Usage: mem_mgmt [module | help]\n");
    printf("  mem_mgmt             print every registered module\n");
    printf("  mem_mgmt <module>    print one module\n");
}

static int im_mem_mgmt_shell_handler(int argc, char *argv[], void *user_ctx)
{
    (void)user_ctx;

    if (argc < 2) {
        im_mem_mgmt_print_all();
        return 0;
    }

    if (strcmp(argv[1], "help") == 0) {
        im_mem_mgmt_shell_help();
        return 0;
    }

    if (im_mem_mgmt_print_module(argv[1]) != 0) {
        return -1;
    }
    return 0;
}

static const im_shell_command_t s_im_mem_mgmt_command = {
    .name    = "mem_mgmt",
    .usage   = "mem_mgmt [module | help]",
    .help    = "print per-module memory accounting",
    .handler = im_mem_mgmt_shell_handler,
    .user_ctx = NULL,
};

error_code_t im_shell_cmd_mem_mgmt_register(void)
{
    return im_shell_register_command(&s_im_mem_mgmt_command);
}
