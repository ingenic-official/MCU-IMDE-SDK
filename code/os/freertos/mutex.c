#include <os/os.h>

#include <stddef.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "semphr.h"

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

static int os_mutex_create_native(struct mutex *mutex)
{
    if (mutex == NULL) {
        return -1;
    }

    if (mutex->native_handle != NULL) {
        return 0;
    }

    if (mutex->recursive != 0U) {
        mutex->native_handle = xSemaphoreCreateRecursiveMutex();
    } else {
        mutex->native_handle = xSemaphoreCreateMutex();
    }

    return (mutex->native_handle != NULL) ? 0 : -1;
}

void os_mutex_init(struct mutex *mutex)
{
    if (mutex == NULL) {
        return;
    }

    mutex->count = 0U;
    mutex->recursive = 0U;
    mutex->re_count = 0U;
    mutex->thread = NULL;
    INIT_LIST_HEAD(&mutex->wait_queue);

    if (mutex->native_handle != NULL) {
        vSemaphoreDelete((SemaphoreHandle_t)mutex->native_handle);
        mutex->native_handle = NULL;
    }

    (void)os_mutex_create_native(mutex);
}

void os_mutex_init_recursive(struct mutex *mutex)
{
    if (mutex == NULL) {
        return;
    }

    mutex->count = 0U;
    mutex->recursive = 1U;
    mutex->re_count = 0U;
    mutex->thread = NULL;
    INIT_LIST_HEAD(&mutex->wait_queue);

    if (mutex->native_handle != NULL) {
        vSemaphoreDelete((SemaphoreHandle_t)mutex->native_handle);
        mutex->native_handle = NULL;
    }

    (void)os_mutex_create_native(mutex);
}

void os_mutex_uninit(struct mutex *mutex)
{
    if (mutex == NULL) {
        return;
    }

    if (mutex->native_handle != NULL) {
        vSemaphoreDelete((SemaphoreHandle_t)mutex->native_handle);
    }

    mutex->count = 0U;
    mutex->recursive = 0U;
    mutex->re_count = 0U;
    mutex->thread = NULL;
    mutex->native_handle = NULL;
    INIT_LIST_HEAD(&mutex->wait_queue);
}

void os_mutex_lock(struct mutex *mutex)
{
    (void)os_mutex_lock_timeout(mutex, (unsigned int)OS_TIMEOUT_NOT_LIMIT_MS);
}

void os_mutex_unlock(struct mutex *mutex)
{
    BaseType_t ret;

    if ((mutex == NULL) || (mutex->native_handle == NULL)) {
        return;
    }

    if (mutex->recursive != 0U) {
        ret = xSemaphoreGiveRecursive((SemaphoreHandle_t)mutex->native_handle);
        if (ret == pdTRUE) {
            if (mutex->re_count > 0U) {
                mutex->re_count--;
            }
            if (mutex->re_count == 0U) {
                mutex->count = 0U;
                mutex->thread = NULL;
            }
        }
        return;
    }

    ret = xSemaphoreGive((SemaphoreHandle_t)mutex->native_handle);
    if (ret == pdTRUE) {
        mutex->count = 0U;
        mutex->re_count = 0U;
        mutex->thread = NULL;
    }
}

int os_mutex_lock_timeout(struct mutex *mutex, unsigned int timeout_ms)
{
    BaseType_t ret;

    if (os_mutex_create_native(mutex) != 0) {
        return -1;
    }

    if (mutex->recursive != 0U) {
        ret = xSemaphoreTakeRecursive((SemaphoreHandle_t)mutex->native_handle,
                                      os_timeout_ms_to_ticks(timeout_ms));
    } else {
        ret = xSemaphoreTake((SemaphoreHandle_t)mutex->native_handle,
                             os_timeout_ms_to_ticks(timeout_ms));
    }

    if (ret != pdTRUE) {
        return -1;
    }

    mutex->count = 1U;
    mutex->thread = os_thread_get_current();
    if (mutex->recursive != 0U) {
        mutex->re_count++;
    } else {
        mutex->re_count = 1U;
    }

    return 0;
}

int os_mutex_lock_until(struct mutex *mutex, uint64_t end)
{
    return os_mutex_lock_timeout(mutex, systick_us_to_timeout(end));
}

int os_mutex_try_lock(struct mutex *mutex)
{
    return (os_mutex_lock_timeout(mutex, 0U) == 0) ? 1 : 0;
}

int os_mutex_is_locked(struct mutex *mutex)
{
    if (mutex == NULL) {
        return 0;
    }

    if (os_mutex_try_lock(mutex) != 0) {
        os_mutex_unlock(mutex);

        return 0;
    }

    return 1;
}
