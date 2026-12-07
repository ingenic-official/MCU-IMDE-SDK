#include "../../im_shell_internal.h"
#include "sysmonitor_task.h"

#include <string.h>

#include "im_time.h"

#ifndef CONFIG_MIDDLEWARE_SHELL_SYSMONITOR_TOP_INTERVAL_S
#define CONFIG_MIDDLEWARE_SHELL_SYSMONITOR_TOP_INTERVAL_S 3U
#endif

#define IM_SHELL_TOP_DEFAULT_INTERVAL_S CONFIG_MIDDLEWARE_SHELL_SYSMONITOR_TOP_INTERVAL_S
#define IM_SHELL_TOP_MAX_INTERVAL_S 3600U
#define IM_SHELL_TOP_MAX_COUNT 1000U
#define IM_SHELL_TOP_TASK_STACK_SIZE 2048U
#define IM_SHELL_TOP_TASK_STACK_WORDS \
    ((IM_SHELL_TOP_TASK_STACK_SIZE + sizeof(StackType_t) - 1U) / \
     sizeof(StackType_t))
#define IM_SHELL_TOP_ANSI_CLEAR_HOME "\033[2J\033[H"
#define IM_SHELL_TOP_ANSI_HIDE_CURSOR "\033[?25l"
#define IM_SHELL_TOP_ANSI_SHOW_CURSOR "\033[?25h"

typedef struct {
    uint64_t runtime_us;
    TaskHandle_t handle;
    UBaseType_t id;
} im_shell_top_previous_t;

static im_shell_sysmonitor_snapshot_t s_top_snapshot;
static im_shell_top_previous_t s_previous[IM_SHELL_SYSMONITOR_MAX_TASKS];
static struct {
    uint64_t total_us;
    uint64_t due_us;
    UBaseType_t previous_count;
    TaskHandle_t task_handle;
    uint16_t interval_s;
    uint16_t remaining;
    volatile bool active;
} s_top;

static void im_shell_cmd_top_task(void *user_ctx);
static void im_shell_cmd_top_poll(void *user_ctx);
static void im_shell_cmd_top_foreground_finish(void);
static void im_shell_cmd_top_foreground_cancel(void *user_ctx);
static void im_shell_cmd_top_cancel(void *user_ctx);

static const im_shell_foreground_op_t s_top_foreground_operation = {
    .poll = im_shell_cmd_top_poll,
    .cancel = im_shell_cmd_top_foreground_cancel,
    .user_ctx = NULL,
};

static const im_shell_background_op_t s_top_background_operation = {
    .cancel = im_shell_cmd_top_cancel,
    .user_ctx = NULL,
};

static bool im_shell_cmd_top_parse(const char *text, uint32_t max, uint16_t *out)
{
    uint32_t value = 0U;

    if (*text == '\0') {
        return false;
    }
    while (*text != '\0') {
        uint32_t digit = (uint32_t)(unsigned char)*text++ - (uint32_t)'0';

        if ((digit > 9U) || (value > (max - digit) / 10U)) {
            return false;
        }
        value = value * 10U + digit;
    }
    if (value == 0U) {
        return false;
    }
    *out = (uint16_t)value;
    return true;
}

static uint64_t im_shell_cmd_top_delta(const TaskStatus_t *task)
{
    UBaseType_t index;
    uint64_t current = (uint64_t)task->ulRunTimeCounter;

    for (index = 0U; index < s_top.previous_count; index++) {
        if ((task->xTaskNumber == s_previous[index].id) &&
            (task->xHandle == s_previous[index].handle)) {
            return (current >= s_previous[index].runtime_us) ?
                   current - s_previous[index].runtime_us : 0ULL;
        }
    }
    return current;
}

static void im_shell_cmd_top_save(const im_shell_sysmonitor_snapshot_t *snapshot)
{
    UBaseType_t index;

    for (index = 0U; index < snapshot->count; index++) {
        s_previous[index].runtime_us = snapshot->tasks[index].ulRunTimeCounter;
        s_previous[index].handle = snapshot->tasks[index].xHandle;
        s_previous[index].id = snapshot->tasks[index].xTaskNumber;
    }
    s_top.previous_count = snapshot->count;
    s_top.total_us = snapshot->total_us;
}

static void im_shell_cmd_top_print(im_shell_sysmonitor_snapshot_t *snapshot,
                                  uint64_t elapsed_us, bool cumulative,
                                  bool refresh_screen)
{
    TaskHandle_t idle = xTaskGetIdleTaskHandle();
    uint64_t idle_us = 0ULL;
    bool idle_found = false;
    UBaseType_t index;
    char duration[IM_SHELL_SYSMONITOR_RUNTIME_SIZE];

    im_shell_output_lock();
    if (refresh_screen) {
        (void)im_shell_write_string(IM_SHELL_TOP_ANSI_CLEAR_HOME);
    }
    for (index = 1U; index < snapshot->count; index++) {
        uint8_t item = snapshot->order[index];
        UBaseType_t pos = index;

        while ((pos > 0U) &&
               (snapshot->tasks[snapshot->order[pos - 1U]].ulRunTimeCounter <
                snapshot->tasks[item].ulRunTimeCounter)) {
            snapshot->order[pos] = snapshot->order[pos - 1U];
            pos--;
        }
        snapshot->order[pos] = item;
    }

    for (index = 0U; index < snapshot->count; index++) {
        if (snapshot->tasks[index].xHandle == idle) {
            idle_us = snapshot->tasks[index].ulRunTimeCounter;
            idle_found = true;
            break;
        }
    }

    im_shell_sysmonitor_format_runtime(elapsed_us, duration, sizeof(duration));
    im_shell_printf("%sCPU Monitor | %s: %s\r\n",
                    refresh_screen ? "" : "\r\n",
                    cumulative ? "Since boot" : "Sample", duration);
    if (idle_found && (elapsed_us != 0ULL)) {
        uint32_t idle_pct = im_shell_sysmonitor_percent(idle_us, elapsed_us);
        uint32_t load_pct = 10000U - idle_pct;

        im_shell_printf("Load: %lu.%02lu%%  Idle: %lu.%02lu%%  Tasks: %lu\r\n",
                        (unsigned long)(load_pct / 100U),
                        (unsigned long)(load_pct % 100U),
                        (unsigned long)(idle_pct / 100U),
                        (unsigned long)(idle_pct % 100U),
                        (unsigned long)snapshot->count);
    } else {
        im_shell_printf("Load: N/A  Idle: N/A  Tasks: %lu\r\n",
                        (unsigned long)snapshot->count);
    }
    im_shell_printf("  ID State  Pri   CPU%% CPU Time       Name\r\n");
    im_shell_printf("---- ------ --- ------ -------------- ----\r\n");
    for (index = 0U; index < snapshot->count; index++) {
        const TaskStatus_t *task = &snapshot->tasks[snapshot->order[index]];
        uint32_t pct = im_shell_sysmonitor_percent(task->ulRunTimeCounter,
                                                  elapsed_us);
        char runtime[IM_SHELL_SYSMONITOR_RUNTIME_SIZE];

        im_shell_sysmonitor_format_runtime(task->ulRunTimeCounter,
                                           runtime, sizeof(runtime));
        im_shell_printf("%4lu %-6s %3lu ",
                        (unsigned long)task->xTaskNumber,
                        im_shell_sysmonitor_task_state_name(task->eCurrentState),
                        (unsigned long)task->uxCurrentPriority);
        if (elapsed_us != 0ULL) {
            im_shell_printf("%3lu.%02lu ", (unsigned long)(pct / 100U),
                            (unsigned long)(pct % 100U));
        } else {
            im_shell_printf("   N/A ");
        }
        im_shell_printf("%-14s %s\r\n", runtime, task->pcTaskName);
    }
    im_shell_output_unlock();
}

static void im_shell_cmd_top_foreground_finish(void)
{
    (void)im_shell_write_string(IM_SHELL_TOP_ANSI_SHOW_CURSOR);
    s_top.previous_count = 0U;
    im_shell_foreground_finish();
}

static void im_shell_cmd_top_help(void)
{
    im_shell_printf("Usage: top [-t] | top [-b] [-d seconds] [-n samples]\r\n");
    im_shell_printf("  top          foreground monitor; Ctrl+C exits\r\n");
    im_shell_printf("  -b           background monitor; Shell remains usable\r\n");
    im_shell_printf("  -d 1..3600   sampling interval; Ctrl+C exits\r\n");
    im_shell_printf("  -n 1..1000   report exactly N samples\r\n");
    im_shell_printf("  -t           one cumulative report since boot\r\n");
    im_shell_printf("  default      sample every %u s\r\n",
                    IM_SHELL_TOP_DEFAULT_INTERVAL_S);
}

static int im_shell_cmd_top_handler(int argc, char *argv[], void *user_ctx)
{
    im_shell_sysmonitor_snapshot_t *snapshot;
    uint16_t interval_s = IM_SHELL_TOP_DEFAULT_INTERVAL_S;
    uint16_t count = 0U;
    bool interval_selected = false;
    bool total_selected = false;
    bool background_selected = false;
    int index;

    (void)user_ctx;
    if (im_shell_background_active() || im_shell_foreground_active()) {
        im_shell_printf("top: already running; Ctrl+C exits\r\n");
        return -1;
    }
    for (index = 1; index < argc; index++) {
        if (strcmp(argv[index], "--help") == 0) {
            im_shell_cmd_top_help();
            return 0;
        }
        if (strcmp(argv[index], "-t") == 0) {
            total_selected = true;
        } else if (strcmp(argv[index], "-b") == 0) {
            background_selected = true;
        } else if (strcmp(argv[index], "-d") == 0) {
            if ((index + 1 >= argc) ||
                !im_shell_cmd_top_parse(argv[index + 1],
                                       IM_SHELL_TOP_MAX_INTERVAL_S, &interval_s)) {
                im_shell_printf("top: -d requires seconds from 1 to 3600\r\n");
                return -1;
            }
            interval_selected = true;
            index++;
        } else if (strcmp(argv[index], "-n") == 0) {
            if ((index + 1 >= argc) ||
                !im_shell_cmd_top_parse(argv[index + 1],
                                       IM_SHELL_TOP_MAX_COUNT, &count)) {
                im_shell_printf("top: -n requires samples from 1 to 1000\r\n");
                return -1;
            }
            index++;
        } else {
            im_shell_printf("top: unknown option '%s'\r\n", argv[index]);
            im_shell_cmd_top_help();
            return -1;
        }
    }
    if (total_selected && interval_selected) {
        im_shell_printf("top: -t and -d cannot be combined\r\n");
        return -1;
    }
    if (total_selected && background_selected) {
        im_shell_printf("top: -t and -b cannot be combined\r\n");
        return -1;
    }
    if (total_selected && (count != 0U)) {
        im_shell_printf("top: -n cannot be combined with -t\r\n");
        return -1;
    }
    if (!total_selected && !interval_selected) {
        interval_selected = true;
    }

    snapshot = im_shell_sysmonitor_snapshot(&s_top_snapshot, "top");
    if (snapshot == NULL) {
        return -1;
    }
    if (!interval_selected) {
        im_shell_cmd_top_print(snapshot, snapshot->total_us, true, false);
        return 0;
    }

    im_shell_cmd_top_save(snapshot);
    s_top.interval_s = interval_s;
    s_top.remaining = count;
    if (background_selected) {
        if ((s_top.remaining != 0U) && (--s_top.remaining == 0U)) {
            im_shell_cmd_top_print(snapshot, snapshot->total_us, true, false);
            s_top.previous_count = 0U;
            return 0;
        }
        if (im_shell_background_start(&s_top_background_operation) != IM_OK) {
            im_shell_printf("top: background operation is busy\r\n");
            return -1;
        }
        s_top.active = true;
        if (s_top.task_handle == NULL) {
            BaseType_t task_ret;

            task_ret = xTaskCreate(
                im_shell_cmd_top_task,
                "im_top",
                (configSTACK_DEPTH_TYPE)IM_SHELL_TOP_TASK_STACK_WORDS,
                NULL,
                (configMAX_PRIORITIES > 1U) ? (tskIDLE_PRIORITY + 1U) : tskIDLE_PRIORITY,
                &s_top.task_handle);
            if (task_ret != pdPASS) {
                s_top.task_handle = NULL;
                s_top.active = false;
                im_shell_background_finish();
                im_shell_printf("top: unable to create monitor task\r\n");
                return -1;
            }
        }
        im_shell_cmd_top_print(snapshot, snapshot->total_us, true, false);
        (void)xTaskNotifyGive(s_top.task_handle);
        im_shell_printf("top: background sampling every %u s; Ctrl+C exits\r\n",
                        (unsigned int)interval_s);
        return 0;
    }

    if (im_shell_foreground_start(&s_top_foreground_operation) != IM_OK) {
        im_shell_printf("top: foreground operation is busy\r\n");
        return -1;
    }
    (void)im_shell_write_string(IM_SHELL_TOP_ANSI_HIDE_CURSOR);
    im_shell_cmd_top_print(snapshot, snapshot->total_us, true, true);
    if ((s_top.remaining != 0U) && (--s_top.remaining == 0U)) {
        im_shell_cmd_top_foreground_finish();
        return 0;
    }
    s_top.due_us = snapshot->total_us + (uint64_t)interval_s * 1000000ULL;
    return 0;
}

static void im_shell_cmd_top_foreground_cancel(void *user_ctx)
{
    (void)user_ctx;
    im_shell_cmd_top_foreground_finish();
}

static void im_shell_cmd_top_poll(void *user_ctx)
{
    im_shell_sysmonitor_snapshot_t *snapshot;
    UBaseType_t index;
    uint64_t elapsed_us;

    (void)user_ctx;
    if (sys_time_get_us() < s_top.due_us) {
        return;
    }
    snapshot = im_shell_sysmonitor_snapshot(&s_top_snapshot, "top");
    if (snapshot == NULL) {
        im_shell_cmd_top_foreground_finish();
        return;
    }
    if (snapshot->total_us <= s_top.total_us) {
        im_shell_cmd_top_foreground_finish();
        return;
    }
    elapsed_us = snapshot->total_us - s_top.total_us;
    {
        uint64_t deltas[IM_SHELL_SYSMONITOR_MAX_TASKS];

        for (index = 0U; index < snapshot->count; index++) {
            deltas[index] = im_shell_cmd_top_delta(&snapshot->tasks[index]);
        }
        im_shell_cmd_top_save(snapshot);
        for (index = 0U; index < snapshot->count; index++) {
            snapshot->tasks[index].ulRunTimeCounter = deltas[index];
        }
    }
    im_shell_cmd_top_print(snapshot, elapsed_us, false, true);
    if ((s_top.remaining != 0U) && (--s_top.remaining == 0U)) {
        im_shell_cmd_top_foreground_finish();
        return;
    }
    s_top.due_us = s_top.total_us + (uint64_t)s_top.interval_s * 1000000ULL;
    if (s_top.due_us <= sys_time_get_us()) {
        s_top.due_us = sys_time_get_us() +
                       (uint64_t)s_top.interval_s * 1000000ULL;
    }
}

static void im_shell_cmd_top_cancel(void *user_ctx)
{
    (void)user_ctx;
    s_top.active = false;
    if (s_top.task_handle != NULL) {
        (void)xTaskNotifyGive(s_top.task_handle);
    }
}

static void im_shell_cmd_top_task(void *user_ctx)
{
    (void)user_ctx;

    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (!s_top.active) {
            break;
        }

        while (s_top.active) {
            uint32_t interval_ms = (uint32_t)s_top.interval_s * 1000U;
            TickType_t ticks = pdMS_TO_TICKS(interval_ms);

            if ((interval_ms != 0U) && (ticks == 0U)) {
                ticks = 1U;
            }
            if (ulTaskNotifyTake(pdTRUE, ticks) != 0U) {
                break;
            }
            if (!s_top.active) {
                break;
            }

            {
                im_shell_sysmonitor_snapshot_t *snapshot;
                UBaseType_t index;
                uint64_t elapsed_us;
                uint64_t deltas[IM_SHELL_SYSMONITOR_MAX_TASKS];

                snapshot = im_shell_sysmonitor_snapshot(&s_top_snapshot, "top");
                if (snapshot == NULL) {
                    s_top.active = false;
                    break;
                }
                if (snapshot->total_us <= s_top.total_us) {
                    s_top.active = false;
                    break;
                }
                elapsed_us = snapshot->total_us - s_top.total_us;
                for (index = 0U; index < snapshot->count; index++) {
                    deltas[index] = im_shell_cmd_top_delta(&snapshot->tasks[index]);
                }
                im_shell_cmd_top_save(snapshot);
                for (index = 0U; index < snapshot->count; index++) {
                    snapshot->tasks[index].ulRunTimeCounter = deltas[index];
                }
                im_shell_cmd_top_print(snapshot, elapsed_us, false, false);
            }

            if ((s_top.remaining != 0U) && (--s_top.remaining == 0U)) {
                s_top.active = false;
            }
        }

        break;
    }

    s_top.previous_count = 0U;
    s_top.task_handle = NULL;
    s_top.active = false;
    if (im_shell_background_active()) {
        im_shell_background_finish();
    }
    vTaskDelete(NULL);
}

static const im_shell_command_t s_shell_top_command = {
    .name = "top",
    .usage = "top [-t] | top [-b] [-d seconds] [-n samples]",
    .help = "show CPU usage; foreground by default",
    .handler = im_shell_cmd_top_handler,
    .user_ctx = NULL,
};

error_code_t im_shell_cmd_top_register(void)
{
    return im_shell_register_command(&s_shell_top_command);
}
