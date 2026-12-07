/**
 * @file im_shell_cmd_uptime.c
 * @brief Shell command that displays monotonic system uptime.
 */

#include "../im_shell_internal.h"

#include "common/im_time.h"

static int im_shell_cmd_uptime_handler(int argc, char *argv[], void *user_ctx)
{
    uint64_t uptime_us;
    uint64_t total_seconds;
    uint32_t days;
    uint32_t hours;
    uint32_t minutes;
    uint32_t seconds;

    (void)argc;
    (void)argv;
    (void)user_ctx;

    uptime_us = sys_time_get_us();
    total_seconds = uptime_us / 1000000ULL;
    days = (uint32_t)(total_seconds / 86400ULL);
    hours = (uint32_t)((total_seconds % 86400ULL) / 3600ULL);
    minutes = (uint32_t)((total_seconds % 3600ULL) / 60ULL);
    seconds = (uint32_t)(total_seconds % 60ULL);

    im_shell_printf("System uptime: %lu day%s, %lu hour%s, %lu min%s, %lu sec\r\n",
                    (unsigned long)days, (days == 1U) ? "" : "s",
                    (unsigned long)hours, (hours == 1U) ? "" : "s",
                    (unsigned long)minutes, (minutes == 1U) ? "" : "s",
                    (unsigned long)seconds, (seconds == 1U) ? "" : "s");

    return 0;
}

static const im_shell_command_t s_shell_uptime_command = {
    .name = "uptime",
    .usage = "uptime",
    .help = "show system uptime",
    .handler = im_shell_cmd_uptime_handler,
    .user_ctx = NULL,
};

error_code_t im_shell_cmd_uptime_register(void)
{
    return im_shell_register_command(&s_shell_uptime_command);
}
