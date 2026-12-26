#include "im_irq_port.h"

#include <stddef.h>

#include "csr.h"
#include "im_check.h"
#include "im_irq.h"
#include "im_log.h"

__attribute__((weak))
error_code_t hal_plic_suspend(plic_regs_t *plicx)
{
    (void)plicx;
    return IM_ERR_UNSUPPORTED;
}

__attribute__((weak))
error_code_t hal_plic_resume(plic_regs_t *plicx)
{
    (void)plicx;
    return IM_ERR_UNSUPPORTED;
}

uint32_t im_irq_port_irq_to_source(uint32_t irq_id)
{
    return irq_id - (uint32_t)IRQ_PLIC_START;
}

static inline uint32_t im_irq_port_source_to_irq(uint32_t source_id)
{
    return source_id + (uint32_t)IRQ_PLIC_START;
}

bool im_irq_port_is_source_supported(uint32_t source_id)
{
    return (source_id > 0U) && (source_id <= HAL_PLIC_IRQ_NUM);
}

bool im_irq_port_irq_is_normal_plic(uint32_t irq_id)
{
    uint32_t source_id = im_irq_port_irq_to_source(irq_id);

    return hal_plic_source_id_is_normal(source_id);
}

error_code_t im_irq_port_init(void)
{
    error_code_t ret;

    ret = hal_plic_init(PLIC);
    if (ret != IM_OK) {
        return ret;
    }

    return ret;
}

error_code_t im_irq_port_suspend(void)
{
    return hal_plic_suspend(PLIC);
}

error_code_t im_irq_port_resume(void)
{
    return hal_plic_resume(PLIC);
}

error_code_t im_irq_port_nest_claim_irq(uint32_t *irq_id_out,
                                        hal_plic_priority_t *threshold_out)
{
    error_code_t ret;
    uint32_t claimed_source_id;
    hal_plic_priority_t threshold;
    hal_plic_priority_t irq_priority;

    if ((irq_id_out == NULL) || (threshold_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_plic_get_claim_id(PLIC, &claimed_source_id);
    if (ret != IM_OK) {
        return ret;
    }

    if (claimed_source_id == 0U) {
        *irq_id_out = 0U;
        return IM_OK;
    }

    if (!im_irq_port_is_source_supported(claimed_source_id)) {
        IM_LOGE("PLIC claimed source invalid source_id=%u",
                (unsigned int)claimed_source_id);
        *irq_id_out = 0U;
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_plic_get_threshold(PLIC, &threshold);
    if (ret != IM_OK) {
        (void)hal_plic_complete(PLIC, claimed_source_id);
        *irq_id_out = 0U;
        return ret;
    }

    ret = hal_plic_get_irq_priority(PLIC, claimed_source_id, &irq_priority);
    if (ret != IM_OK) {
        (void)hal_plic_complete(PLIC, claimed_source_id);
        *irq_id_out = 0U;
        return ret;
    }

    if (irq_priority <= threshold) {
        (void)hal_plic_complete(PLIC, claimed_source_id);
        *irq_id_out = 0U;
        return IM_OK;
    }

    *threshold_out = threshold;
    ret = hal_plic_set_threshold(PLIC, irq_priority);
    if (ret != IM_OK) {
        (void)hal_plic_complete(PLIC, claimed_source_id);
        *irq_id_out = 0U;
        return ret;
    }

    *irq_id_out = im_irq_port_source_to_irq(claimed_source_id);
    return IM_OK;
}

void im_irq_port_nest_complete_irq(uint32_t irq_id,
                                   hal_plic_priority_t threshold)
{
    uint32_t source_id = im_irq_port_irq_to_source(irq_id);

    (void)hal_plic_set_threshold(PLIC, threshold);
    (void)hal_plic_complete(PLIC, source_id);
}

error_code_t im_irq_port_enable_irq(uint32_t irq_id)
{
    uint32_t source_id;

    IM_PARAM_CHECK(im_irq_port_irq_is_normal_plic(irq_id));

    source_id = im_irq_port_irq_to_source(irq_id);

    return hal_plic_enable_irq(PLIC, source_id);
}

error_code_t im_irq_port_disable_irq(uint32_t irq_id)
{
    uint32_t source_id;

    IM_PARAM_CHECK(im_irq_port_irq_is_normal_plic(irq_id));

    source_id = im_irq_port_irq_to_source(irq_id);

    return hal_plic_disable_irq(PLIC, source_id);
}

error_code_t im_irq_port_set_irq_priority(uint32_t irq_id,
                                          hal_plic_priority_t priority)
{
    uint32_t source_id;

    IM_PARAM_CHECK(irq_id > IRQ_PLIC_START && irq_id < IRQ_NUMS);

    source_id = im_irq_port_irq_to_source(irq_id);
    if (source_id > HAL_PLIC_IRQ_NUM) {
        /* A valid local IRQ has no PLIC priority register in this mode. */
        return IM_OK;
    }

    return hal_plic_set_irq_priority(PLIC, source_id, priority);
}

error_code_t im_irq_port_get_irq_priority(uint32_t irq_id,
                                          hal_plic_priority_t *priority_out)
{
    uint32_t source_id = im_irq_port_irq_to_source(irq_id);

    IM_PARAM_CHECK(im_irq_port_is_source_supported(source_id));

    return hal_plic_get_irq_priority(PLIC, source_id, priority_out);
}

error_code_t im_irq_port_is_irq_enabled(uint32_t irq_id,
                                        bool *is_enabled_out)
{
    uint32_t source_id = im_irq_port_irq_to_source(irq_id);

    IM_PARAM_CHECK(im_irq_port_is_source_supported(source_id));

    return hal_plic_is_irq_enabled(PLIC, source_id, is_enabled_out);
}

error_code_t im_irq_port_is_irq_pending(uint32_t irq_id,
                                        bool *is_pending_out)
{
    uint32_t source_id = im_irq_port_irq_to_source(irq_id);

    IM_PARAM_CHECK(im_irq_port_is_source_supported(source_id));

    return hal_plic_is_irq_pending(PLIC, source_id, is_pending_out);
}

error_code_t im_irq_port_enable_mtimer(void)
{
#if defined(CONFIG_IRQ_ACC_MODE)
    return hal_plic_enable_irq(PLIC, im_irq_port_irq_to_source((uint32_t)IRQ_V_MTIMER));
#else
    csr_set_bits(CSR_MIE, (uintptr_t)CSR_MIE_MTIE);
    return IM_OK;
#endif
}

error_code_t im_irq_port_disable_mtimer(void)
{
#if defined(CONFIG_IRQ_ACC_MODE)
    return hal_plic_disable_irq(PLIC, im_irq_port_irq_to_source((uint32_t)IRQ_V_MTIMER));
#else
    csr_clear_bits(CSR_MIE, (uintptr_t)CSR_MIE_MTIE);
    return IM_OK;
#endif
}

error_code_t im_irq_port_enable_msoft(void)
{
#if defined(CONFIG_IRQ_ACC_MODE)
    return hal_plic_enable_irq(PLIC, im_irq_port_irq_to_source((uint32_t)IRQ_V_MSOFT));
#else
    csr_set_bits(CSR_MIE, (uintptr_t)CSR_MIE_MSIE);
    return IM_OK;
#endif
}

error_code_t im_irq_port_disable_msoft(void)
{
#if defined(CONFIG_IRQ_ACC_MODE)
    return hal_plic_disable_irq(PLIC, im_irq_port_irq_to_source((uint32_t)IRQ_V_MSOFT));
#else
    csr_clear_bits(CSR_MIE, (uintptr_t)CSR_MIE_MSIE);
    return IM_OK;
#endif
}

error_code_t im_irq_port_enable_mnotify(void)
{
#if defined(CONFIG_BUILD_CORE_V0)
#if defined(CONFIG_IRQ_ACC_MODE)
    return hal_plic_enable_irq(PLIC, im_irq_port_irq_to_source((uint32_t)IRQ_V_HOST_NOTIFY));
#else
    csr_set_bits(CSR_MIE, (uintptr_t)CSR_MIE_MFIE);
    return IM_OK;
#endif
#else
    IM_LOGE("Machine notify IRQ is unsupported on this core");
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t im_irq_port_disable_mnotify(void)
{
#if defined(CONFIG_BUILD_CORE_V0)
#if defined(CONFIG_IRQ_ACC_MODE)
    return hal_plic_disable_irq(PLIC, im_irq_port_irq_to_source((uint32_t)IRQ_V_HOST_NOTIFY));
#else
    csr_clear_bits(CSR_MIE, (uintptr_t)CSR_MIE_MFIE);
    return IM_OK;
#endif
#else
    IM_LOGE("Machine notify IRQ is unsupported on this core");
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t im_irq_port_enable_mexternal(void)
{
    csr_set_bits(CSR_MIE, (uintptr_t)CSR_MIE_MEIE);
    return IM_OK;
}

error_code_t im_irq_port_disable_mexternal(void)
{
    csr_clear_bits(CSR_MIE, (uintptr_t)CSR_MIE_MEIE);
    return IM_OK;
}

void im_irq_port_global_enable(void)
{
    csr_set_bits(CSR_MSTATUS, (uintptr_t)CSR_MSTATUS_MIE);
}

void im_irq_port_global_disable(void)
{
    csr_clear_bits(CSR_MSTATUS, (uintptr_t)CSR_MSTATUS_MIE);
}

error_code_t im_irq_port_save_disable_mtimer(uintptr_t *saved_out)
{
    IM_PARAM_CHECK(saved_out != NULL);

#if defined(CONFIG_IRQ_ACC_MODE)
    error_code_t ret;
    uint32_t source_id = im_irq_port_irq_to_source((uint32_t)IRQ_V_MTIMER);
    bool is_enabled = false;

    ret = hal_plic_is_irq_enabled(PLIC, source_id, &is_enabled);
    if (ret != IM_OK) {
        IM_LOGE("Save mtimer state failed ret=%d", (int)ret);
        return ret;
    }

    ret = hal_plic_disable_irq(PLIC, source_id);
    if (ret != IM_OK) {
        IM_LOGE("Disable mtimer failed ret=%d", (int)ret);
        return ret;
    }

    *saved_out = is_enabled ? 1U : 0U;
#else
    *saved_out = csr_load_clear_bits(CSR_MIE, (uintptr_t)CSR_MIE_MTIE);
#endif
    return IM_OK;
}

void im_irq_port_restore_mtimer(uintptr_t saved)
{
#if defined(CONFIG_IRQ_ACC_MODE)
    uint32_t source_id = im_irq_port_irq_to_source((uint32_t)IRQ_V_MTIMER);

    if (saved != 0U) {
        (void)hal_plic_enable_irq(PLIC, source_id);
    } else {
        (void)hal_plic_disable_irq(PLIC, source_id);
    }
#else
    csr_restore_bits(CSR_MIE, (uintptr_t)CSR_MIE_MTIE, saved);
#endif
}
