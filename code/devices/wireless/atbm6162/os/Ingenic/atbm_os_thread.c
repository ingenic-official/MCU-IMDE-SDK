/**
 * @file atbm_os_thread.c
 * @brief ATBM thread API — adapted for proj os/thread.h.
 */
#include "atbm_os_thread.h"
#include "atbm_os_debug.h"

#define ATBM_WIFI_STACK_SIZE  (8 * 1024)

pAtbm_thread_t atbm_createThread(const char *name,
                                 thread_func_t task,
                                 atbm_void *p_arg,
                                 int prio)
{
    thread_ptr_t th;

    th = os_thread_create(name, ATBM_WIFI_STACK_SIZE, task, p_arg);
    if (th == NULL) {
        iot_printf("\"%s\" thread create fail\n", name ? name : "?");
        return NULL;
    }
    os_thread_set_priority(th, (os_priority_id)prio);

    return th;
}

int atbm_stopThread(pAtbm_thread_t thread_id)
{
    os_thread_delete(thread_id);
    return 0;
}

int atbm_ThreadStopEvent(pAtbm_thread_t thread_id)
{
    (void)thread_id;
    return 0;
}

void *atbm_getCurThreadId(void)
{
    return (void *)os_thread_get_current();
}
