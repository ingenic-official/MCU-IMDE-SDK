#ifndef IM_SHELL_SYSMONITOR_TASK_H
#define IM_SHELL_SYSMONITOR_TASK_H

#include <stddef.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

#define IM_SHELL_SYSMONITOR_MAX_TASKS CONFIG_MIDDLEWARE_SHELL_SYSMONITOR_MAX_TASKS
#define IM_SHELL_SYSMONITOR_RUNTIME_SIZE 32U

/**
 * @brief Bounded task snapshot workspace.
 *
 * One workspace is owned by each command. Names are copied while the scheduler
 * is suspended; no TCB/name pointer is dereferenced during output. Separate
 * workspaces allow top to run while thread_list is being used.
 */
typedef struct {
    TaskStatus_t tasks[IM_SHELL_SYSMONITOR_MAX_TASKS];
    char names[IM_SHELL_SYSMONITOR_MAX_TASKS][configMAX_TASK_NAME_LEN];
    uint8_t order[IM_SHELL_SYSMONITOR_MAX_TASKS];
    UBaseType_t count;
    uint64_t total_us;
} im_shell_sysmonitor_snapshot_t;

/**
 * @brief Capture the current FreeRTOS task state into a caller workspace.
 * @param snapshot Destination workspace; it must remain valid until use ends.
 * @param command Command name used in failure messages; must not be NULL.
 * @return snapshot on success, or NULL when the task list cannot be captured.
 * @note Call only from task context. This function must not be called from an
 *       interrupt because it suspends the scheduler while copying task data.
 */
im_shell_sysmonitor_snapshot_t *im_shell_sysmonitor_snapshot(
    im_shell_sysmonitor_snapshot_t *snapshot, const char *command);

/**
 * @brief Convert a FreeRTOS task state to the shell display string.
 * @param state FreeRTOS task state.
 * @return A static, null-terminated state name.
 */
const char *im_shell_sysmonitor_task_state_name(eTaskState state);

/**
 * @brief Format a microsecond runtime value for shell output.
 * @param runtime_us Runtime in microseconds.
 * @param buffer Destination character buffer.
 * @param buffer_size Size of buffer in bytes, including the terminator.
 * @note Output is truncated by snprintf-style formatting when the buffer is
 *       too small. The buffer must be writable and non-NULL when its size is
 *       nonzero.
 */
void im_shell_sysmonitor_format_runtime(uint64_t runtime_us,
                                       char *buffer, size_t buffer_size);

/**
 * @brief Calculate a percentage in hundredths of a percent.
 * @param value Numerator.
 * @param total Denominator.
 * @return Percentage from 0 to 10000; returns 0 when total is zero.
 */
uint32_t im_shell_sysmonitor_percent(uint64_t value, uint64_t total);

/**
 * @brief Return the usable byte span of a task stack.
 * @param task Task status captured by im_shell_sysmonitor_snapshot().
 * @return Usable stack span in bytes, or 0 for invalid stack bounds.
 */
size_t im_shell_sysmonitor_stack_bytes(const TaskStatus_t *task);

/**
 * @brief Return the task stack high-water mark in bytes.
 * @param task Task status captured by im_shell_sysmonitor_snapshot().
 * @return Lowest untouched stack space in bytes.
 */
size_t im_shell_sysmonitor_stack_free_bytes(const TaskStatus_t *task);

#endif /* IM_SHELL_SYSMONITOR_TASK_H */
