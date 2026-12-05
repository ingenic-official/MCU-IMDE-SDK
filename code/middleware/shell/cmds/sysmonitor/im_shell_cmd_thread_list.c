#include "../../im_shell_internal.h"
#include "sysmonitor_task.h"

#include <string.h>

static im_shell_sysmonitor_snapshot_t s_thread_list_snapshot;

static int im_shell_cmd_thread_list_handler(int argc, char *argv[], void *user_ctx)
{
    im_shell_sysmonitor_snapshot_t *snapshot;
    UBaseType_t index;

    (void)user_ctx;
    if (argc != 1) {
        im_shell_printf("Usage: thread_list\r\n");
        return ((argc == 2) && (strcmp(argv[1], "--help") == 0)) ? 0 : -1;
    }

    snapshot = im_shell_sysmonitor_snapshot(&s_thread_list_snapshot, "thread_list");
    if (snapshot == NULL) {
        return -1;
    }

    im_shell_printf("Threads: %lu    Stack values: bytes\r\n",
                    (unsigned long)snapshot->count);
    im_shell_printf("  ID State  Pri   Stack MinFree PeakUsed CPU Time       Name\r\n");
    im_shell_printf("---- ------ --- ------- ------- -------- -------------- ----\r\n");
    for (index = 0U; index < snapshot->count; index++) {
        const TaskStatus_t *task = &snapshot->tasks[snapshot->order[index]];
        size_t stack = im_shell_sysmonitor_stack_bytes(task);
        size_t min_free = im_shell_sysmonitor_stack_free_bytes(task);
        char runtime[IM_SHELL_SYSMONITOR_RUNTIME_SIZE];

        im_shell_sysmonitor_format_runtime((uint64_t)task->ulRunTimeCounter,
                                           runtime, sizeof(runtime));
        im_shell_printf("%4lu %-6s %3lu %7lu %7lu ",
                        (unsigned long)task->xTaskNumber,
                        im_shell_sysmonitor_task_state_name(task->eCurrentState),
                        (unsigned long)task->uxCurrentPriority,
                        (unsigned long)stack, (unsigned long)min_free);
        if ((stack == 0U) || (min_free > stack)) {
            im_shell_printf("%8s ", "N/A");
        } else {
            im_shell_printf("%8lu ", (unsigned long)(stack - min_free));
        }
        im_shell_printf("%-14s %s\r\n", runtime, task->pcTaskName);
    }
    return 0;
}

static const im_shell_command_t s_shell_thread_list_command = {
    .name = "thread_list",
    .usage = "thread_list",
    .help = "list tasks and stack watermarks",
    .handler = im_shell_cmd_thread_list_handler,
    .user_ctx = NULL,
};

error_code_t im_shell_cmd_thread_list_register(void)
{
    return im_shell_register_command(&s_shell_thread_list_command);
}
