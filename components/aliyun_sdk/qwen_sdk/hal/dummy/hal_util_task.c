#include "c_utils.h"
#include <assert.h>
#include "hal_util_task.h"

extern uint8_t _log_level;

__attribute__((weak)) void util_task_delete(util_task_t *task)
{
    UTIL_LOG_E("dummy");
    assert(0);
    return;
}

__attribute__((weak)) util_task_t * util_task_create(char *name, uint8_t prio, uint32_t stack_size, util_task_entry_func entry, void *p1)
{
    UTIL_LOG_E("dummy");
    assert(0);
    return NULL;
}

__attribute__((weak)) util_task_t * util_msg_task_create(util_task_entry_func entry, void *p1)
{
    UTIL_LOG_E("dummy");
    assert(0);
    return NULL;
}


