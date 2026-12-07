/**
 * @file ll_v0.h
 * @brief Inline low-level helpers for the G32S10 V0 CCU and CLINT register blocks.
 * @note LL APIs do not validate parameters. The caller must pass valid register
 *       block pointers and values within the documented hardware ranges.
 */
#ifndef LL_V0_H
#define LL_V0_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "im_config.h"
#include "v0_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==========================================================================
 * CPU Memory Ordering
 * ========================================================================== */

/**
 * @brief Issue a memory fence for inter-core register access ordering.
 */
static inline void ll_v0_fence(void)
{
#if defined(__riscv)
    __asm__ volatile ("fence rw, rw" ::: "memory");
#else
    __asm__ volatile ("" ::: "memory");
#endif
}

/* ==========================================================================
 * CCSR Register (0x000)
 * ========================================================================== */

/**
 * @brief Read the V0 core control/status register.
 * @param v0 V0 CCU register block pointer.
 * @return CCSR register value.
 */
static inline uint32_t ll_v0_ccu_get_ccsr(const v0_regs_t *v0)
{
    return v0->ccsr;
}

/**
 * @brief Disable V0 host-notify interrupt.
 * @param v0 V0 CCU register block pointer.
 */
static inline void ll_v0_boot_disable_ccu_irq(v0_regs_t *v0)
{
    v0->ccsr &= ~V0_CCSR_IE_MASK;
}

/**
 * @brief Enable V0 host-notify interrupt.
 * @param v0 V0 CCU register block pointer.
 */
static inline void ll_v0_boot_enable_ccu_irq(v0_regs_t *v0)
{
    v0->ccsr |= V0_CCSR_IE_MASK;
}

/**
 * @brief Enable V0 CCU bus mask.
 * @param v0 V0 CCU register block pointer.
 */
static inline void ll_v0_boot_enable_bus(v0_regs_t *v0)
{
    v0->ccsr |= V0_CCSR_BUS_MASK_MASK;
}

/**
 * @brief Check whether the V0 core reset status bit is set.
 * @param v0 V0 CCU register block pointer.
 * @return true when CCSR.RESET is set.
 */
static inline bool ll_v0_ccu_is_reset(const v0_regs_t *v0)
{
    return (v0->ccsr & V0_CCSR_RESET_MASK) != 0U;
}

/**
 * @brief Check whether the V0 core sleep status bit is set.
 * @param v0 V0 CCU register block pointer.
 * @return true when CCSR.SLEEP is set.
 */
static inline bool ll_v0_ccu_is_sleep(const v0_regs_t *v0)
{
    return (v0->ccsr & V0_CCSR_SLEEP_MASK) != 0U;
}

/**
 * @brief Check whether the V0 bus idle status bit is set.
 * @param v0 V0 CCU register block pointer.
 * @return true when CCSR.BUS_IDLE is set.
 */
static inline bool ll_v0_ccu_is_bus_idle(const v0_regs_t *v0)
{
    return (v0->ccsr & V0_CCSR_BUS_IDLE_MASK) != 0U;
}

/* ==========================================================================
 * CRER Register (0x004)
 * ========================================================================== */

/**
 * @brief Set V0 core reset entry point.
 * @param v0 V0 CCU register block pointer.
 * @param entry Reset entry address.
 */
static inline void ll_v0_boot_set_entry(v0_regs_t *v0, uint32_t entry)
{
    v0->crer = entry;
}

/**
 * @brief Read the V0 core reset entry register.
 * @param v0 V0 CCU register block pointer.
 * @return CRER register value.
 */
static inline uint32_t ll_v0_ccu_get_crer(const v0_regs_t *v0)
{
    return v0->crer;
}

/* ==========================================================================
 * FROM_HOST / TO_HOST Mailbox Registers (0x008 / 0x00C)
 * ========================================================================== */

/**
 * @brief Read host-to-V0 mailbox register.
 * @param v0 V0 CCU register block pointer.
 * @return FROM_HOST register value.
 */
static inline uint32_t ll_v0_mailbox_get_from_host(const v0_regs_t *v0)
{
    return v0->from_host;
}

/**
 * @brief Write host-to-V0 mailbox register.
 * @param v0 V0 CCU register block pointer.
 * @param message Value to write.
 */
static inline void ll_v0_mailbox_set_from_host(v0_regs_t *v0, uint32_t message)
{
    v0->from_host = message;
}

/**
 * @brief Read V0-to-host mailbox register.
 * @param v0 V0 CCU register block pointer.
 * @return TO_HOST register value.
 */
static inline uint32_t ll_v0_mailbox_get_to_host(const v0_regs_t *v0)
{
    return v0->to_host;
}

/**
 * @brief Write V0-to-host mailbox register.
 * @param v0 V0 CCU register block pointer.
 * @param message Value to write.
 */
static inline void ll_v0_mailbox_set_to_host(v0_regs_t *v0, uint32_t message)
{
    v0->to_host = message;
}

/* ==========================================================================
 * SIP Register (0x030)
 * ========================================================================== */

/**
 * @brief Read the effective V0 software interrupt pending bit.
 * @param v0 V0 CCU register block pointer.
 * @return Non-zero when SIP bit0 is set.
 */
static inline uint32_t ll_v0_sip_get_pending(const v0_regs_t *v0)
{
    return v0->sip & V0_SIP_PENDING_MASK;
}

/**
 * @brief Write the V0 software interrupt pending bit.
 * @param v0 V0 CCU register block pointer.
 * @param value Value to write. Only bit0 is forwarded to hardware.
 */
static inline void ll_v0_sip_write_pending(v0_regs_t *v0, uint32_t value)
{
    v0->sip = value & V0_SIP_PENDING_MASK;
}

/**
 * @brief Set the V0 software interrupt pending bit.
 * @param v0 V0 CCU register block pointer.
 */
static inline void ll_v0_sip_set_pending(v0_regs_t *v0)
{
    ll_v0_sip_write_pending(v0, V0_SIP_PENDING_MASK);
}

/**
 * @brief Clear the V0 software interrupt pending bit.
 * @param v0 V0 CCU register block pointer.
 */
static inline void ll_v0_sip_clear_pending(v0_regs_t *v0)
{
    ll_v0_sip_write_pending(v0, 0U);
}

/* ==========================================================================
 * PMA_ADDR / PMA_CFG Registers (0x040-0x07C)
 * ========================================================================== */

#if defined(CONFIG_BUILD_CORE_V1)

#define V0_PMA_ADDR_MODE_TOR    1U
#define V0_PMA_ADDR_MODE_NAPOT  3U

/**
 * @brief Encode a TOR PMA address boundary.
 * @param end TOR region end address.
 * @return Raw PMA_ADDR register value.
 */
static inline uint32_t ll_v0_pma_encode_tor_addr(uintptr_t end)
{
    return (uint32_t)(end >> 2U);
}

/**
 * @brief Encode a NAPOT PMA address range.
 * @param start NAPOT region start address.
 * @param size_bytes NAPOT region size in bytes.
 * @return Raw PMA_ADDR register value.
 */
static inline uint32_t ll_v0_pma_encode_napot_addr(uintptr_t start,
                                                   size_t size_bytes)
{
    return (uint32_t)((start >> 2U) |
                      ((((uintptr_t)size_bytes) - 1U) >> 3U));
}

/**
 * @brief Encode a PMA_CFG register value.
 * @param addr_mode PMA address matching mode.
 * @param readable Read permission.
 * @param writable Write permission.
 * @param executable Execute permission.
 * @param cacheable Cacheable attribute.
 * @return Raw PMA_CFG register value.
 */
static inline uint32_t ll_v0_pma_encode_cfg(uint32_t addr_mode,
                                            bool readable,
                                            bool writable,
                                            bool executable,
                                            bool cacheable)
{
    uint32_t cfg = 0U;

    if (readable) {
        cfg |= V0_PMA_CFG_R_MASK;
    }
    if (writable) {
        cfg |= V0_PMA_CFG_W_MASK;
    }
    if (executable) {
        cfg |= V0_PMA_CFG_X_MASK;
    }
    if (cacheable) {
        cfg |= V0_PMA_CFG_C_MASK;
    }

    cfg |= (addr_mode << V0_PMA_CFG_A_SHIFT) & V0_PMA_CFG_A_MASK;
    return cfg;
}

/**
 * @brief Encode a TOR PMA_CFG register value.
 */
static inline uint32_t ll_v0_pma_encode_tor_cfg(bool readable,
                                                bool writable,
                                                bool executable,
                                                bool cacheable)
{
    return ll_v0_pma_encode_cfg(V0_PMA_ADDR_MODE_TOR,
                                readable,
                                writable,
                                executable,
                                cacheable);
}

/**
 * @brief Encode a NAPOT PMA_CFG register value.
 */
static inline uint32_t ll_v0_pma_encode_napot_cfg(bool readable,
                                                  bool writable,
                                                  bool executable,
                                                  bool cacheable)
{
    return ll_v0_pma_encode_cfg(V0_PMA_ADDR_MODE_NAPOT,
                                readable,
                                writable,
                                executable,
                                cacheable);
}

/**
 * @brief Write one PMA address register.
 * @param v0 V0 CCU register block pointer.
 * @param region PMA region index.
 * @param addr_value Raw PMA address register value.
 */
static inline void ll_v0_boot_set_pma_addr(v0_regs_t *v0,
                                           uint32_t region,
                                           uint32_t addr_value)
{
    v0->pma_addr[region] = addr_value;
}

/**
 * @brief Write one PMA config register.
 * @param v0 V0 CCU register block pointer.
 * @param region PMA region index.
 * @param cfg_value Raw PMA config register value.
 */
static inline void ll_v0_boot_set_pma_cfg(v0_regs_t *v0,
                                          uint32_t region,
                                          uint32_t cfg_value)
{
    v0->pma_cfg[region] = cfg_value;
}

/**
 * @brief Read one PMA address register.
 * @param v0 V0 CCU register block pointer.
 * @param region PMA region index.
 * @return Raw PMA address register value.
 */
static inline uint32_t ll_v0_pma_get_addr(const v0_regs_t *v0, uint32_t region)
{
    return v0->pma_addr[region];
}

/**
 * @brief Read one PMA config register.
 * @param v0 V0 CCU register block pointer.
 * @param region PMA region index.
 * @return Raw PMA config register value.
 */
static inline uint32_t ll_v0_pma_get_cfg(const v0_regs_t *v0, uint32_t region)
{
    return v0->pma_cfg[region];
}

#endif /* CONFIG_BUILD_CORE_V1 */

/* ==========================================================================
 * CSRR Register (0x0F0)
 * ========================================================================== */

/**
 * @brief Hold V0 core in reset.
 * @param v0 V0 CCU register block pointer.
 */
static inline void ll_v0_boot_hold_reset(v0_regs_t *v0)
{
    v0->csrr |= V0_CSRR_RSTS_MASK;
}

/**
 * @brief Release V0 core from reset.
 * @param v0 V0 CCU register block pointer.
 */
static inline void ll_v0_boot_release_reset(v0_regs_t *v0)
{
    v0->csrr &= ~V0_CSRR_RSTS_MASK;
}

/**
 * @brief Read V0 core software reset register.
 * @param v0 V0 CCU register block pointer.
 * @return CSRR register value.
 */
static inline uint32_t ll_v0_reset_get_csrr(const v0_regs_t *v0)
{
    return v0->csrr;
}

/**
 * @brief Check whether V0 reset is held.
 * @param v0 V0 CCU register block pointer.
 * @return true when CSRR.RSTS is set.
 */
static inline bool ll_v0_reset_is_held(const v0_regs_t *v0)
{
    return (v0->csrr & V0_CSRR_RSTS_MASK) != 0U;
}

/* ==========================================================================
 * V0 CLINT MSIP / MTIME / MTIMECMP Registers
 * ========================================================================== */

/**
 * @brief Read the effective CLINT MSIP pending bit.
 * @param clint V0 CLINT register block pointer.
 * @return Non-zero when MSIP bit0 is set.
 */
static inline uint32_t ll_v0_clint_get_msip(const v0_clint_regs_t *clint)
{
    return clint->msip & CLINT_MSIP_PENDING_MASK;
}

/**
 * @brief Write the CLINT MSIP pending bit.
 * @param clint V0 CLINT register block pointer.
 * @param value Value to write. Only bit0 is forwarded to hardware.
 */
static inline void ll_v0_clint_write_msip(v0_clint_regs_t *clint, uint32_t value)
{
    clint->msip = value & CLINT_MSIP_PENDING_MASK;
}

/**
 * @brief Set the CLINT MSIP pending bit.
 * @param clint V0 CLINT register block pointer.
 */
static inline void ll_v0_clint_set_msip(v0_clint_regs_t *clint)
{
    ll_v0_clint_write_msip(clint, CLINT_MSIP_PENDING_MASK);
}

/**
 * @brief Clear the CLINT MSIP pending bit.
 * @param clint V0 CLINT register block pointer.
 */
static inline void ll_v0_clint_clear_msip(v0_clint_regs_t *clint)
{
    ll_v0_clint_write_msip(clint, 0U);
}

/**
 * @brief Read CLINT MTIME low word.
 * @param clint V0 CLINT register block pointer.
 * @return MTIME low word.
 */
static inline uint32_t ll_v0_clint_get_mtime_low(const v0_clint_regs_t *clint)
{
    return clint->mtime_low;
}

/**
 * @brief Read CLINT MTIME high word.
 * @param clint V0 CLINT register block pointer.
 * @return MTIME high word.
 */
static inline uint32_t ll_v0_clint_get_mtime_high(const v0_clint_regs_t *clint)
{
    return clint->mtime_high;
}

/**
 * @brief Write CLINT MTIME low word.
 * @param clint V0 CLINT register block pointer.
 * @param value Value to write.
 */
static inline void ll_v0_clint_set_mtime_low(v0_clint_regs_t *clint, uint32_t value)
{
    clint->mtime_low = value;
}

/**
 * @brief Write CLINT MTIME high word.
 * @param clint V0 CLINT register block pointer.
 * @param value Value to write.
 */
static inline void ll_v0_clint_set_mtime_high(v0_clint_regs_t *clint, uint32_t value)
{
    clint->mtime_high = value;
}

/**
 * @brief Write CLINT MTIMECMP low word for one hart.
 * @param clint V0 CLINT register block pointer.
 * @param hart_id Hart index.
 * @param value Value to write.
 */
static inline void ll_v0_clint_set_mtimecmp_low(v0_clint_regs_t *clint,
                                                uint32_t hart_id,
                                                uint32_t value)
{
    clint->mtimecmp[hart_id].low = value;
}

/**
 * @brief Write CLINT MTIMECMP high word for one hart.
 * @param clint V0 CLINT register block pointer.
 * @param hart_id Hart index.
 * @param value Value to write.
 */
static inline void ll_v0_clint_set_mtimecmp_high(v0_clint_regs_t *clint,
                                                 uint32_t hart_id,
                                                 uint32_t value)
{
    clint->mtimecmp[hart_id].high = value;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_V0_H */
