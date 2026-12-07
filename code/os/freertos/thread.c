#include <os/os.h>

#include <stddef.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "portmacro.h"
#include "semphr.h"
#include "task.h"

#include "im_time.h"

#define OS_THREAD_MAGIC 0x4F535448UL
#define OS_TLS_THREAD_INDEX 0

typedef struct {
    uint32_t magic;
    TaskHandle_t task_handle;
    SemaphoreHandle_t join_semaphore;
    thread_func_t entry;
    void *entry_arg;
    void *retval;
    void *user_data;
    struct console_device *console;
    uint64_t start_time_us;
    uint64_t end_time_us;
    uint64_t runtime_us;
    volatile uint8_t finished;
    uint8_t detached;
} os_thread_object_t;

static TickType_t os_timeout_ms_to_ticks(uint32_t timeout_ms)
{
    TickType_t ticks;

    if ((int32_t)timeout_ms == OS_TIMEOUT_NOT_LIMIT_MS) {
        return portMAX_DELAY;
    }

    ticks = pdMS_TO_TICKS(timeout_ms);
    if ((timeout_ms > 0U) && (ticks == 0U)) {
        ticks = 1U;
    }

    return ticks;
}

static UBaseType_t os_priority_to_task_priority(os_priority_id priority)
{
    UBaseType_t max_priority;

    max_priority = (UBaseType_t)(configMAX_PRIORITIES - 1);

    switch (priority) {
    case OS_priority_idle:
        return tskIDLE_PRIORITY;
    case OS_priority_low:
        return (max_priority >= 2U) ? 2U : max_priority;
    case OS_priority_normal:
        return (max_priority >= 3U) ? 3U : max_priority;
    case OS_priority_high:
        return (max_priority >= 4U) ? 4U : max_priority;
    case OS_priority_realtime:
        return max_priority;
    default:
        return (max_priority >= 3U) ? 3U : max_priority;
    }
}

static os_priority_id os_task_priority_to_priority(UBaseType_t task_priority)
{
    UBaseType_t max_priority;

    max_priority = (UBaseType_t)(configMAX_PRIORITIES - 1);

    if (task_priority == tskIDLE_PRIORITY) {
        return OS_priority_idle;
    }
    if (task_priority >= max_priority) {
        return OS_priority_realtime;
    }
    if (task_priority >= 4U) {
        return OS_priority_high;
    }
    if (task_priority >= 3U) {
        return OS_priority_normal;
    }
    return OS_priority_low;
}

static os_thread_object_t *os_thread_from_ptr(thread_ptr_t thread)
{
    os_thread_object_t *thread_obj;

    thread_obj = (os_thread_object_t *)thread;
    if (thread_obj == NULL) {
        return NULL;
    }
    if (thread_obj->magic != OS_THREAD_MAGIC) {
        return NULL;
    }
    return thread_obj;
}

static os_thread_object_t *os_thread_get_current_object(void)
{
    TaskHandle_t current_handle;

    if ((os_is_running() == 0) || (os_in_handler_mode() != 0)) {
        return NULL;
    }

    current_handle = xTaskGetCurrentTaskHandle();
    if (current_handle == NULL) {
        return NULL;
    }

    return (os_thread_object_t *)pvTaskGetThreadLocalStoragePointer(current_handle,
                                                                    OS_TLS_THREAD_INDEX);
}

static void os_thread_entry_wrapper(void *arg)
{
    os_thread_object_t *thread_obj;

    thread_obj = (os_thread_object_t *)arg;
    if (thread_obj == NULL) {
        vTaskDelete(NULL);
        return;
    }

    vTaskSetThreadLocalStoragePointer(NULL, OS_TLS_THREAD_INDEX, thread_obj);

    thread_obj->start_time_us = sys_time_get_us();
    thread_obj->entry(thread_obj->entry_arg);

    os_thread_delete(NULL);
}

thread_ptr_t os_thread_create(const char *thread_name,
                           unsigned int stack_depth,
                           thread_func_t thread_func,
                           void *data)
{
    os_thread_object_t *thread_obj;
    BaseType_t ret;
    size_t stack_depth_words;

    if (thread_func == NULL) {
        return NULL;
    }

    thread_obj = (os_thread_object_t *)pvPortMalloc(sizeof(*thread_obj));
    if (thread_obj == NULL) {
        return NULL;
    }

    thread_obj->magic = OS_THREAD_MAGIC;
    thread_obj->task_handle = NULL;
    thread_obj->join_semaphore = xSemaphoreCreateBinary();
    thread_obj->entry = thread_func;
    thread_obj->entry_arg = data;
    thread_obj->retval = NULL;
    thread_obj->user_data = data;
    thread_obj->console = NULL;
    thread_obj->start_time_us = sys_time_get_us();
    thread_obj->end_time_us = 0ULL;
    thread_obj->runtime_us = 0ULL;
    thread_obj->finished = 0U;
    thread_obj->detached = 0U;

    if (thread_obj->join_semaphore == NULL) {
        vPortFree(thread_obj);
        return NULL;
    }

    if (stack_depth == 0U) {
        stack_depth_words = (size_t)configMINIMAL_STACK_SIZE;
    } else {
        stack_depth_words =
            ((size_t)stack_depth + sizeof(StackType_t) - 1U) / sizeof(StackType_t);
        if (stack_depth_words < (size_t)configMINIMAL_STACK_SIZE) {
            stack_depth_words = (size_t)configMINIMAL_STACK_SIZE;
        }
    }

    ret = xTaskCreate(os_thread_entry_wrapper,
                      (thread_name != NULL) ? thread_name : "os_task",
                      (configSTACK_DEPTH_TYPE)stack_depth_words,
                      thread_obj,
                      os_priority_to_task_priority(OS_priority_normal),
                      &thread_obj->task_handle);
    if (ret != pdPASS) {
        vSemaphoreDelete(thread_obj->join_semaphore);
        vPortFree(thread_obj);
        return NULL;
    }

    vTaskSetThreadLocalStoragePointer(thread_obj->task_handle,
                                      OS_TLS_THREAD_INDEX,
                                      thread_obj);

    return (thread_ptr_t)thread_obj;
}

static void os_thread_free(os_thread_object_t *thread_obj)
{
    if (thread_obj->join_semaphore != NULL)
        vSemaphoreDelete(thread_obj->join_semaphore);
    thread_obj->magic = 0U;
    vPortFree(thread_obj);
}

void os_thread_delete(thread_ptr_t thread)
{
    os_thread_object_t *thread_obj = thread == NULL ?
        os_thread_get_current_object() : os_thread_from_ptr(thread);
    TaskHandle_t task_handle = NULL;
    int is_current = 0;
    int delete_task = 0;
    int free_object = 0;

    if (thread_obj == NULL)
        return;

    os_enter_critical();
    task_handle = thread_obj->task_handle;
    is_current = task_handle == xTaskGetCurrentTaskHandle();
    if (thread_obj->finished == 0U) {
        thread_obj->runtime_us = (uint64_t)ulTaskGetRunTimeCounter(task_handle);
        thread_obj->end_time_us = sys_time_get_us();
        thread_obj->finished = 1U;
        thread_obj->task_handle = NULL;
        if (is_current) {
            vTaskSetThreadLocalStoragePointer(NULL, OS_TLS_THREAD_INDEX, NULL);
        } else if (task_handle != NULL) {
            delete_task = 1;
        }
        if (thread_obj->detached) {
            free_object = 1;
        } else {
            /* Keep notification atomic with the finished-state transition;
             * the joiner owns the object after this semaphore is given. */
            (void)xSemaphoreGive(thread_obj->join_semaphore);
        }
    }
    os_exit_critical();

    if (delete_task)
        vTaskDelete(task_handle);
    if (free_object)
        os_thread_free(thread_obj);
    if (is_current)
        vTaskDelete(NULL);
}

int os_thread_detach(thread_ptr_t thread)
{
    os_thread_object_t *thread_obj = thread == NULL ?
        os_thread_get_current_object() : os_thread_from_ptr(thread);
    int free_object = 0;

    if (thread_obj == NULL)
        return -1;
    os_enter_critical();
    if (thread_obj->detached) {
        os_exit_critical();
        return -1;
    }
    thread_obj->detached = 1U;
    if (thread_obj->finished)
        free_object = 1;
    os_exit_critical();

    if (free_object)
        os_thread_free(thread_obj);
    return 0;
}

void os_thread_set_retval(thread_ptr_t thread, void *retval)
{
    os_thread_object_t *thread_obj;

    if (thread == NULL) {
        thread_obj = os_thread_get_current_object();
    } else {
        thread_obj = os_thread_from_ptr(thread);
    }

    if (thread_obj == NULL) {
        return;
    }

    thread_obj->retval = retval;
}

int os_thread_join(thread_ptr_t thread, void **retval)
{
    os_thread_object_t *thread_obj;
    os_thread_object_t *current_obj;
    BaseType_t wait_ret;

    thread_obj = os_thread_from_ptr(thread);
    if (thread_obj == NULL) {
        return -1;
    }

    current_obj = os_thread_get_current_object();
    if (current_obj == thread_obj) {
        return -1;
    }

    if (thread_obj->join_semaphore == NULL || thread_obj->detached) {
        return -1;
    }

    wait_ret = xSemaphoreTake(thread_obj->join_semaphore, portMAX_DELAY);
    if (wait_ret != pdTRUE) {
        return -1;
    }

    if (retval != NULL) {
        *retval = thread_obj->retval;
    }

    vSemaphoreDelete(thread_obj->join_semaphore);
    thread_obj->join_semaphore = NULL;
    thread_obj->magic = 0U;
    vPortFree(thread_obj);
    return 0;
}

void os_thread_set_priority(thread_ptr_t thread, os_priority_id priority)
{
    os_thread_object_t *thread_obj;
    UBaseType_t task_priority;

    if (os_priority_is_valid(priority) == 0) {
        return;
    }

    if (thread == NULL) {
        thread_obj = os_thread_get_current_object();
    } else {
        thread_obj = os_thread_from_ptr(thread);
    }

    if ((thread_obj == NULL) || (thread_obj->task_handle == NULL)) {
        return;
    }

    task_priority = os_priority_to_task_priority(priority);
    if (uxTaskPriorityGet(thread_obj->task_handle) == task_priority) {
        return;
    }

    vTaskPrioritySet(thread_obj->task_handle, task_priority);
}

os_priority_id os_thread_get_priority(thread_ptr_t thread)
{
    os_thread_object_t *thread_obj;
    UBaseType_t task_priority;

    if (thread == NULL) {
        thread_obj = os_thread_get_current_object();
    } else {
        thread_obj = os_thread_from_ptr(thread);
    }

    if ((thread_obj == NULL) || (thread_obj->task_handle == NULL)) {
        return OS_priority_err;
    }

    task_priority = uxTaskPriorityGet(thread_obj->task_handle);
    return os_task_priority_to_priority(task_priority);
}

void os_thread_suspend(thread_ptr_t thread)
{
    os_thread_object_t *thread_obj;

    if (thread == NULL) {
        vTaskSuspend(NULL);
        return;
    }

    thread_obj = os_thread_from_ptr(thread);
    if ((thread_obj == NULL) || (thread_obj->task_handle == NULL)) {
        return;
    }

    vTaskSuspend(thread_obj->task_handle);
}

const char *os_thread_get_name(thread_ptr_t thread)
{
    os_thread_object_t *thread_obj;

    if (thread == NULL) {
        thread_obj = os_thread_get_current_object();
    } else {
        thread_obj = os_thread_from_ptr(thread);
    }

    if ((thread_obj == NULL) || (thread_obj->task_handle == NULL)) {
        return NULL;
    }

    return pcTaskGetName(thread_obj->task_handle);
}

void os_thread_resume(thread_ptr_t thread)
{
    os_thread_object_t *thread_obj;

    thread_obj = os_thread_from_ptr(thread);
    if ((thread_obj == NULL) || (thread_obj->task_handle == NULL)) {
        return;
    }

    if (os_in_handler_mode() != 0) {
        BaseType_t need_switch;

        need_switch = xTaskResumeFromISR(thread_obj->task_handle);
        portYIELD_FROM_ISR(need_switch);
        return;
    }

    vTaskResume(thread_obj->task_handle);
}

void os_thread_yield(void)
{
    if ((os_is_running() == 0) || (os_in_handler_mode() != 0)) {
        return;
    }

    taskYIELD();
}

os_thread_state_id os_thread_get_state(thread_ptr_t thread)
{
    os_thread_object_t *thread_obj;
    eTaskState state;

    thread_obj = os_thread_from_ptr(thread);
    if (thread_obj == NULL) {
        return OS_thread_err;
    }

    if ((thread_obj->finished != 0U) || (thread_obj->task_handle == NULL)) {
        return OS_thread_deleted;
    }

    state = eTaskGetState(thread_obj->task_handle);
    switch (state) {
    case eRunning:
        return OS_thread_running;
    case eReady:
        return OS_thread_ready;
    case eBlocked:
        return OS_thread_blocked;
    case eSuspended:
        return OS_thread_suspended;
    case eDeleted:
        return OS_thread_deleted;
    default:
        return OS_thread_err;
    }
}

thread_ptr_t os_thread_get_current(void)
{
    return (thread_ptr_t)os_thread_get_current_object();
}

int os_thread_is_suspend(thread_ptr_t thread)
{
    return (os_thread_get_state(thread) == OS_thread_suspended) ? 1 : 0;
}

int os_thread_is_ready(thread_ptr_t thread)
{
    return (os_thread_get_state(thread) == OS_thread_ready) ? 1 : 0;
}

int os_thread_is_deleted(thread_ptr_t thread)
{
    return (os_thread_get_state(thread) == OS_thread_deleted) ? 1 : 0;
}

void os_thread_wait(void)
{
    (void)os_thread_wait_timeout((uint32_t)OS_TIMEOUT_NOT_LIMIT_MS);
}

int os_thread_wait_timeout(uint32_t ms)
{
    uint32_t notify_count;

    if (os_in_handler_mode() != 0) {
        return -1;
    }

    if (os_is_running() == 0) {
        if ((int32_t)ms != OS_TIMEOUT_NOT_LIMIT_MS) {
            sys_time_delay_ms(ms);
        }
        return -1;
    }

    notify_count = (uint32_t)ulTaskNotifyTake(pdTRUE, os_timeout_ms_to_ticks(ms));
    return (notify_count > 0U) ? 0 : -1;
}

int os_thread_wait_until(uint64_t end)
{
    return os_thread_wait_timeout(systick_us_to_timeout(end));
}

void os_thread_wakeup(thread_ptr_t thread)
{
    os_thread_object_t *thread_obj;

    thread_obj = os_thread_from_ptr(thread);
    if ((thread_obj == NULL) || (thread_obj->task_handle == NULL)) {
        return;
    }

    if (os_in_handler_mode() != 0) {
        BaseType_t need_switch;

        need_switch = pdFALSE;
        vTaskNotifyGiveFromISR(thread_obj->task_handle, &need_switch);
        portYIELD_FROM_ISR(need_switch);
        return;
    }

    xTaskNotifyGive(thread_obj->task_handle);
}

unsigned sleep(unsigned int sec)
{
    os_msleep(sec * 1000U);
    return 0U;
}

void os_msleep(unsigned int msec)
{
    TickType_t ticks;

    if ((os_is_running() == 0) || (os_in_handler_mode() != 0)) {
        sys_time_delay_ms(msec);
        return;
    }

    ticks = pdMS_TO_TICKS(msec);
    if ((msec > 0U) && (ticks == 0U)) {
        ticks = 1U;
    }
    vTaskDelay(ticks);
}

void msleep(unsigned int msec)
{
    os_msleep(msec);
}

int usleep(useconds_t usec)
{
    if (usec >= 1000U) {
        os_msleep(((unsigned int)usec + 999U) / 1000U);
    } else {
        sys_time_delay_us((uint32_t)usec);
    }
    return 0;
}

void *os_thread_get_user_data(thread_ptr_t thread)
{
    os_thread_object_t *thread_obj;

    if (thread == NULL) {
        thread_obj = os_thread_get_current_object();
    } else {
        thread_obj = os_thread_from_ptr(thread);
    }

    if (thread_obj == NULL) {
        return NULL;
    }

    return thread_obj->user_data;
}

void os_thread_set_user_data(thread_ptr_t thread, void *user_data)
{
    os_thread_object_t *thread_obj;

    if (thread == NULL) {
        thread_obj = os_thread_get_current_object();
    } else {
        thread_obj = os_thread_from_ptr(thread);
    }

    if (thread_obj == NULL) {
        return;
    }

    thread_obj->user_data = user_data;
}

struct console_device *os_thread_get_console(thread_ptr_t thread)
{
    os_thread_object_t *thread_obj;

    if (thread == NULL) {
        thread_obj = os_thread_get_current_object();
    } else {
        thread_obj = os_thread_from_ptr(thread);
    }

    if (thread_obj == NULL) {
        return NULL;
    }

    return thread_obj->console;
}

void os_thread_set_console(thread_ptr_t thread, struct console_device *console)
{
    os_thread_object_t *thread_obj;

    if (thread == NULL) {
        thread_obj = os_thread_get_current_object();
    } else {
        thread_obj = os_thread_from_ptr(thread);
    }

    if (thread_obj == NULL) {
        return;
    }

    thread_obj->console = console;
}

uint64_t os_thread_get_totalruntime(thread_ptr_t thread)
{
    os_thread_object_t *thread_obj;

    if (thread == NULL) {
        thread_obj = os_thread_get_current_object();
    } else {
        thread_obj = os_thread_from_ptr(thread);
    }

    if (thread_obj == NULL) {
        return 0ULL;
    }

    if ((thread_obj->finished == 0U) &&
        (os_is_running() != 0) &&
        (thread_obj->task_handle != NULL)) {
        return (uint64_t)ulTaskGetRunTimeCounter(thread_obj->task_handle);
    }

    if (thread_obj->runtime_us != 0ULL) {
        return thread_obj->runtime_us;
    }

    if (thread_obj->finished == 0U) {
        return 0ULL;
    }

    if (thread_obj->end_time_us <= thread_obj->start_time_us) {
        return 0ULL;
    }

    return thread_obj->end_time_us - thread_obj->start_time_us;
}
