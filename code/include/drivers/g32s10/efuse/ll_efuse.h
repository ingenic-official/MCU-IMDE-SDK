/**
 * @file ll_efuse.h
 * @brief Inline low-level helpers for the G32S10 EFUSE register block.
 * @note LL APIs do not validate parameters. The caller must pass a valid
 *       efuse_regs_t instance and field values within the hardware limits.
 * @note These register-access helpers may be called from interrupt context.
 *       They keep no software state and are reentrant for independent EFUSE
 *       instances. Concurrent access to the same EFUSE instance must be
 *       serialized by the caller, especially start/reset/clear helpers that
 *       modify command, state, or data registers.
 */
#ifndef LL_EFUSE_H
#define LL_EFUSE_H

#include <stdbool.h>

#include "efuse_regs.h"
#include "im_field.h"
#include "im_mmio.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Read EFUSE control register.
 * @param efusex Valid EFUSE register block pointer; must not be NULL.
 * @return Raw EFUSE_CTRL value.
 * @note See file-level note for interrupt-context and reentrancy limits.
 */
static inline uint32_t ll_efuse_get_ctrl(efuse_regs_t *efusex)
{
    return efusex->ctrl;
}

/**
 * @brief Read EFUSE timing configuration register.
 * @param efusex Valid EFUSE register block pointer; must not be NULL.
 * @return Raw EFUSE_CFG value.
 * @note See file-level note for interrupt-context and reentrancy limits.
 */
static inline uint32_t ll_efuse_get_cfg(efuse_regs_t *efusex)
{
    return efusex->cfg;
}

/**
 * @brief Read EFUSE state register.
 * @param efusex Valid EFUSE register block pointer; must not be NULL.
 * @return Raw EFUSE_STATE value.
 * @note See file-level note for interrupt-context and reentrancy limits.
 */
static inline uint32_t ll_efuse_get_state(efuse_regs_t *efusex)
{
    return efusex->state;
}

/**
 * @brief Read EFUSE data register.
 * @param efusex Valid EFUSE register block pointer; must not be NULL.
 * @return Raw EFUSE_DATA value.
 * @note See file-level note for interrupt-context and reentrancy limits.
 */
static inline uint32_t ll_efuse_get_data(efuse_regs_t *efusex)
{
    return efusex->data;
}

/**
 * @brief Read EFUSE special-segment control register.
 * @param efusex Valid EFUSE register block pointer; must not be NULL.
 * @return Raw EFUSE_SPESEG value.
 * @note See file-level note for interrupt-context and reentrancy limits.
 */
static inline uint32_t ll_efuse_get_speseg(efuse_regs_t *efusex)
{
    return efusex->speseg;
}

/**
 * @brief Read EFUSE PSRAM state register.
 * @param efusex Valid EFUSE register block pointer; must not be NULL.
 * @return Raw EFUSE_PSRAM_STATE value.
 * @note See file-level note for interrupt-context and reentrancy limits.
 */
static inline uint32_t ll_efuse_get_psram_state(efuse_regs_t *efusex)
{
    return efusex->psram_state;
}

/**
 * @brief Clear EFUSE data register.
 * @param efusex Valid EFUSE register block pointer; must not be NULL.
 * @note See file-level note for interrupt-context and reentrancy limits.
 */
static inline void ll_efuse_clear_data(efuse_regs_t *efusex)
{
    efusex->data = 0U;
}

/**
 * @brief Atomically clear selected EFUSE state bits.
 * @param efusex Valid EFUSE register block pointer; must not be NULL.
 * @param mask EFUSE_STATE bit mask to clear.
 * @note See file-level note for interrupt-context and reentrancy limits.
 */
static inline void ll_efuse_clear_state_bits(efuse_regs_t *efusex, uint32_t mask)
{
    im_mmio_clear_bits_32((uintptr_t)&efusex->state, mask);
}

/**
 * @brief Clear EFUSE read-done state bit.
 * @param efusex Valid EFUSE register block pointer; must not be NULL.
 * @note See file-level note for interrupt-context and reentrancy limits.
 */
static inline void ll_efuse_clear_read_done(efuse_regs_t *efusex)
{
    im_mmio_clear_bits_32((uintptr_t)&efusex->state, EFUSE_STATE_RD_DONE);
}

/**
 * @brief Clear EFUSE write-done state bit.
 * @param efusex Valid EFUSE register block pointer; must not be NULL.
 * @note See file-level note for interrupt-context and reentrancy limits.
 */
static inline void ll_efuse_clear_write_done(efuse_regs_t *efusex)
{
    im_mmio_clear_bits_32((uintptr_t)&efusex->state, EFUSE_STATE_WR_DONE);
}

/**
 * @brief Enable EFUSE special-segment access for the next operation.
 * @param efusex Valid EFUSE register block pointer; must not be NULL.
 * @note See file-level note for interrupt-context and reentrancy limits.
 */
static inline void ll_efuse_enable_special_access(efuse_regs_t *efusex)
{
    efusex->speen = EFUSE_SPEEN_KEY;
}

/**
 * @brief Start one blocking-polled EFUSE read transaction.
 * @param efusex Valid EFUSE register block pointer; must not be NULL.
 * @param addr EFUSE byte address.
 * @param blen Byte length. Hardware accepts 1 through 4 bytes.
 * @param use_backup Set EFUSE_CTRL_REDN for protection/special backup access.
 * @return true when the read transaction was started, otherwise false.
 * @note See file-level note for interrupt-context and reentrancy limits.
 */
static inline bool ll_efuse_start_read(efuse_regs_t *efusex,
                                       uint32_t addr,
                                       uint32_t blen,
                                       bool use_backup)
{
    uint32_t value;

    if ((blen < 1U) || (blen > 4U)) {
        return false;
    }

    efusex->ctrl = EFUSE_CTRL_RESET;
    efusex->data = 0U;

    value = EFUSE_CTRL_RESET;
    if (use_backup) {
        value |= EFUSE_CTRL_REDN;
    }
    value = im_field_write_32(value,
                              EFUSE_CTRL_ADDR_MASK,
                              EFUSE_CTRL_ADDR_SHIFT,
                              addr);
    value = im_field_write_32(value,
                              EFUSE_CTRL_LEN_MASK,
                              EFUSE_CTRL_LEN_SHIFT,
                              blen - 1U);
    value = im_field_write_32(value,
                              EFUSE_CTRL_RDEN_MASK,
                              EFUSE_CTRL_RDEN_SHIFT,
                              1U);
    efusex->ctrl = value;
    return true;
}

/**
 * @brief Start one blocking-polled EFUSE write transaction.
 * @param efusex Valid EFUSE register block pointer; must not be NULL.
 * @param addr EFUSE byte address.
 * @param data Packed little-endian write data.
 * @param blen Byte length. Hardware accepts 1 through 4 bytes.
 * @param use_backup Set EFUSE_CTRL_REDN for protection/special backup access.
 * @return true when the write transaction was started, otherwise false.
 * @note See file-level note for interrupt-context and reentrancy limits.
 */
static inline bool ll_efuse_start_write(efuse_regs_t *efusex,
                                        uint32_t addr,
                                        uint32_t data,
                                        uint32_t blen,
                                        bool use_backup)
{
    uint32_t value;

    if ((blen < 1U) || (blen > 4U)) {
        return false;
    }

    efusex->ctrl = EFUSE_CTRL_RESET;
    efusex->data = data;

    value = EFUSE_CTRL_RESET;
    if (use_backup) {
        value |= EFUSE_CTRL_REDN;
    }
    value = im_field_write_32(value,
                              EFUSE_CTRL_ADDR_MASK,
                              EFUSE_CTRL_ADDR_SHIFT,
                              addr);
    value = im_field_write_32(value,
                              EFUSE_CTRL_LEN_MASK,
                              EFUSE_CTRL_LEN_SHIFT,
                              blen - 1U);
    value = im_field_write_32(value,
                              EFUSE_CTRL_WREN_MASK,
                              EFUSE_CTRL_WREN_SHIFT,
                              1U);
    efusex->ctrl = value;
    return true;
}

/**
 * @brief Test whether EFUSE read transaction is done.
 * @param efusex Valid EFUSE register block pointer; must not be NULL.
 * @return Non-zero when the read-done bit is set, otherwise zero.
 * @note See file-level note for interrupt-context and reentrancy limits.
 */
static inline uint32_t ll_efuse_read_done(efuse_regs_t *efusex)
{
    return im_mmio_read_bit_32((uintptr_t)&efusex->state, EFUSE_STATE_RD_DONE_SHIFT);
}

/**
 * @brief Test whether EFUSE write transaction is done.
 * @param efusex Valid EFUSE register block pointer; must not be NULL.
 * @return Non-zero when the write-done bit is set, otherwise zero.
 * @note See file-level note for interrupt-context and reentrancy limits.
 */
static inline uint32_t ll_efuse_write_done(efuse_regs_t *efusex)
{
    return im_mmio_read_bit_32((uintptr_t)&efusex->state, EFUSE_STATE_WR_DONE_SHIFT);
}

/**
 * @brief Reset EFUSE command/data state used by HAL transactions.
 * @param efusex Valid EFUSE register block pointer; must not be NULL.
 * @note See file-level note for interrupt-context and reentrancy limits.
 */
static inline void ll_efuse_reset(efuse_regs_t *efusex)
{
    im_mmio_clear_bits_32((uintptr_t)&efusex->state, EFUSE_STATE_DONE_MASK);
    efusex->data = 0U;
    efusex->ctrl = 0U;
    efusex->ctrl = EFUSE_CTRL_RESET;
}

/**
 * @brief Write EFUSE timing configuration register.
 * @param efusex Valid EFUSE register block pointer; must not be NULL.
 * @param value Raw EFUSE_CFG value.
 * @note See file-level note for interrupt-context and reentrancy limits.
 */
static inline void ll_efuse_set_cfg(efuse_regs_t *efusex, uint32_t value)
{
    efusex->cfg = value;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_EFUSE_H */
