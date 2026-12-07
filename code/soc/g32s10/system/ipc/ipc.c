#include "ipc.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hal_ipc_msg.h"
#include "im_config.h"
#include "im_irq.h"
#include "ipc_msg.h"

static bool s_ipc_initialized;
static volatile error_code_t s_ipc_last_dispatch_error;

static void ipc_record_dispatch_error(error_code_t ret)
{
    if ((ret != IM_OK) && (ret != IM_ERR_NOT_READY)) {
        s_ipc_last_dispatch_error = ret;
    }
}

#if defined(CONFIG_BUILD_CORE_V0)
static void ipc_irq_handler(uint32_t irq_id, void *arg)
{
    error_code_t ret;

    (void)arg;
    if (irq_id != (uint32_t)IRQ_V_HOST_NOTIFY) {
        return;
    }

    (void)hal_ipc_msg_clear_doorbell(HAL_IPC_MSG_DIR_HOST_TO_CORE);
    ret = ipc_msg_dispatch_from_host();
    ipc_record_dispatch_error(ret);
}
#else
static void ipc_irq_handler(uint32_t irq_id, void *arg)
{
    error_code_t ret;

    (void)arg;
    if (irq_id != (uint32_t)IRQ_CPU_V0) {
        return;
    }

    (void)hal_ipc_msg_clear_doorbell(HAL_IPC_MSG_DIR_CORE_TO_HOST);
    ret = ipc_msg_dispatch_from_core();
    ipc_record_dispatch_error(ret);
}
#endif

error_code_t ipc_init(void)
{
    error_code_t ret;

    if (s_ipc_initialized) {
        return IM_OK;
    }

    s_ipc_last_dispatch_error = IM_OK;

#if defined(CONFIG_BUILD_CORE_V0)
    ret = hal_ipc_msg_init();
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_ipc_msg_clear_doorbell(HAL_IPC_MSG_DIR_HOST_TO_CORE);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_ipc_msg_clear_doorbell(HAL_IPC_MSG_DIR_CORE_TO_HOST);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sys_irq_request((uint32_t)IRQ_V_HOST_NOTIFY,
                         ipc_irq_handler,
                         "ipc_from_host",
                         NULL);
#else
    ret = sys_irq_request((uint32_t)IRQ_CPU_V0,
                         ipc_irq_handler,
                         "ipc_from_v0",
                         NULL);
#endif
    if (ret != IM_OK) {
#if defined(CONFIG_BUILD_CORE_V0)
        (void)sys_irq_release((uint32_t)IRQ_V_HOST_NOTIFY);
#else
        (void)sys_irq_disable((uint32_t)IRQ_CPU_V0);
        (void)sys_irq_release((uint32_t)IRQ_CPU_V0);
#endif
        return ret;
    }

#if defined(CONFIG_BUILD_CORE_V0)
    ret = im_cpu_irq_enable_mnotify();
#else
    ret = sys_irq_enable((uint32_t)IRQ_CPU_V0);
    if (ret == IM_OK) {
        ret = im_cpu_irq_enable_mexternal();
    }
#endif
    if (ret != IM_OK) {
        return ret;
    }

    s_ipc_initialized = true;
    return IM_OK;
}

error_code_t ipc_get_last_dispatch_error(void)
{
    return s_ipc_last_dispatch_error;
}
