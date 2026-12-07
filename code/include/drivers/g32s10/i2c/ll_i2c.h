/**
 * @file ll_i2c.h
 * @brief Inline low-level helpers for the G32S10 I2C controller.
 * @note LL APIs do not validate parameters. The caller must pass a valid
 *       i2c_regs_t instance and values within the ranges documented in each
 *       parameter descriptions.
 * @note These inline helpers only perform direct register accesses. They may
 *       be called from interrupt context when the caller owns the target
 *       controller state. Calls that touch the same controller are not
 *       reentrant and must be serialized by the caller.
 */
#ifndef LL_I2C_H
#define LL_I2C_H

#include "im_types.h"
#include "i2c_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a pointer refers to a supported I2C controller.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return true when @p i2cx is a known I2C instance, otherwise false.
 */
static inline bool ll_i2c_is_instance(const i2c_regs_t *i2cx)
{
    return (i2cx == I2C0) ||
           (i2cx == I2C1) ||
           (i2cx == I2C2);
}

/**
 * @brief Check whether an address fits the 7-bit I2C address range.
 * @param address I2C address value.
 * @return true when @p address is 0..0x7F, otherwise false.
 */
static inline bool ll_i2c_is_address_7bit_valid(uint16_t address)
{
    return address <= (I2C_TAR_ADDRESS_7BIT_MASK >> I2C_TAR_ADDRESS_SHIFT);
}

/**
 * @brief Check whether an address fits the 10-bit I2C address range.
 * @param address I2C address value.
 * @return true when @p address is 0..0x3FF, otherwise false.
 */
static inline bool ll_i2c_is_address_10bit_valid(uint16_t address)
{
    return address <= (I2C_TAR_ADDRESS_MASK >> I2C_TAR_ADDRESS_SHIFT);
}

/**
 * @brief Check whether a high-speed master code is valid.
 * @param hs_master_code High-speed master code low field.
 * @return true when @p hs_master_code is 0..7, otherwise false.
 */
static inline bool ll_i2c_is_hs_master_code_valid(uint8_t hs_master_code)
{
    return hs_master_code <= (I2C_HS_MADDR_CODE_MASK >> I2C_HS_MADDR_CODE_SHIFT);
}

/**
 * @brief Disable one I2C controller.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_disable(i2c_regs_t *i2cx)
{
    i2cx->enable = 0U;
}

/**
 * @brief Enable one I2C controller.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_enable(i2c_regs_t *i2cx)
{
    i2cx->enable = I2C_ENABLE_CONTROLLER_MASK;
}

/**
 * @brief Request abort of the current master transfer.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_abort_master_transfer(i2c_regs_t *i2cx)
{
    i2cx->enable = I2C_ENABLE_CONTROLLER_MASK | I2C_ENABLE_ABORT_MASK;
}

/**
 * @brief Read the hardware enable status.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return true when the controller reports enabled, otherwise false.
 */
static inline bool ll_i2c_is_enabled(const i2c_regs_t *i2cx)
{
    return (i2cx->enable_status & I2C_ENABLE_STATUS_ENABLED_MASK) != 0U;
}

/**
 * @brief Check whether a master abort request is still in progress.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return true when the abort bit is still set, otherwise false.
 */
static inline bool ll_i2c_is_abort_in_progress(const i2c_regs_t *i2cx)
{
    return (i2cx->enable & I2C_ENABLE_ABORT_MASK) != 0U;
}

/**
 * @brief Reset the controller configuration register.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_reset_control_config(i2c_regs_t *i2cx)
{
    i2cx->con = 0U;
}

/**
 * @brief Configure one controller for master-only operation.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_set_master_role(i2c_regs_t *i2cx)
{
    i2cx->con = (i2cx->con | I2C_CON_MASTER_MODE_MASK | I2C_CON_SLAVE_DISABLE_MASK);
}

/**
 * @brief Configure one controller for slave-only operation.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_set_slave_role(i2c_regs_t *i2cx)
{
    i2cx->con &= ~(I2C_CON_MASTER_MODE_MASK | I2C_CON_SLAVE_DISABLE_MASK);
}

/**
 * @brief Enable repeated START generation.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_restart_enable(i2c_regs_t *i2cx)
{
    i2cx->con |= I2C_CON_RESTART_EN_MASK;
}

/**
 * @brief Disable repeated START generation.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_restart_disable(i2c_regs_t *i2cx)
{
    i2cx->con &= ~I2C_CON_RESTART_EN_MASK;
}

/**
 * @brief Select 10-bit slave address matching.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_slave_address_10bit_enable(i2c_regs_t *i2cx)
{
    i2cx->con |= I2C_CON_10BITADDR_SLAVE_MASK;
}

/**
 * @brief Select 7-bit slave address matching.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_slave_address_10bit_disable(i2c_regs_t *i2cx)
{
    i2cx->con &= ~I2C_CON_10BITADDR_SLAVE_MASK;
}

/**
 * @brief Select standard-speed timing mode in the control register.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_set_speed_standard(i2c_regs_t *i2cx)
{
    i2cx->con = (i2cx->con & ~I2C_CON_SPEED_MASK) | I2C_CON_SPEED_STANDARD;
}

/**
 * @brief Select fast-speed timing mode in the control register.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_set_speed_fast(i2c_regs_t *i2cx)
{
    i2cx->con = (i2cx->con & ~I2C_CON_SPEED_MASK) | I2C_CON_SPEED_FAST;
}

/**
 * @brief Select high-speed timing mode in the control register.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_set_speed_high(i2c_regs_t *i2cx)
{
    i2cx->con = (i2cx->con & ~I2C_CON_SPEED_MASK) | I2C_CON_SPEED_HIGH;
}

/**
 * @brief Program a 7-bit master target address.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @param target_address 7-bit target slave address.
 */
static inline void ll_i2c_set_target_address_7bit(i2c_regs_t *i2cx,
                                                  uint16_t target_address)
{
    i2cx->tar = ((uint32_t)target_address) & I2C_TAR_ADDRESS_7BIT_MASK;
}

/**
 * @brief Program a 10-bit master target address.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @param target_address 10-bit target slave address.
 */
static inline void ll_i2c_set_target_address_10bit(i2c_regs_t *i2cx,
                                                   uint16_t target_address)
{
    i2cx->tar = (((uint32_t)target_address) & I2C_TAR_ADDRESS_MASK) |
                I2C_TAR_10BITADDR_MASTER_MASK;
}

/**
 * @brief Select the general-call special target.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_set_general_call_target(i2c_regs_t *i2cx)
{
    i2cx->tar = I2C_TAR_SPECIAL_MASK;
}

/**
 * @brief Select the START-byte special target.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_set_start_byte_target(i2c_regs_t *i2cx)
{
    i2cx->tar = I2C_TAR_SPECIAL_MASK | I2C_TAR_GC_OR_START_MASK;
}

/**
 * @brief Clear special-target selection bits.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_clear_special_target(i2c_regs_t *i2cx)
{
    i2cx->tar &= ~(I2C_TAR_SPECIAL_MASK | I2C_TAR_GC_OR_START_MASK);
}

/**
 * @brief Read the programmed master target address.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return Current target address field.
 */
static inline uint16_t ll_i2c_get_target_address(const i2c_regs_t *i2cx)
{
    return (uint16_t)(i2cx->tar & I2C_TAR_ADDRESS_MASK);
}

/**
 * @brief Check whether the programmed master target uses 10-bit addressing.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return true when target 10-bit mode is selected, otherwise false.
 */
static inline bool ll_i2c_is_target_10bit(const i2c_regs_t *i2cx)
{
    return (i2cx->tar & I2C_TAR_10BITADDR_MASTER_MASK) != 0U;
}

/**
 * @brief Check whether the target register selects a special command target.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return true when special target mode is selected, otherwise false.
 */
static inline bool ll_i2c_is_special_target(const i2c_regs_t *i2cx)
{
    return (i2cx->tar & I2C_TAR_SPECIAL_MASK) != 0U;
}

/**
 * @brief Program the slave address register.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @param slave_address Slave address field value.
 */
static inline void ll_i2c_set_slave_address(i2c_regs_t *i2cx,
                                            uint16_t slave_address)
{
    i2cx->sar = ((uint32_t)slave_address) & I2C_SAR_ADDRESS_MASK;
}

/**
 * @brief Read the programmed slave address.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return Current slave address field.
 */
static inline uint16_t ll_i2c_get_slave_address(const i2c_regs_t *i2cx)
{
    return (uint16_t)(i2cx->sar & I2C_SAR_ADDRESS_MASK);
}

/**
 * @brief Program the high-speed master code.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @param hs_master_code High-speed master code low field.
 */
static inline void ll_i2c_set_hs_master_code(i2c_regs_t *i2cx,
                                             uint8_t hs_master_code)
{
    i2cx->hs_maddr = ((uint32_t)hs_master_code) & I2C_HS_MADDR_CODE_MASK;
}

/**
 * @brief Read the programmed high-speed master code.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return High-speed master code low field.
 */
static inline uint8_t ll_i2c_get_hs_master_code(const i2c_regs_t *i2cx)
{
    return (uint8_t)(i2cx->hs_maddr & I2C_HS_MADDR_CODE_MASK);
}

/**
 * @brief Program standard-speed SCL high and low counts.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @param high_count SCL high count value.
 * @param low_count SCL low count value.
 */
static inline void ll_i2c_set_standard_scl_counts(i2c_regs_t *i2cx,
                                                  uint16_t high_count,
                                                  uint16_t low_count)
{
    i2cx->ss_scl_hcnt = high_count;
    i2cx->ss_scl_lcnt = low_count;
}

/**
 * @brief Program fast-speed SCL high and low counts.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @param high_count SCL high count value.
 * @param low_count SCL low count value.
 */
static inline void ll_i2c_set_fast_scl_counts(i2c_regs_t *i2cx,
                                              uint16_t high_count,
                                              uint16_t low_count)
{
    i2cx->fs_scl_hcnt = high_count;
    i2cx->fs_scl_lcnt = low_count;
}

/**
 * @brief Program high-speed SCL high and low counts.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @param high_count SCL high count value.
 * @param low_count SCL low count value.
 */
static inline void ll_i2c_set_high_scl_counts(i2c_regs_t *i2cx,
                                              uint16_t high_count,
                                              uint16_t low_count)
{
    i2cx->hs_scl_hcnt = high_count;
    i2cx->hs_scl_lcnt = low_count;
}

/**
 * @brief Program the SDA hold count.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @param hold_count SDA hold count value.
 */
static inline void ll_i2c_set_sda_hold(i2c_regs_t *i2cx, uint16_t hold_count)
{
    i2cx->sda_hold = hold_count;
}

/**
 * @brief Program the SDA setup count.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @param setup_count SDA setup count value.
 */
static inline void ll_i2c_set_sda_setup(i2c_regs_t *i2cx, uint8_t setup_count)
{
    i2cx->sda_setup = setup_count;
}

/**
 * @brief Program standard/fast spike suppression length.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @param cycles Spike suppression length in controller clock cycles.
 */
static inline void ll_i2c_set_fs_spike_length(i2c_regs_t *i2cx, uint8_t cycles)
{
    i2cx->fs_spklen = cycles;
}

/**
 * @brief Program high-speed spike suppression length.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @param cycles Spike suppression length in controller clock cycles.
 */
static inline void ll_i2c_set_hs_spike_length(i2c_regs_t *i2cx, uint8_t cycles)
{
    i2cx->hs_spklen = cycles;
}

/**
 * @brief Enable ACK response to general-call address.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_ack_general_call_enable(i2c_regs_t *i2cx)
{
    i2cx->ack_general_call = I2C_ACK_GENERAL_CALL_ENABLE_MASK;
}

/**
 * @brief Disable ACK response to general-call address.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_ack_general_call_disable(i2c_regs_t *i2cx)
{
    i2cx->ack_general_call = 0U;
}

/**
 * @brief Program the RX FIFO threshold level.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @param level RX FIFO threshold level, valid range 0..63.
 */
static inline void ll_i2c_set_rx_threshold(i2c_regs_t *i2cx, uint32_t level)
{
    i2cx->rx_tl = level;
}

/**
 * @brief Read the RX FIFO threshold level.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return RX FIFO threshold level.
 */
static inline uint32_t ll_i2c_get_rx_threshold(const i2c_regs_t *i2cx)
{
    return i2cx->rx_tl;
}

/**
 * @brief Program the TX FIFO threshold level.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @param level TX FIFO threshold level, valid range 0..64.
 */
static inline void ll_i2c_set_tx_threshold(i2c_regs_t *i2cx, uint32_t level)
{
    i2cx->tx_tl = level;
}

/**
 * @brief Read the TX FIFO threshold level.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return TX FIFO threshold level.
 */
static inline uint32_t ll_i2c_get_tx_threshold(const i2c_regs_t *i2cx)
{
    return i2cx->tx_tl;
}

/**
 * @brief Configure I2C DMA request generation.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @param dma_cr_flags Combination of I2C_DMA_CR_TX_ENABLE_MASK/RX_ENABLE control bits.
 * @param tx_level TX DMA request threshold level, valid range 0..63.
 * @param rx_level RX DMA request threshold level, valid range 0..63.
 */
static inline void ll_i2c_configure_dma(i2c_regs_t *i2cx,
                                        uint32_t dma_cr_flags,
                                        uint8_t tx_level,
                                        uint8_t rx_level)
{
    i2cx->dma_cr = 0U;
    i2cx->dma_tdlr = tx_level;
    i2cx->dma_rdlr = rx_level;
    i2cx->dma_cr = dma_cr_flags & (I2C_DMA_CR_TX_ENABLE_MASK | I2C_DMA_CR_RX_ENABLE_MASK);
}

/**
 * @brief Read the DMA control register value.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return DMA control register value.
 */
static inline uint32_t ll_i2c_get_dma_control(const i2c_regs_t *i2cx)
{
    return i2cx->dma_cr;
}

/**
 * @brief Read the DMA TX data level.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return DMA TX data level.
 */
static inline uint32_t ll_i2c_get_dma_tx_level(const i2c_regs_t *i2cx)
{
    return i2cx->dma_tdlr;
}

/**
 * @brief Read the DMA RX data level.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return DMA RX data level.
 */
static inline uint32_t ll_i2c_get_dma_rx_level(const i2c_regs_t *i2cx)
{
    return i2cx->dma_rdlr;
}

/**
 * @brief Write one DATA_CMD entry.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @param data Data byte for write commands; ignored by hardware for read commands.
 * @param flags Combination of I2C_DATA_CMD_READ_MASK/STOP/RESTART control bits.
 */
static inline void ll_i2c_write_data_cmd(i2c_regs_t *i2cx,
                                         uint8_t data,
                                         uint32_t flags)
{
    i2cx->data_cmd = (((uint32_t)data) & I2C_DATA_CMD_DATA_MASK) |
                     (flags & (I2C_DATA_CMD_READ_MASK |
                               I2C_DATA_CMD_STOP_MASK |
                               I2C_DATA_CMD_RESTART_MASK));
}

/**
 * @brief Queue one master write byte.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @param data Data byte to send.
 * @param restart true to request RESTART before this byte.
 * @param stop true to request STOP after this byte.
 */
static inline void ll_i2c_queue_master_write(i2c_regs_t *i2cx,
                                             uint8_t data,
                                             bool restart,
                                             bool stop)
{
    uint32_t flags = 0U;

    if (restart) {
        flags |= I2C_DATA_CMD_RESTART_MASK;
    }
    if (stop) {
        flags |= I2C_DATA_CMD_STOP_MASK;
    }

    ll_i2c_write_data_cmd(i2cx, data, flags);
}

/**
 * @brief Queue one master read command.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @param restart true to request RESTART before this read.
 * @param stop true to request STOP after this read.
 */
static inline void ll_i2c_queue_master_read(i2c_regs_t *i2cx,
                                            bool restart,
                                            bool stop)
{
    uint32_t flags = I2C_DATA_CMD_READ_MASK;

    if (restart) {
        flags |= I2C_DATA_CMD_RESTART_MASK;
    }
    if (stop) {
        flags |= I2C_DATA_CMD_STOP_MASK;
    }

    ll_i2c_write_data_cmd(i2cx, 0U, flags);
}

/**
 * @brief Read one received data byte from DATA_CMD.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return Received data byte.
 */
static inline uint8_t ll_i2c_read_data(const i2c_regs_t *i2cx)
{
    return (uint8_t)(i2cx->data_cmd & I2C_DATA_CMD_DATA_MASK);
}

/**
 * @brief Get the DATA_CMD register address for DMA configuration.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return Address of the DATA_CMD register.
 */
static inline uintptr_t ll_i2c_get_data_register_address(const i2c_regs_t *i2cx)
{
    return (uintptr_t)&i2cx->data_cmd;
}

/**
 * @brief Read masked interrupt status bits.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return Masked interrupt status bits.
 */
static inline uint32_t ll_i2c_get_interrupt_status(const i2c_regs_t *i2cx)
{
    return i2cx->intr_stat;
}

/**
 * @brief Read interrupt mask bits.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return Interrupt mask bits.
 */
static inline uint32_t ll_i2c_get_interrupt_mask(const i2c_regs_t *i2cx)
{
    return i2cx->intr_mask;
}

/**
 * @brief Read raw interrupt status bits.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return Raw interrupt status bits.
 */
static inline uint32_t ll_i2c_get_raw_interrupt_status(const i2c_regs_t *i2cx)
{
    return i2cx->raw_intr_stat;
}

/**
 * @brief Replace the interrupt mask register.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @param mask Interrupt mask bits to program.
 */
static inline void ll_i2c_set_interrupt_mask(i2c_regs_t *i2cx, uint32_t mask)
{
    i2cx->intr_mask = mask & I2C_INT_ALL_MASK;
}

/**
 * @brief Enable selected I2C interrupts.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @param mask Interrupt bits to enable.
 */
static inline void ll_i2c_enable_interrupts(i2c_regs_t *i2cx, uint32_t mask)
{
    i2cx->intr_mask = (i2cx->intr_mask | mask) & I2C_INT_ALL_MASK;
}

/**
 * @brief Disable selected I2C interrupts.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @param mask Interrupt bits to disable.
 */
static inline void ll_i2c_disable_interrupts(i2c_regs_t *i2cx, uint32_t mask)
{
    i2cx->intr_mask &= ~(mask & I2C_INT_ALL_MASK);
}

/**
 * @brief Mask all I2C interrupts.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_mask_all_interrupts(i2c_regs_t *i2cx)
{
    i2cx->intr_mask = 0U;
}

/**
 * @brief Clear all clearable I2C interrupts.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_clear_interrupts(const i2c_regs_t *i2cx)
{
    (void)i2cx->clr_intr;
}

/**
 * @brief Clear RX underflow interrupt.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_clear_rx_under(const i2c_regs_t *i2cx)
{
    (void)i2cx->clr_rx_under;
}

/**
 * @brief Clear RX overflow interrupt.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_clear_rx_over(const i2c_regs_t *i2cx)
{
    (void)i2cx->clr_rx_over;
}

/**
 * @brief Clear TX overflow interrupt.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_clear_tx_over(const i2c_regs_t *i2cx)
{
    (void)i2cx->clr_tx_over;
}

/**
 * @brief Clear read-request interrupt.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_clear_rd_req(const i2c_regs_t *i2cx)
{
    (void)i2cx->clr_rd_req;
}

/**
 * @brief Clear TX abort interrupt.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_clear_tx_abort(const i2c_regs_t *i2cx)
{
    (void)i2cx->clr_tx_abrt;
}

/**
 * @brief Clear RX done interrupt.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_clear_rx_done(const i2c_regs_t *i2cx)
{
    (void)i2cx->clr_rx_done;
}

/**
 * @brief Clear activity interrupt.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_clear_activity(const i2c_regs_t *i2cx)
{
    (void)i2cx->clr_activity;
}

/**
 * @brief Clear STOP-detect interrupt.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_clear_stop_detect(const i2c_regs_t *i2cx)
{
    (void)i2cx->clr_stop_det;
}

/**
 * @brief Clear START-detect interrupt.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_clear_start_detect(const i2c_regs_t *i2cx)
{
    (void)i2cx->clr_start_det;
}

/**
 * @brief Clear general-call interrupt.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 */
static inline void ll_i2c_clear_general_call(const i2c_regs_t *i2cx)
{
    (void)i2cx->clr_gen_call;
}

/**
 * @brief Read the controller status register.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return I2C status bits.
 */
static inline uint32_t ll_i2c_get_status(const i2c_regs_t *i2cx)
{
    return i2cx->status;
}

/**
 * @brief Check whether TX FIFO can accept at least one entry.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return true when TX FIFO is not full, otherwise false.
 */
static inline bool ll_i2c_is_tx_fifo_not_full(const i2c_regs_t *i2cx)
{
    return (i2cx->status & I2C_STATUS_TFNF_MASK) != 0U;
}

/**
 * @brief Check whether TX FIFO is empty.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return true when TX FIFO is empty, otherwise false.
 */
static inline bool ll_i2c_is_tx_fifo_empty(const i2c_regs_t *i2cx)
{
    return (i2cx->status & I2C_STATUS_TFE_MASK) != 0U;
}

/**
 * @brief Check whether RX FIFO contains at least one byte.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return true when RX FIFO is not empty, otherwise false.
 */
static inline bool ll_i2c_is_rx_fifo_not_empty(const i2c_regs_t *i2cx)
{
    return (i2cx->status & I2C_STATUS_RFNE_MASK) != 0U;
}

/**
 * @brief Check whether RX FIFO is full.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return true when RX FIFO is full, otherwise false.
 */
static inline bool ll_i2c_is_rx_fifo_full(const i2c_regs_t *i2cx)
{
    return (i2cx->status & I2C_STATUS_RFF_MASK) != 0U;
}

/**
 * @brief Check whether the controller reports any bus activity.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return true when the controller is active, otherwise false.
 */
static inline bool ll_i2c_is_activity(const i2c_regs_t *i2cx)
{
    return (i2cx->status & I2C_STATUS_ACTIVITY_MASK) != 0U;
}

/**
 * @brief Check whether master activity is in progress.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return true when master activity is in progress, otherwise false.
 */
static inline bool ll_i2c_is_master_activity(const i2c_regs_t *i2cx)
{
    return (i2cx->status & I2C_STATUS_MST_ACTIVITY_MASK) != 0U;
}

/**
 * @brief Check whether slave activity is in progress.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return true when slave activity is in progress, otherwise false.
 */
static inline bool ll_i2c_is_slave_activity(const i2c_regs_t *i2cx)
{
    return (i2cx->status & I2C_STATUS_SLV_ACTIVITY_MASK) != 0U;
}

/**
 * @brief Read TX FIFO level.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return Number of entries currently in TX FIFO.
 */
static inline uint32_t ll_i2c_get_tx_fifo_level(const i2c_regs_t *i2cx)
{
    return i2cx->txflr;
}

/**
 * @brief Read RX FIFO level.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return Number of entries currently in RX FIFO.
 */
static inline uint32_t ll_i2c_get_rx_fifo_level(const i2c_regs_t *i2cx)
{
    return i2cx->rxflr;
}

/**
 * @brief Read the TX abort source register.
 * @param i2cx Valid I2C register block pointer; must not be NULL.
 * @return TX abort source bits.
 */
static inline uint32_t ll_i2c_get_tx_abort_source(const i2c_regs_t *i2cx)
{
    return i2cx->tx_abrt_source;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_I2C_H */
