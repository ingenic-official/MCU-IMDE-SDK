#include <os/os.h>

#include <limits.h>
#include <stddef.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "portmacro.h"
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

static int os_semaphore_create_native(semaphore_t *sem, unsigned int init_value)
{
    UBaseType_t max_count;

    if (sem == NULL) {
        return -1;
    }

    if (sem->native_handle != NULL) {
        return 0;
    }

    if (sem->max_count == 0U) {
        sem->max_count = (unsigned int)INT_MAX;
    }

    max_count = (UBaseType_t)sem->max_count;
    sem->native_handle = xSemaphoreCreateCounting(max_count, (UBaseType_t)init_value);
    return (sem->native_handle != NULL) ? 0 : -1;
}

int os_semaphore_init(semaphore_t *sem, unsigned int value)
{
    if (sem == NULL) {
        return -1;
    }

    sem->value = (int)value;
    sem->max_count = (unsigned int)INT_MAX;
    INIT_LIST_HEAD(&sem->wait_queue);

    if (sem->native_handle != NULL) {
        vSemaphoreDelete((SemaphoreHandle_t)sem->native_handle);
        sem->native_handle = NULL;
    }

    return os_semaphore_create_native(sem, value);
}

void os_semaphore_uninit(semaphore_t *sem)
{
    if (sem == NULL)
        return;
    if (sem->native_handle != NULL)
        vSemaphoreDelete((SemaphoreHandle_t)sem->native_handle);
    sem->native_handle = NULL;
    sem->value = 0;
    sem->max_count = 0U;
    INIT_LIST_HEAD(&sem->wait_queue);
}

int os_semaphore_wait_timeout(semaphore_t *sem, unsigned int timeout_ms)
{
    BaseType_t ret;

    if ((sem == NULL) || (os_semaphore_create_native(sem, 0U) != 0)) {
        return -1;
    }

    ret = xSemaphoreTake((SemaphoreHandle_t)sem->native_handle,
                         os_timeout_ms_to_ticks(timeout_ms));
    if (ret != pdTRUE) {
        return -1;
    }

    if (sem->value > 0) {
        sem->value--;
    }
    return 0;
}

int os_semaphore_wait_until(semaphore_t *sem, uint64_t end)
{
    return os_semaphore_wait_timeout(sem, systick_us_to_timeout(end));
}

int os_semaphore_try_wait(semaphore_t *sem)
{
    return os_semaphore_wait_timeout(sem, 0U);
}

void os_semaphore_wait(semaphore_t *sem)
{
    (void)os_semaphore_wait_timeout(sem, (unsigned int)OS_TIMEOUT_NOT_LIMIT_MS);
}

void os_semaphore_post(semaphore_t *sem)
{
    BaseType_t ret;

    if ((sem == NULL) || (os_semaphore_create_native(sem, 0U) != 0)) {
        return;
    }

    if (os_in_handler_mode() != 0) {
        BaseType_t need_switch;

        need_switch = pdFALSE;
        ret = xSemaphoreGiveFromISR((SemaphoreHandle_t)sem->native_handle,
                                    &need_switch);
        if (ret == pdTRUE) {
            sem->value++;
            portYIELD_FROM_ISR(need_switch);
        }
        return;
    }

    ret = xSemaphoreGive((SemaphoreHandle_t)sem->native_handle);
    if (ret == pdTRUE) {
        sem->value++;
    }
}

unsigned int os_semaphore_get_value(semaphore_t *sem)
{
    if ((sem == NULL) || (sem->native_handle == NULL)) {
        return 0U;
    }

    return (unsigned int)uxSemaphoreGetCount((SemaphoreHandle_t)sem->native_handle);
}
