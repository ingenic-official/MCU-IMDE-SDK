#include "../../im_shell_internal.h"
#include "sysmonitor_task.h"

#include <stdio.h>

const char *im_shell_sysmonitor_task_state_name(eTaskState state)
{
    switch (state) {
    case eRunning:   return "RUN";
    case eReady:     return "READY";
    case eBlocked:   return "BLOCK";
    case eSuspended: return "SUSP";
    case eDeleted:   return "DELETE";
    default:        return "?";
    }
}

void im_shell_sysmonitor_format_runtime(uint64_t runtime_us,
                                       char *buffer, size_t buffer_size)
{
    uint64_t seconds = runtime_us / 1000000ULL;

    if (seconds == 0ULL) {
        (void)snprintf(buffer, buffer_size, "%lu.%03lums",
                       (unsigned long)(runtime_us / 1000ULL),
                       (unsigned long)(runtime_us % 1000ULL));
    } else if (seconds < 60ULL) {
        (void)snprintf(buffer, buffer_size, "%lu.%03lus",
                       (unsigned long)seconds,
                       (unsigned long)((runtime_us / 1000ULL) % 1000ULL));
    } else if (seconds < 86400ULL) {
        (void)snprintf(buffer, buffer_size, "%02lu:%02lu:%02lu",
                       (unsigned long)(seconds / 3600ULL),
                       (unsigned long)((seconds / 60ULL) % 60ULL),
                       (unsigned long)(seconds % 60ULL));
    } else {
        (void)snprintf(buffer, buffer_size, "%lluD-%02lu:%02lu:%02lu",
                       (unsigned long long)(seconds / 86400ULL),
                       (unsigned long)((seconds / 3600ULL) % 24ULL),
                       (unsigned long)((seconds / 60ULL) % 60ULL),
                       (unsigned long)(seconds % 60ULL));
    }
}

uint32_t im_shell_sysmonitor_percent(uint64_t value, uint64_t total)
{
    if (total == 0ULL) {
        return 0U;
    }
    if (value >= total) {
        return 10000U;
    }
    /* Preserve the ratio without overflowing the multiply, even near UINT64_MAX. */
    while (total > UINT64_MAX / 10000ULL) {
        value >>= 1;
        total >>= 1;
    }
    return (uint32_t)((value * 10000ULL) / total);
}

im_shell_sysmonitor_snapshot_t *im_shell_sysmonitor_snapshot(
    im_shell_sysmonitor_snapshot_t *snapshot, const char *command)
{
    configRUN_TIME_COUNTER_TYPE total = 0;
    UBaseType_t required;
    UBaseType_t index;

    /*
     * Stock uxTaskGetSystemState scans stack fill bytes with scheduling paused.
     * Keep sampling infrequent (top >= 1 s). Only data/name copies belong here;
     * formatting, sorting and console IO must run after xTaskResumeAll().
     */
    if ((snapshot == NULL) || (command == NULL)) {
        return NULL;
    }

    vTaskSuspendAll();
    required = uxTaskGetNumberOfTasks();
    snapshot->count = uxTaskGetSystemState(snapshot->tasks,
                                           IM_SHELL_SYSMONITOR_MAX_TASKS, &total);
    for (index = 0U; index < snapshot->count; index++) {
        const char *name = snapshot->tasks[index].pcTaskName;
        char *copy = snapshot->names[index];
        size_t pos = 0U;

        if (name == NULL) {
            name = "<unnamed>";
        }
        while ((pos + 1U < sizeof(snapshot->names[index])) && (name[pos] != '\0')) {
            /* Keep control bytes in task names from corrupting the terminal. */
            unsigned char c = (unsigned char)name[pos];
            copy[pos++] = ((c >= 0x20U) && (c < 0x7fU)) ? (char)c : '?';
        }
        copy[pos] = '\0';
        snapshot->tasks[index].pcTaskName = copy;
    }
    (void)xTaskResumeAll();
    snapshot->total_us = (uint64_t)total;

    if (snapshot->count == 0U) {
        if (required > IM_SHELL_SYSMONITOR_MAX_TASKS) {
            im_shell_printf("%s: %lu tasks exceed capacity %u\r\n", command,
                            (unsigned long)required, IM_SHELL_SYSMONITOR_MAX_TASKS);
            im_shell_printf("Increase MIDDLEWARE_SHELL_SYSMONITOR_MAX_TASKS.\r\n");
        } else {
            im_shell_printf("%s: task snapshot unavailable\r\n", command);
        }
        return NULL;
    }

    /* A stable ID order makes successive thread_list reports easy to compare. */
    for (index = 0U; index < snapshot->count; index++) {
        UBaseType_t pos = index;

        while ((pos > 0U) &&
               (snapshot->tasks[snapshot->order[pos - 1U]].xTaskNumber >
                snapshot->tasks[index].xTaskNumber)) {
            snapshot->order[pos] = snapshot->order[pos - 1U];
            pos--;
        }
        snapshot->order[pos] = (uint8_t)index;
    }
    return snapshot;
}

size_t im_shell_sysmonitor_stack_bytes(const TaskStatus_t *task)
{
    uintptr_t low = (uintptr_t)task->pxStackBase;
    uintptr_t high = (uintptr_t)task->pxEndOfStack;

    if ((low == 0U) || (high < low) ||
        ((high - low) > SIZE_MAX - sizeof(StackType_t))) {
        return 0U;
    }
    /*
     * FreeRTOS aligns pxEndOfStack down on this port: this is the usable span,
     * not necessarily the byte count originally requested from the allocator.
     */
    return (size_t)(high - low) + sizeof(StackType_t);
}

size_t im_shell_sysmonitor_stack_free_bytes(const TaskStatus_t *task)
{
    return (size_t)task->usStackHighWaterMark * sizeof(StackType_t);
}
