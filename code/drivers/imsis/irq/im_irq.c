#include "im_irq.h"

#include <stdbool.h>
#include <stdint.h>

#include "im_check.h"
#include "im_config.h"
#include "im_debug.h"
#include "im_log.h"

#include "im_irq_port.h"
#if defined(CONFIG_IRQ_OWNER_SYNC)
#include "ipc.h"
#endif
#if defined(CONFIG_BUILD_CORE_V1) && defined(CONFIG_IRQ_OWNER_SYNC)
#include "im_irq_owner.h"
#include "irqflags.h"
#endif
#if defined(CONFIG_BUILD_CORE_V0) && defined(CONFIG_IRQ_OWNER_SYNC)
#include "ipc_msg.h"
#endif
#include "irq_acc.h"

static bool s_irq_is_initialized;

#if !defined(CONFIG_IRQ_SIMPLE_DISPATCH)
static irq_handler_t s_irq_handlers[IRQ_NUMS];
static const char *s_irq_names[IRQ_NUMS];
static void *s_irq_args[IRQ_NUMS];
#endif

static bool im_irq_id_is_valid(uint32_t irq_id)
{
    return (irq_id > (uint32_t)IRQ_PLIC_START) && (irq_id < (uint32_t)IRQ_NUMS);
}

error_code_t sys_irq_init(void)
{
    error_code_t ret;

    if (s_irq_is_initialized) {
        return IM_OK;
    }

    ret = im_irq_port_init();
    if (ret != IM_OK) {
        IM_LOGE("PLIC init failed ret=%d", (int)ret);
        return ret;
    }

    ret = irq_acc_setup();
    if (ret != IM_OK) {
        IM_LOGE("IRQ ACC setup failed ret=%d", (int)ret);
        return ret;
    }

#if defined(CONFIG_BUILD_CORE_V1) && defined(CONFIG_IRQ_OWNER_SYNC)
    ret = im_irq_owner_init();
    if (ret != IM_OK) {
        IM_LOGE("IRQ owner table init failed ret=%d", (int)ret);
        return ret;
    }
#endif

#if defined(CONFIG_IRQ_OWNER_SYNC)
    ret = ipc_init();
    if (ret != IM_OK) {
        IM_LOGE("IPC init failed ret=%d", (int)ret);
        return ret;
    }
#endif

    s_irq_is_initialized = true;
    return IM_OK;
}

error_code_t sys_irq_request(uint32_t irq_id,
                            irq_handler_t handler,
                            const char *name,
                            void *arg)
{
    IM_PARAM_CHECK(im_irq_id_is_valid(irq_id));
    IM_PARAM_CHECK(handler != NULL);

#if defined(CONFIG_IRQ_SIMPLE_DISPATCH)
    (void)name;
    (void)arg;
    return IM_ERR_UNSUPPORTED;
#else
    error_code_t ret;

    if (s_irq_handlers[irq_id] != NULL) {
        IM_LOGE("IRQ already registered irq_id=%u current=%s request=%s",
                (unsigned int)irq_id,
                s_irq_names[irq_id] != NULL ? s_irq_names[irq_id] : "(null)",
                name != NULL ? name : "(null)");
        return IM_ERR_ALREADY_REGISTERED;
    }

    s_irq_names[irq_id] = name;
    s_irq_args[irq_id] = arg;
    s_irq_handlers[irq_id] = handler;

    ret = im_irq_port_set_irq_priority(irq_id, IM_IRQ_DEFAULT_PRIORITY);
    if (ret != IM_OK) {
        s_irq_handlers[irq_id] = NULL;
        s_irq_names[irq_id] = NULL;
        s_irq_args[irq_id] = NULL;
        return ret;
    }

    return IM_OK;
#endif
}

error_code_t sys_irq_release(uint32_t irq_id)
{
    IM_PARAM_CHECK(im_irq_id_is_valid(irq_id));

#if !defined(CONFIG_IRQ_SIMPLE_DISPATCH)
    error_code_t ret;

    ret = im_irq_port_set_irq_priority(irq_id, HAL_PLIC_PRIORITY_0);
    if (ret != IM_OK) {
        return ret;
    }

    s_irq_handlers[irq_id] = NULL;
    s_irq_names[irq_id] = NULL;
    s_irq_args[irq_id] = NULL;
#else
    return IM_ERR_UNSUPPORTED;
#endif
    return IM_OK;
}

error_code_t sys_irq_enable(uint32_t irq_id)
{
    error_code_t ret;

#if !defined(CONFIG_IRQ_SIMPLE_DISPATCH)
    IM_PARAM_CHECK(im_irq_id_is_valid(irq_id));

    if (s_irq_handlers[irq_id] == NULL) {
        IM_LOGE("IRQ enable failed: handler not registered irq_id=%u",
                (unsigned int)irq_id);
        return IM_ERR_NOT_READY;
    }
#endif

#if defined(CONFIG_BUILD_CORE_V1) && defined(CONFIG_IRQ_OWNER_SYNC)
    irq_flags_t irq_flags;
    uint32_t enabled_mask = IM_IRQ_OWNER_CORE_NONE;

    local_irq_save(irq_flags);
#endif

    ret = im_irq_port_enable_irq(irq_id);
    if (ret != IM_OK) {
#if defined(CONFIG_BUILD_CORE_V1) && defined(CONFIG_IRQ_OWNER_SYNC)
        local_irq_restore(irq_flags);
#endif
        return ret;
    }

#if defined(CONFIG_BUILD_CORE_V1) && defined(CONFIG_IRQ_OWNER_SYNC)
    ret = im_irq_owner_acquire(irq_id, IM_IRQ_OWNER_CORE_V1, &enabled_mask);
    local_irq_restore(irq_flags);
#endif

#if defined(CONFIG_BUILD_CORE_V0) && defined(CONFIG_IRQ_OWNER_SYNC)
    ret = ipc_msg_reply(IM_IRQ_OWNER_IPC_MSG_V0_ENABLE, &irq_id, sizeof(irq_id));
#endif

#if defined(CONFIG_BUILD_CORE_V1) && defined(CONFIG_IRQ_OWNER_SYNC)
    if ((ret != IM_OK) || ((enabled_mask & IM_IRQ_OWNER_CORE_V1) == IM_IRQ_OWNER_CORE_NONE)) {
        IM_LOGW("IRQ owner table sync failed irq_id=%u", (unsigned int)irq_id);
    } else if (enabled_mask == IM_IRQ_OWNER_CORE_BOTH) {
        IM_LOGW("IRQ owner conflict: V1 enable request irq_id=%u enabled_mask=0x%02x",
                (unsigned int)irq_id,
                (unsigned int)enabled_mask);
    }
#endif

#if defined(CONFIG_BUILD_CORE_V0) && defined(CONFIG_IRQ_OWNER_SYNC)
    if (ret != IM_OK) {
        IM_LOGW("IRQ owner table sync failed irq_id=%u", (unsigned int)irq_id);
    }
#endif

    return IM_OK;
}

error_code_t sys_irq_disable(uint32_t irq_id)
{
    error_code_t ret;
#if defined(CONFIG_BUILD_CORE_V1) && defined(CONFIG_IRQ_OWNER_SYNC)
    irq_flags_t irq_flags;
    uint32_t enabled_mask = IM_IRQ_OWNER_CORE_NONE;
    local_irq_save(irq_flags);
#endif

    ret = im_irq_port_disable_irq(irq_id);
    if (ret != IM_OK) {
#if defined(CONFIG_BUILD_CORE_V1) && defined(CONFIG_IRQ_OWNER_SYNC)
        local_irq_restore(irq_flags);
#endif
        return ret;
    }

#if defined(CONFIG_BUILD_CORE_V1) && defined(CONFIG_IRQ_OWNER_SYNC)
    ret = im_irq_owner_release(irq_id, IM_IRQ_OWNER_CORE_V1, &enabled_mask);
    local_irq_restore(irq_flags);
#endif

#if defined(CONFIG_BUILD_CORE_V0) && defined(CONFIG_IRQ_OWNER_SYNC)
    ret = ipc_msg_reply(IM_IRQ_OWNER_IPC_MSG_V0_DISABLE, &irq_id, sizeof(irq_id));
#endif

#if defined(CONFIG_BUILD_CORE_V1) && defined(CONFIG_IRQ_OWNER_SYNC)
    if ((ret != IM_OK) || ((enabled_mask & IM_IRQ_OWNER_CORE_V1) != IM_IRQ_OWNER_CORE_NONE)) {
        IM_LOGW("IRQ owner table sync failed irq_id=%u", (unsigned int)irq_id);
    }
#endif

#if defined(CONFIG_BUILD_CORE_V0) && defined(CONFIG_IRQ_OWNER_SYNC)
    if (ret != IM_OK) {
        IM_LOGW("IRQ owner table sync failed irq_id=%u", (unsigned int)irq_id);
    }
#endif

    return IM_OK;
}

error_code_t sys_irq_set_priority(uint32_t irq_id, hal_plic_priority_t priority)
{
    IM_PARAM_CHECK(im_irq_port_is_source_supported(im_irq_port_irq_to_source(irq_id)));

    return im_irq_port_set_irq_priority(irq_id, priority);
}

error_code_t im_cpu_irq_enable_mtimer(void)
{
    return im_irq_port_enable_mtimer();
}

error_code_t im_cpu_irq_disable_mtimer(void)
{
    return im_irq_port_disable_mtimer();
}

error_code_t im_cpu_irq_enable_msoft(void)
{
    return im_irq_port_enable_msoft();
}

error_code_t im_cpu_irq_disable_msoft(void)
{
    return im_irq_port_disable_msoft();
}

error_code_t im_cpu_irq_enable_mnotify(void)
{
    return im_irq_port_enable_mnotify();
}

error_code_t im_cpu_irq_disable_mnotify(void)
{
    return im_irq_port_disable_mnotify();
}

error_code_t im_cpu_irq_enable_mexternal(void)
{
    return im_irq_port_enable_mexternal();
}

error_code_t im_cpu_irq_disable_mexternal(void)
{
    return im_irq_port_disable_mexternal();
}

void sys_irq_dump(void)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_IRQ_ENABLE_DEBUG_HELPERS)
#if !defined(CONFIG_IRQ_SIMPLE_DISPATCH)
    error_code_t priority_ret;
    error_code_t enabled_ret;
    error_code_t pending_ret;
    uint32_t registered_count = 0U;
    uint32_t source_id;
    hal_plic_priority_t priority;
    bool is_enabled;
    bool is_pending;
    uint32_t irq_id;
    const char *name;

    IM_LOGI("IRQ dump initialized=%u table_size=%u",
            (unsigned int)s_irq_is_initialized,
            (unsigned int)IRQ_NUMS);

    for (irq_id = (uint32_t)IRQ_PLIC_START + 1U;
         irq_id < (uint32_t)IRQ_NUMS;
         irq_id++) {
        if (s_irq_handlers[irq_id] != NULL) {
            registered_count++;
            name = s_irq_names[irq_id] != NULL ? s_irq_names[irq_id] : "(null)";
            source_id = im_irq_port_irq_to_source(irq_id);
            if (!im_irq_port_is_source_supported(source_id)) {
                IM_LOGI("IRQ irq=%u source=%u plic_state=not_supported name=%s",
                        (unsigned int)irq_id,
                        (unsigned int)source_id,
                        name);
                continue;
            }

            priority_ret = im_irq_port_get_irq_priority(irq_id, &priority);
            enabled_ret = im_irq_port_is_irq_enabled(irq_id, &is_enabled);
            pending_ret = im_irq_port_is_irq_pending(irq_id, &is_pending);
            if ((priority_ret != IM_OK) ||
                (enabled_ret != IM_OK) ||
                (pending_ret != IM_OK)) {
                IM_LOGI("IRQ irq=%u source=%u plic_state=unavailable "
                        "ret_prio=%d ret_en=%d ret_pend=%d name=%s",
                        (unsigned int)irq_id,
                        (unsigned int)source_id,
                        (int)priority_ret,
                        (int)enabled_ret,
                        (int)pending_ret,
                        name);
                continue;
            }

            IM_LOGI("IRQ irq=%u source=%u prio=%u en=%u pend=%u name=%s",
                    (unsigned int)irq_id,
                    (unsigned int)source_id,
                    (unsigned int)priority,
                    (unsigned int)is_enabled,
                    (unsigned int)is_pending,
                    name);
        }
    }

    if (registered_count == 0U) {
        IM_LOGI("IRQ dump: no registered IRQ handlers");
    }
#else
    IM_LOGI("IRQ simple dispatch mode: no IRQ registry");
#endif
#endif
}

error_code_t sys_irq_plic_dispatch(void)
{
    error_code_t ret = IM_OK;
    uint32_t irq_id;
    uintptr_t saved_mtimer;
    hal_plic_priority_t saved_threshold;

    ret = im_irq_port_save_disable_mtimer(&saved_mtimer);
    if (ret != IM_OK) {
        IM_LOGE("IRQ dispatch save/disable mtimer failed ret=%d", (int)ret);
        return ret;
    }

    ret = im_irq_port_nest_claim_irq(&irq_id, &saved_threshold);

    while ((ret == IM_OK) && (irq_id != 0U)) {
        im_irq_port_global_enable();

        ret = sys_irq_dispatch(irq_id);

        im_irq_port_global_disable();

        im_irq_port_nest_complete_irq(irq_id, saved_threshold);

        if (ret != IM_OK) {
            IM_LOGE("IRQ dispatch failed irq_id=%u ret=%d",
                    (unsigned int)irq_id,
                    (int)ret);
            break;
        }

        ret = im_irq_port_nest_claim_irq(&irq_id, &saved_threshold);
    }

    im_irq_port_restore_mtimer(saved_mtimer);
    return ret;
}

#if !defined(CONFIG_IRQ_SIMPLE_DISPATCH)
error_code_t sys_irq_dispatch(uint32_t irq_id)
{
    irq_handler_t handler;

    IM_PARAM_CHECK(im_irq_id_is_valid(irq_id));

    handler = s_irq_handlers[irq_id];
    if (handler == NULL) {
        IM_LOGE("IRQ handler not registered irq_id=%u", (unsigned int)irq_id);
        return IM_ERR_NOT_READY;
    }

    handler(irq_id, s_irq_args[irq_id]);
    return IM_OK;
}
#else
__attribute__((weak)) error_code_t sys_irq_dispatch(uint32_t irq_id)
{
    IM_LOGE("User must implement sys_irq_dispatch, irq_id=%u", (unsigned int)irq_id);
    return IM_ERR_UNSUPPORTED;
}
#endif
