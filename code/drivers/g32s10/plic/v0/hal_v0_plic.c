#include "hal_v0_plic.h"

#include "im_check.h"
#include "im_config.h"
#include "im_log.h"
#include "ll_v0_plic.h"

static bool hal_plic_source_id_is_valid(const uint32_t source_id)
{
    return (source_id > 0U) && (source_id <= HAL_PLIC_IRQ_NUM);
}

bool hal_plic_source_id_is_normal(const uint32_t source_id)
{
    return (source_id > 0U) && (source_id <= HAL_PLIC_NORMAL_IRQ_NUM);
}

static bool hal_plic_priority_is_valid(const hal_plic_priority_t priority)
{
    return (priority >= HAL_PLIC_PRIORITY_0) && (priority <= HAL_PLIC_PRIORITY_7);
}

error_code_t hal_plic_get_max_irq(const plic_regs_t *plicx,
                                  uint32_t *max_irq_out)
{
    uint32_t irq_count;

    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));
    IM_HAL_PARAM_CHECK(max_irq_out != NULL);

    irq_count = ll_plic_get_irq_count(plicx);
    IM_HAL_STATE_CHECK_RETURN(irq_count != 0U, IM_ERR_NOT_READY);

    *max_irq_out = irq_count - 1U;

    return IM_OK;
}

error_code_t hal_plic_get_max_priority(const plic_regs_t *plicx,
                                       uint32_t *max_priority_out)
{
    uint32_t priority_count;

    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));
    IM_HAL_PARAM_CHECK(max_priority_out != NULL);

    priority_count = ll_plic_get_priority_count(plicx);
    IM_HAL_STATE_CHECK_RETURN(priority_count != 0U, IM_ERR_NOT_READY);

    *max_priority_out = priority_count - 1U;

    return IM_OK;
}

error_code_t hal_plic_get_irq_priority(const plic_regs_t *plicx,
                                       const uint32_t source_id,
                                       hal_plic_priority_t *priority_out)
{
    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));
    IM_HAL_PARAM_CHECK(priority_out != NULL);
    IM_HAL_PARAM_CHECK(hal_plic_source_id_is_valid(source_id));

    *priority_out = ll_plic_get_irq_priority(plicx, source_id);

    return IM_OK;
}

error_code_t hal_plic_set_irq_priority(plic_regs_t *plicx,
                                       const uint32_t source_id,
                                       const hal_plic_priority_t priority)
{
    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));
    IM_HAL_PARAM_CHECK(hal_plic_priority_is_valid(priority));
    IM_HAL_PARAM_CHECK(hal_plic_source_id_is_valid(source_id));

    ll_plic_set_irq_priority(plicx, source_id, priority);

    return IM_OK;
}

error_code_t hal_plic_is_irq_pending(const plic_regs_t *plicx,
                                     const uint32_t source_id,
                                     bool *is_pending_out)
{
    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));
    IM_HAL_PARAM_CHECK(is_pending_out != NULL);
    IM_HAL_PARAM_CHECK(hal_plic_source_id_is_valid(source_id));

    *is_pending_out = ll_plic_is_irq_pending(plicx, source_id);

    return IM_OK;
}

error_code_t hal_plic_is_irq_enabled(const plic_regs_t *plicx,
                                     const uint32_t source_id,
                                     bool *is_enabled_out)
{
    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));
    IM_HAL_PARAM_CHECK(is_enabled_out != NULL);
    IM_HAL_PARAM_CHECK(hal_plic_source_id_is_valid(source_id));

    *is_enabled_out = ll_plic_is_irq_enabled(plicx, source_id);

    return IM_OK;
}

error_code_t hal_plic_enable_irq(plic_regs_t *plicx, const uint32_t source_id)
{
    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));
    IM_HAL_PARAM_CHECK(hal_plic_source_id_is_valid(source_id));

    ll_plic_enable_irq(plicx, source_id);

    return IM_OK;
}

error_code_t hal_plic_disable_irq(plic_regs_t *plicx, const uint32_t source_id)
{
    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));
    IM_HAL_PARAM_CHECK(hal_plic_source_id_is_valid(source_id));

    ll_plic_disable_irq(plicx, source_id);

    return IM_OK;
}

error_code_t hal_plic_disable_all_irq(plic_regs_t *plicx)
{
    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));

    ll_plic_disable_all_irq(plicx);

    return IM_OK;
}

error_code_t hal_plic_set_threshold(plic_regs_t *plicx, const hal_plic_priority_t threshold)
{
    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));
    IM_HAL_PARAM_CHECK(hal_plic_priority_is_valid(threshold));

    ll_plic_set_threshold(plicx, threshold);

    return IM_OK;
}

error_code_t hal_plic_get_threshold(const plic_regs_t *plicx, hal_plic_priority_t *threshold_out)
{
    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));
    IM_HAL_PARAM_CHECK(threshold_out != NULL);

    *threshold_out = ll_plic_get_threshold(plicx);

    return IM_OK;
}

error_code_t hal_plic_get_claim_id(plic_regs_t *plicx,
                                   uint32_t *claimed_source_id_out)
{
    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));
    IM_HAL_PARAM_CHECK(claimed_source_id_out != NULL);

    *claimed_source_id_out = ll_plic_get_claim_id(plicx);

    return IM_OK;
}

error_code_t hal_plic_complete(plic_regs_t *plicx, const uint32_t source_id)
{
    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));
    IM_HAL_PARAM_CHECK(hal_plic_source_id_is_normal(source_id));

    ll_plic_complete(plicx, source_id);

    return IM_OK;
}

error_code_t hal_plic_init(plic_regs_t *plicx)
{
    uint32_t source_id;

    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));

    ll_plic_disable_all_irq(plicx);
    ll_plic_unmask_all_irq(plicx);

    for (source_id = 1U; source_id <= HAL_PLIC_IRQ_NUM; source_id++) {
        ll_plic_set_irq_priority(plicx, source_id, 0);
    }

    ll_plic_set_threshold(plicx, 0);

    return IM_OK;
}

void hal_plic_dump(const plic_regs_t *plicx)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_PLIC_ENABLE_DEBUG_HELPERS)
    uint32_t source_id;
    uint32_t pending_ip0;
    uint32_t pending_ip1;
    uint32_t pending_ip2;
    uint32_t enable_ie0;
    uint32_t enable_ie1;
    uint32_t enable_ie2;
    uint32_t mask_imr0;
    uint32_t mask_imr1;
    uint32_t mask_imr2;
    uint32_t max_irq = 0U;
    uint32_t max_priority = 0U;

    if (!IS_PLIC_ALL_INSTANCE(plicx)) {
        IM_LOGE("PLIC_V0 dump failed: invalid plicx");
        return;
    }

    pending_ip0 = ll_plic_get_pending_ip0(plicx);
    pending_ip1 = ll_plic_get_pending_ip1(plicx);
    pending_ip2 = ll_plic_get_pending_ip2(plicx);
    enable_ie0 = ll_plic_get_enable_ie0(plicx);
    enable_ie1 = ll_plic_get_enable_ie1(plicx);
    enable_ie2 = ll_plic_get_enable_ie2(plicx);
    mask_imr0 = ll_plic_get_mask_imr0(plicx);
    mask_imr1 = ll_plic_get_mask_imr1(plicx);
    mask_imr2 = ll_plic_get_mask_imr2(plicx);

    (void)hal_plic_get_max_irq(plicx, &max_irq);
    (void)hal_plic_get_max_priority(plicx, &max_priority);

    IM_LOGI("PLIC_V0 max_irq=%u valid_irq=%u max_prio=%u threshold=%u",
            (unsigned int)max_irq,
            (unsigned int)HAL_PLIC_IRQ_NUM,
            (unsigned int)max_priority,
            (unsigned int)ll_plic_get_threshold(plicx));

    IM_LOGI("PLIC_V0 pending  IP0=0x%08x IP1=0x%08x IP2=0x%08x",
            (unsigned int)pending_ip0,
            (unsigned int)pending_ip1,
            (unsigned int)pending_ip2);

    IM_LOGI("PLIC_V0 enable   IE0=0x%08x IE1=0x%08x IE2=0x%08x",
            (unsigned int)enable_ie0,
            (unsigned int)enable_ie1,
            (unsigned int)enable_ie2);

    IM_LOGI("PLIC_V0 mask     IMR0=0x%08x IMR1=0x%08x IMR2=0x%08x",
            (unsigned int)mask_imr0,
            (unsigned int)mask_imr1,
            (unsigned int)mask_imr2);

    for (source_id = 1U; source_id <= HAL_PLIC_IRQ_NUM; source_id++) {
        uint32_t bit_index;
        uint32_t pending_bits;
        uint32_t enable_bits;
        uint32_t mask_bits;
        uint32_t source_mask;
        hal_plic_priority_t priority;

        if (source_id < 32U) {
            bit_index = source_id;
            pending_bits = pending_ip0;
            enable_bits = enable_ie0;
            mask_bits = mask_imr0;
        } else if (source_id < 64U) {
            bit_index = source_id - 32U;
            pending_bits = pending_ip1;
            enable_bits = enable_ie1;
            mask_bits = mask_imr1;
        } else {
            bit_index = source_id - 64U;
            pending_bits = pending_ip2;
            enable_bits = enable_ie2;
            mask_bits = mask_imr2;
        }

        source_mask = (uint32_t)1U << bit_index;
        priority = ll_plic_get_irq_priority(plicx, source_id);

        if ((priority == HAL_PLIC_PRIORITY_0) &&
            ((pending_bits & source_mask) == 0U) &&
            ((enable_bits & source_mask) == 0U) &&
            ((mask_bits & source_mask) == 0U)) {
            continue;
        }

        IM_LOGI("PLIC_V0 source=%u prio=%u pend=%u en=%u mask=%u",
                (unsigned int)source_id,
                (unsigned int)priority,
                (unsigned int)((pending_bits & source_mask) != 0U),
                (unsigned int)((enable_bits & source_mask) != 0U),
                (unsigned int)((mask_bits & source_mask) != 0U));
    }
#else
    (void)plicx;
#endif
}
