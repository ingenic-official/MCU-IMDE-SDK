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

    if ((int32_t)timeout_ms == THREAD_COND_TIMEOUT_NO_LIMIT_MS) {
        return portMAX_DELAY;
    }

    ticks = pdMS_TO_TICKS(timeout_ms);
    if ((timeout_ms > 0U) && (ticks == 0U)) {
        ticks = 1U;
    }
    return ticks;
}

static int os_critical_thread_cond_create_native(critical_thread_cond_t *cond)
{
    if (cond == NULL) {
        return -1;
    }

    if (cond->native_handle != NULL) {
        return 0;
    }

    cond->native_handle = xSemaphoreCreateCounting((UBaseType_t)INT_MAX, 0U);
    return (cond->native_handle != NULL) ? 0 : -1;
}

int os_critical_thread_cond_wait_timeout(critical_thread_cond_t *cond,
                                      uint32_t timeout_ms)
{
    BaseType_t ret;

    if ((cond == NULL) || (os_critical_thread_cond_create_native(cond) != 0)) {
        return -1;
    }

    cond->waiter_count++;

    os_exit_critical();

    ret = xSemaphoreTake((SemaphoreHandle_t)cond->native_handle,
                         os_timeout_ms_to_ticks(timeout_ms));

    os_enter_critical();

    if (cond->waiter_count > 0U) {
        cond->waiter_count--;
    }

    return (ret == pdTRUE) ? 0 : -1;
}

int os_critical_thread_cond_wait_until(critical_thread_cond_t *cond, uint64_t end)
{
    return os_critical_thread_cond_wait_timeout(cond, systick_us_to_timeout(end));
}

void os_critical_thread_cond_init(critical_thread_cond_t *cond)
{
    if (cond == NULL) {
        return;
    }

    cond->waiter_count = 0U;
    INIT_LIST_HEAD(&cond->wait_queue);

    if (cond->native_handle != NULL) {
        vSemaphoreDelete((SemaphoreHandle_t)cond->native_handle);
        cond->native_handle = NULL;
    }

    (void)os_critical_thread_cond_create_native(cond);
}

void os_critical_thread_cond_uninit(critical_thread_cond_t *cond)
{
    if (cond == NULL || cond->waiter_count != 0U)
        return;
    if (cond->native_handle != NULL) {
        vSemaphoreDelete((SemaphoreHandle_t)cond->native_handle);
        cond->native_handle = NULL;
    }
}

void os_critical_thread_cond_wait(critical_thread_cond_t *cond)
{
    (void)os_critical_thread_cond_wait_timeout(
        cond, (uint32_t)THREAD_COND_TIMEOUT_NO_LIMIT_MS);
}

void os_critical_thread_cond_signal(critical_thread_cond_t *cond)
{
    if ((cond == NULL) || (cond->native_handle == NULL)) {
        return;
    }

    /* See os_thread_cond_signal(): waiter_count is not synchronized with the
     * kernel event list and must not gate a semaphore give. */
    if (os_in_handler_mode() != 0) {
        BaseType_t need_switch;

        need_switch = pdFALSE;
        (void)xSemaphoreGiveFromISR((SemaphoreHandle_t)cond->native_handle,
                                    &need_switch);
        portYIELD_FROM_ISR(need_switch);
        return;
    }

    (void)xSemaphoreGive((SemaphoreHandle_t)cond->native_handle);
}

void os_critical_thread_cond_broadcast(critical_thread_cond_t *cond)
{
    unsigned int waiter_count;
    unsigned int index;

    if ((cond == NULL) || (cond->native_handle == NULL) || (cond->waiter_count == 0U)) {
        return;
    }

    waiter_count = cond->waiter_count;
    for (index = 0U; index < waiter_count; index++) {
        os_critical_thread_cond_signal(cond);
    }
}
