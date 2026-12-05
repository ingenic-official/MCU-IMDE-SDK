#include "im_irq_owner.h"

#include <string.h>

#include "im_check.h"
#include "im_irq.h"
#include "im_irq_port.h"
#include "im_log.h"
#include "irqflags.h"

#include "ipc_msg.h"

static uint8_t s_irq_owner_enabled_masks[IRQ_NUMS];
static bool s_irq_owner_is_initialized;

static error_code_t im_irq_owner_handle_v0_notification(uint32_t type,
                                                        const void *payload,
                                                        uint32_t size,
                                                        void *arg)
{
    uint32_t irq_id;
    uint32_t enabled_mask = IM_IRQ_OWNER_CORE_NONE;
    error_code_t ret;

    (void)arg;
    IM_PARAM_CHECK(size == sizeof(irq_id));

    memcpy(&irq_id, payload, sizeof(irq_id));

    if (type == IM_IRQ_OWNER_IPC_MSG_V0_ENABLE) {
        ret = im_irq_owner_acquire(irq_id, IM_IRQ_OWNER_CORE_V0, &enabled_mask);
        if ((ret != IM_OK) || ((enabled_mask & IM_IRQ_OWNER_CORE_V0) == IM_IRQ_OWNER_CORE_NONE)) {
            IM_LOGW("IRQ owner table sync failed irq_id=%u", (unsigned int)irq_id);
            return ret;
        }

        if (enabled_mask == IM_IRQ_OWNER_CORE_BOTH) {
            IM_LOGW("IRQ owner conflict: V0 enable notification irq_id=%u enabled_mask=0x%02x",
                    (unsigned int)irq_id,
                    (unsigned int)enabled_mask);
        }
    } else {
        ret = im_irq_owner_release(irq_id, IM_IRQ_OWNER_CORE_V0, &enabled_mask);
        if ((ret != IM_OK) ||
            ((enabled_mask & IM_IRQ_OWNER_CORE_V0) != IM_IRQ_OWNER_CORE_NONE)) {
            IM_LOGW("IRQ owner table sync failed irq_id=%u", (unsigned int)irq_id);
        }
    }

    return ret;
}

error_code_t im_irq_owner_init(void)
{
    error_code_t ret;
    uint32_t irq_id;

    for (irq_id = 0U; irq_id < IRQ_NUMS; irq_id++) {
        s_irq_owner_enabled_masks[irq_id] = IM_IRQ_OWNER_CORE_NONE;
    }

    ret = ipc_msg_register_handler(IM_IRQ_OWNER_IPC_MSG_V0_ENABLE,
                                   im_irq_owner_handle_v0_notification,
                                   NULL);
    if (ret != IM_OK) {
        return ret;
    }

    ret = ipc_msg_register_handler(IM_IRQ_OWNER_IPC_MSG_V0_DISABLE,
                                   im_irq_owner_handle_v0_notification,
                                   NULL);
    if (ret != IM_OK) {
        return ret;
    }

    s_irq_owner_is_initialized = true;
    return IM_OK;
}

error_code_t im_irq_owner_acquire(uint32_t irq_id,
                                  im_irq_owner_core_t core,
                                  uint32_t *enabled_mask_out)
{
    irq_flags_t irq_flags;

    IM_PARAM_CHECK(enabled_mask_out != NULL);
    IM_PARAM_CHECK(im_irq_port_irq_is_normal_plic(irq_id));
    IM_PARAM_CHECK((core == IM_IRQ_OWNER_CORE_V0) || (core == IM_IRQ_OWNER_CORE_V1));

    if (!s_irq_owner_is_initialized) {
        return IM_ERR_NOT_READY;
    }

    local_irq_save(irq_flags);
    s_irq_owner_enabled_masks[irq_id] |= core;
    *enabled_mask_out = s_irq_owner_enabled_masks[irq_id];
    local_irq_restore(irq_flags);

    return IM_OK;
}

error_code_t im_irq_owner_release(uint32_t irq_id,
                                  im_irq_owner_core_t core,
                                  uint32_t *enabled_mask_out)
{
    irq_flags_t irq_flags;

    IM_PARAM_CHECK(enabled_mask_out != NULL);
    IM_PARAM_CHECK(im_irq_port_irq_is_normal_plic(irq_id));
    IM_PARAM_CHECK((core == IM_IRQ_OWNER_CORE_V0) || (core == IM_IRQ_OWNER_CORE_V1));

    if (!s_irq_owner_is_initialized) {
        return IM_ERR_NOT_READY;
    }

    local_irq_save(irq_flags);
    s_irq_owner_enabled_masks[irq_id] &= ~core;
    *enabled_mask_out = s_irq_owner_enabled_masks[irq_id];
    local_irq_restore(irq_flags);

    return IM_OK;
}

error_code_t im_irq_owner_get_enabled_mask(uint32_t irq_id, uint32_t *enabled_mask_out)
{
    irq_flags_t irq_flags;

    IM_PARAM_CHECK(enabled_mask_out != NULL);
    IM_PARAM_CHECK(im_irq_port_irq_is_normal_plic(irq_id));

    if (!s_irq_owner_is_initialized) {
        return IM_ERR_NOT_READY;
    }

    local_irq_save(irq_flags);
    *enabled_mask_out = s_irq_owner_enabled_masks[irq_id];
    local_irq_restore(irq_flags);
    return IM_OK;
}
