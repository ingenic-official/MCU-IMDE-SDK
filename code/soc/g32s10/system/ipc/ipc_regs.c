#include "ipc_regs.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hal_ipc_regs.h"
#include "im_config.h"
#if defined(CONFIG_OS_BACKEND_FREERTOS)
#include "os/thread_waiter.h"
#else
#include "irqflags.h"
#if defined(CONFIG_BUILD_CORE_V1) && defined(CONFIG_DRIVER_HRTIMER) && \
    !defined(CONFIG_DRIVER_OST)
#include "im_hrtimer.h"
#define IPC_REGS_USE_HRTIMER_WAIT 1
#else
#include "im_time.h"
#endif
#endif

static volatile bool s_irq_response_pending;
static volatile uint32_t s_irq_response;
#if defined(CONFIG_OS_BACKEND_FREERTOS)
static thread_waiter_t s_irq_response_waiter;
#elif defined(IPC_REGS_USE_HRTIMER_WAIT)
static os_hrtimer_t s_irq_response_timer;
static volatile bool s_irq_response_timeout;
#endif

#if defined(IPC_REGS_USE_HRTIMER_WAIT)
static void ipc_regs_response_timeout_handler(os_hrtimer_t *timer)
{
    (void)timer;
    s_irq_response_timeout = true;
}
#endif

error_code_t ipc_regs_init(void)
{
    s_irq_response_pending = false;
    s_irq_response = 0U;
#if defined(CONFIG_OS_BACKEND_FREERTOS)
    os_thread_waiter_init(&s_irq_response_waiter);
#elif defined(IPC_REGS_USE_HRTIMER_WAIT)
    s_irq_response_timeout = false;
    return os_hrtimer_init(&s_irq_response_timer,
                           ipc_regs_response_timeout_handler);
#endif
    return IM_OK;
}

static error_code_t ipc_regs_try_take_irq_response(uint32_t *message_out)
{
    if (message_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (!s_irq_response_pending) {
        return IM_ERR_NOT_READY;
    }

    *message_out = s_irq_response;
    s_irq_response = 0U;
    s_irq_response_pending = false;
    return IM_OK;
}

static error_code_t ipc_regs_wait_from_core_irq_aware(uint32_t timeout_ms, uint32_t *message_out)
{

    if (message_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (ipc_regs_try_take_irq_response(message_out) == IM_OK) {
        return IM_OK;
    }

#if defined(CONFIG_OS_BACKEND_FREERTOS)
    if (os_thread_waiter_wait_timeout(&s_irq_response_waiter, timeout_ms) != 0) {
        return IM_ERR_TIMEOUT;
    }

    return ipc_regs_try_take_irq_response(message_out);
#elif defined(IPC_REGS_USE_HRTIMER_WAIT)
    {
        error_code_t ret;
        irq_flags_t flags;

        if (timeout_ms == 0U) {
            return IM_ERR_TIMEOUT;
        }

        s_irq_response_timeout = false;
        ret = os_hrtimer_start(&s_irq_response_timer,
                               (uint64_t)timeout_ms * 1000ULL);
        if (ret != IM_OK) {
            return ret;
        }

        for (;;) {
            local_irq_save(flags);
            ret = ipc_regs_try_take_irq_response(message_out);
            if (ret == IM_OK) {
                local_irq_restore(flags);
                (void)os_hrtimer_try_to_cancel(&s_irq_response_timer);
                return IM_OK;
            }

            if (s_irq_response_timeout) {
                local_irq_restore(flags);
                return IM_ERR_TIMEOUT;
            }

            __asm__ volatile ("wfi" ::: "memory");
            local_irq_restore(flags);
        }
    }
#else
    {
        error_code_t ret;
        irq_flags_t flags;
        uint64_t start_ms = sys_time_get_ms();

        for (;;) {
            local_irq_save(flags);
            ret = ipc_regs_try_take_irq_response(message_out);
            if (ret == IM_OK) {
                local_irq_restore(flags);
                return IM_OK;
            }

            if ((timeout_ms == 0U) ||
                ((sys_time_get_ms() - start_ms) >= timeout_ms)) {
                local_irq_restore(flags);
                return IM_ERR_TIMEOUT;
            }

            local_irq_restore(flags);
        }
    }
#endif
}

static void ipc_regs_discard_response_state(void)
{
    s_irq_response_pending = false;
    s_irq_response = 0U;
#if defined(CONFIG_OS_BACKEND_FREERTOS)
    while (os_thread_waiter_wait_timeout(&s_irq_response_waiter, 0U) == 0) {
    }
#endif
}

error_code_t ipc_regs_send(uint32_t message, uint32_t timeout_ms)
{
    if (message == 0U) {
        return IM_ERR_INVALID_PARAM;
    }

    return hal_ipc_regs_send_to_core(message, timeout_ms);
}

error_code_t ipc_regs_recv(uint32_t timeout_ms, uint32_t *message_out)
{
    if (message_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    *message_out = 0U;
    return ipc_regs_wait_from_core_irq_aware(timeout_ms, message_out);
}

error_code_t ipc_regs_request(uint32_t request, uint32_t timeout_ms, uint32_t *response_out)
{
    uint32_t response;
    error_code_t ret;

    if ((response_out == NULL) || (request == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    *response_out = 0U;
    ipc_regs_discard_response_state();
    ret = hal_ipc_regs_clear_to_host();
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_ipc_regs_send_to_core(request, timeout_ms);
    if (ret != IM_OK) {
        return ret;
    }

    ret = ipc_regs_wait_from_core_irq_aware(timeout_ms, &response);
    if (ret != IM_OK) {
        (void)hal_ipc_regs_clear_from_host();
        (void)hal_ipc_regs_clear_to_host();
        return ret;
    }

    ret = hal_ipc_regs_clear_to_host();
    if (ret != IM_OK) {
        return ret;
    }

    *response_out = response;
    return IM_OK;
}

error_code_t ipc_regs_reply(uint32_t response, uint32_t timeout_ms)
{
    if (response == 0U) {
        return IM_ERR_INVALID_PARAM;
    }

    return hal_ipc_regs_send_to_host(response, timeout_ms);
}

error_code_t ipc_regs_capture_from_core_irq(void)
{
    uint32_t message;
    error_code_t ret;

    ret = hal_ipc_regs_recv_from_core(&message);
    if (ret != IM_OK) {
        return ret;
    }
    if (message == 0U) {
        return IM_ERR_NOT_READY;
    }

    s_irq_response = message;
    s_irq_response_pending = true;
#if defined(CONFIG_OS_BACKEND_FREERTOS)
    os_thread_waiter_wakeup(&s_irq_response_waiter);
#endif
    return hal_ipc_regs_clear_to_host();
}

error_code_t ipc_regs_try_recv_request(uint32_t *message_out)
{
    bool has_message;
    error_code_t ret;

    if (message_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    *message_out = 0U;
    ret = hal_ipc_regs_has_to_core_message(&has_message);
    if (ret != IM_OK) {
        return ret;
    }
    if (!has_message) {
        return IM_ERR_TIMEOUT;
    }

    ret = hal_ipc_regs_recv_from_host(message_out);
    if (ret != IM_OK) {
        return ret;
    }
    if (*message_out == 0U) {
        return IM_ERR_TIMEOUT;
    }

    return IM_OK;
}

error_code_t ipc_regs_done(void)
{
    return hal_ipc_regs_clear_from_host();
}
