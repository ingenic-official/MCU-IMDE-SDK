#include "hal_v1_plic.h"

#include "im_check.h"
#include "im_config.h"
#include "im_log.h"
#include "ll_v1_plic.h"

typedef struct {
    uint8_t priority[HAL_PLIC_IRQ_NUM + 1U];
    uint32_t enable[2];
    uint8_t threshold;
} hal_plic_state_t;

__attribute__((section(".pm_ctx"), used))
static hal_plic_state_t s_plic_state;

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

    *is_enabled_out = ll_plic_is_tar0_irq_enabled(plicx, source_id);

    return IM_OK;
}

error_code_t hal_plic_enable_irq(plic_regs_t *plicx, const uint32_t source_id)
{
    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));
    IM_HAL_PARAM_CHECK(hal_plic_source_id_is_valid(source_id));

    ll_plic_enable_tar0_irq(plicx, source_id);

    return IM_OK;
}

error_code_t hal_plic_disable_irq(plic_regs_t *plicx, const uint32_t source_id)
{
    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));
    IM_HAL_PARAM_CHECK(hal_plic_source_id_is_valid(source_id));

    ll_plic_disable_tar0_irq(plicx, source_id);

    return IM_OK;
}

error_code_t hal_plic_disable_all_irq(plic_regs_t *plicx)
{
    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));

    ll_plic_disable_all_tar0_irq(plicx);

    return IM_OK;
}

error_code_t hal_plic_set_threshold(plic_regs_t *plicx, const hal_plic_priority_t threshold)
{
    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));
    IM_HAL_PARAM_CHECK(hal_plic_priority_is_valid(threshold));

    ll_plic_set_tar0_threshold(plicx, threshold);

    return IM_OK;
}

error_code_t hal_plic_get_threshold(const plic_regs_t *plicx, hal_plic_priority_t *threshold_out)
{
    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));
    IM_HAL_PARAM_CHECK(threshold_out != NULL);

    *threshold_out = ll_plic_get_tar0_threshold(plicx);

    return IM_OK;
}

error_code_t hal_plic_get_claim_id(plic_regs_t *plicx,
                                   uint32_t *claimed_source_id_out)
{
    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));
    IM_HAL_PARAM_CHECK(claimed_source_id_out != NULL);

    *claimed_source_id_out = ll_plic_get_tar0_claim_id(plicx);

    return IM_OK;
}

error_code_t hal_plic_complete(plic_regs_t *plicx, const uint32_t source_id)
{
    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));
    IM_HAL_PARAM_CHECK(hal_plic_source_id_is_valid(source_id));

    ll_plic_complete_tar0(plicx, source_id);

    return IM_OK;
}

error_code_t hal_plic_init(plic_regs_t *plicx)
{
    uint32_t source_id;

    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));

    ll_plic_disable_all_tar0_irq(plicx);
    ll_plic_disable_all_tar1_irq(plicx);

    for (source_id = 1U; source_id <= HAL_PLIC_IRQ_NUM; source_id++) {
        ll_plic_set_irq_priority(plicx, source_id, 0);
    }

    ll_plic_set_tar0_threshold(plicx, 0);
    ll_plic_set_tar1_threshold(plicx, 0);

    return IM_OK;
}

error_code_t hal_plic_suspend(plic_regs_t *plicx)
{
    uint32_t source_id;
    hal_plic_priority_t priority;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));

    s_plic_state.priority[0] = 0U;
    for (source_id = 1U; source_id <= HAL_PLIC_IRQ_NUM; source_id++) {
        ret = hal_plic_get_irq_priority(plicx, source_id, &priority);
        if (ret != IM_OK) {
            return ret;
        }
        s_plic_state.priority[source_id] = (uint8_t)priority;
    }
    s_plic_state.enable[0] = ll_plic_get_tar0_enable_iel(plicx);
    s_plic_state.enable[1] = ll_plic_get_tar0_enable_ieh(plicx);
    s_plic_state.threshold = (uint8_t)ll_plic_get_tar0_threshold(plicx);
    return IM_OK;
}

error_code_t hal_plic_resume(plic_regs_t *plicx)
{
    uint32_t source_id;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(IS_PLIC_ALL_INSTANCE(plicx));

    for (source_id = 1U; source_id <= HAL_PLIC_IRQ_NUM; source_id++) {
        ret = hal_plic_set_irq_priority(
            plicx,
            source_id,
            (hal_plic_priority_t)s_plic_state.priority[source_id]);
        if (ret != IM_OK) {
            return ret;
        }
    }
    ret = hal_plic_set_threshold(
        plicx, (hal_plic_priority_t)s_plic_state.threshold);
    if (ret != IM_OK) {
        return ret;
    }
    plicx->interrupt_enable_0[0] = s_plic_state.enable[0];
    plicx->interrupt_enable_0[1] = s_plic_state.enable[1];
    return IM_OK;
}

void hal_plic_dump(const plic_regs_t *plicx)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_PLIC_ENABLE_DEBUG_HELPERS)
    uint32_t source_id;
    uint32_t pending_ipl;
    uint32_t pending_iph;
    uint32_t enable_iel;
    uint32_t enable_ieh;
    uint32_t max_irq = 0U;
    uint32_t max_priority = 0U;

    if (!IS_PLIC_ALL_INSTANCE(plicx)) {
        IM_LOGE("PLIC_V1 dump failed: invalid plicx");
        return;
    }

    pending_ipl = ll_plic_get_pending_ipl(plicx);
    pending_iph = ll_plic_get_pending_iph(plicx);
    enable_iel = ll_plic_get_tar0_enable_iel(plicx);
    enable_ieh = ll_plic_get_tar0_enable_ieh(plicx);

    (void)hal_plic_get_max_irq(plicx, &max_irq);
    (void)hal_plic_get_max_priority(plicx, &max_priority);

    IM_LOGI("PLIC_V1 target=0 max_irq=%u max_prio=%u threshold=%u",
            (unsigned int)max_irq,
            (unsigned int)max_priority,
            (unsigned int)ll_plic_get_tar0_threshold(plicx));

    IM_LOGI("PLIC_V1 pending  IP0=0x%08x IP1=0x%08x",
            (unsigned int)pending_ipl,
            (unsigned int)pending_iph);

    IM_LOGI("PLIC_V1 enable   IE0=0x%08x IE1=0x%08x",
            (unsigned int)enable_iel,
            (unsigned int)enable_ieh);

    for (source_id = 1U; source_id <= HAL_PLIC_IRQ_NUM; source_id++) {
        uint32_t bit_index;
        uint32_t pending_bits;
        uint32_t enable_bits;
        uint32_t source_mask;
        hal_plic_priority_t priority;

        if (source_id < 32U) {
            bit_index = source_id;
            pending_bits = pending_ipl;
            enable_bits = enable_iel;
        } else if (source_id < 64U) {
            bit_index = source_id - 32U;
            pending_bits = pending_iph;
            enable_bits = enable_ieh;
        } else {
            continue;
        }

        source_mask = (uint32_t)1U << bit_index;
        priority = ll_plic_get_irq_priority(plicx, source_id);

        if ((priority == HAL_PLIC_PRIORITY_0) &&
            ((pending_bits & source_mask) == 0U) &&
            ((enable_bits & source_mask) == 0U)) {
            continue;
        }

        IM_LOGI("PLIC_V1 source=%u prio=%u pend=%u en=%u",
                (unsigned int)source_id,
                (unsigned int)priority,
                (unsigned int)((pending_bits & source_mask) != 0U),
                (unsigned int)((enable_bits & source_mask) != 0U));
    }
#else
    (void)plicx;
#endif
}
