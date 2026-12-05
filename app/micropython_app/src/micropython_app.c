#include <stdio.h>
#include <os/os.h>

#include "FreeRTOS.h"
#include "task.h"

#include "im_error.h"

#include "micropython_app.h"
#include "micropython_port.h"

#if defined(CONFIG_MIDDLEWARE_SHELL)
#include <string.h>
#include "im_shell.h"
#endif

#include <dfs_posix.h>
#include "mpctl.h"

#ifndef CONFIG_MICROPYTHON_APP_STACK_SIZE
#define CONFIG_MICROPYTHON_APP_STACK_SIZE (96 * 1024)
#endif

static thread_ptr_t g_micropython_thread;

static const char *micropython_script_root(void)
{
    struct stat st;
    if (stat("/fs/micropython/dynamic/supervisor.py", &st) == 0 && S_ISREG(st.st_mode)) {
        return "/fs/micropython/dynamic";
    }
    return "/data/micropython/dynamic";
}

static void micropython_app_thread(void *arg)
{
    const char *root = micropython_script_root();
    char entry[MPCTL_PATH_SIZE];
    snprintf(entry, sizeof(entry), "%s/supervisor.py", root);
    char *argv[] = {
        "micropython",
        entry,
    };

    (void)arg;

    micropython_control_init(root);
    printf("micropython: script=%s\n", argv[1]);

    int ret = micropython_platform_init();
    if (ret != IM_OK) {
        printf("micropython: platform init failed, ret=%d\n", ret);
        goto out;
    }

    ret = micropython_port_run(2, argv);
    printf("micropython: script exit, ret=%d\n", ret);

out:
    micropython_control_shutdown();
    g_micropython_thread = NULL;
    (void)os_thread_detach(NULL);
    os_thread_delete(NULL);
}

int app_micropython(void)
{
    int ret = IM_OK;

    /* Publish the handle and priority before the application task can run. */
    vTaskSuspendAll();
    if (!g_micropython_thread) {
        g_micropython_thread = os_thread_create(
            "app_micropython",
            CONFIG_MICROPYTHON_APP_STACK_SIZE,
            micropython_app_thread,
            NULL);
        if (g_micropython_thread) {
            os_thread_set_priority(g_micropython_thread, OS_priority_normal);
        } else {
            ret = IM_ERR_NO_MEMORY;
            printf("micropython: create app thread failed\n");
        }
    }
    (void)xTaskResumeAll();
    return ret;
}

#if defined(CONFIG_MIDDLEWARE_SHELL)
static int micropython_shell(int argc, char *argv[], void *user_ctx)
{
    (void)user_ctx;
    if (argc == 2 && !strcmp(argv[1], "status")) {
        micropython_app_status_t status[MPCTL_MAX_APPS];
        bool ready;
        size_t count = micropython_app_status(status, MPCTL_MAX_APPS, &ready);
        printf("mp: manager=%s\n", ready ? "READY" : "UNAVAILABLE");
        for (size_t i = 0; i < count; ++i) {
            printf("%s state=%s request=%lu result=%s %s\n", status[i].app_id,
                status[i].state, (unsigned long)status[i].request_id,
                status[i].result, status[i].detail);
        }
        return 0;
    }
    const char *operation = NULL;
    if (argc == 4 && !strcmp(argv[1], "start")) {
        operation = "START";
    } else if (argc == 4 && !strcmp(argv[1], "replace")) {
        operation = "REPLACE";
    } else if (argc == 3 && !strcmp(argv[1], "stop")) {
        operation = "STOP";
    }
    if (!operation) {
        printf("Usage: mp start|replace <app_id> <path>; mp stop <app_id>; mp status\n");
        return -1;
    }
    uint32_t id;
    int ret = micropython_app_submit(operation, argv[2], argc == 4 ? argv[3] : NULL, &id);
    if (ret) {
        printf("mp: rejected ret=%d (check manager, arguments, files or queue capacity)\n", ret);
    } else {
        printf("mp: request=%lu QUEUED\n", (unsigned long)id);
    }
    return ret;
}

int micropython_shell_register(void)
{
    static const im_shell_command_t command = {
        .name = "mp",
        .usage = "mp start|replace <app_id> <path> | stop <app_id> | status",
        .help = "control cooperative MicroPython jobs",
        .handler = micropython_shell,
    };
    return im_shell_register_command(&command);
}
#endif
