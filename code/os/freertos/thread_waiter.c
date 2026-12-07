#include <os/os.h>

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

static int os_thread_waiter_create_native(thread_waiter_t *waiter)
{
    if (waiter == NULL) {
        return -1;
    }

    if (waiter->native_handle != NULL) {
        return 0;
    }

    waiter->native_handle = xSemaphoreCreateBinaryStatic(
        (StaticSemaphore_t *)(void *)waiter->native_storage);
    return (waiter->native_handle != NULL) ? 0 : -1;
}

void os_thread_waiter_init(thread_waiter_t *waiter)
{
    if (waiter == NULL) {
        return;
    }

    waiter->thread = NULL;
    waiter->is_pending = 0;

    waiter->native_handle = NULL;
    (void)os_thread_waiter_create_native(waiter);
}

void os_thread_waiter_uninit(thread_waiter_t *waiter)
{
    if (waiter == NULL)
        return;
    if (waiter->native_handle != NULL) {
        vSemaphoreDelete((SemaphoreHandle_t)waiter->native_handle);
        waiter->native_handle = NULL;
    }
    waiter->thread = NULL;
    waiter->is_pending = 0;
}

int os_thread_waiter_wait_timeout(thread_waiter_t *waiter, uint32_t timeout_ms)
{
    BaseType_t ret;

    if ((waiter == NULL) || (os_thread_waiter_create_native(waiter) != 0)) {
        return -1;
    }

    waiter->thread = os_thread_get_current();

    if (waiter->is_pending != 0) {
        waiter->is_pending = 0;
        (void)xSemaphoreTake((SemaphoreHandle_t)waiter->native_handle, 0U);
        return 0;
    }

    ret = xSemaphoreTake((SemaphoreHandle_t)waiter->native_handle,
                         os_timeout_ms_to_ticks(timeout_ms));
    if (ret == pdTRUE) {
        waiter->is_pending = 0;
        return 0;
    }

    return -1;
}

int os_thread_waiter_wait_until(thread_waiter_t *waiter, uint64_t end)
{
    return os_thread_waiter_wait_timeout(waiter, systick_us_to_timeout(end));
}

void os_thread_waiter_wait(thread_waiter_t *waiter)
{
    (void)os_thread_waiter_wait_timeout(waiter, (uint32_t)OS_TIMEOUT_NOT_LIMIT_MS);
}

void os_thread_waiter_wakeup(thread_waiter_t *waiter)
{
    if (waiter == NULL) {
        return;
    }

    waiter->is_pending = 1;

    if (waiter->native_handle == NULL) {
        return;
    }

    if (os_in_handler_mode() != 0) {
        BaseType_t need_switch;

        need_switch = pdFALSE;
        (void)xSemaphoreGiveFromISR((SemaphoreHandle_t)waiter->native_handle,
                                    &need_switch);
        portYIELD_FROM_ISR(need_switch);
        return;
    }

    (void)xSemaphoreGive((SemaphoreHandle_t)waiter->native_handle);
}
