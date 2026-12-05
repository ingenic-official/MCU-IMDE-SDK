/**
 * @file ll_isp_resp.h
 * @brief Inline low-level helpers for the G32S10 ISP RESP block.
 * @note LL APIs do not validate parameters. The caller must pass a valid
 *       isp_regs_t instance and values within the ranges documented in each
 *       parameter description. All functions may be called from interrupt
 *       context.
 */
#ifndef LL_ISP_RESP_H
#define LL_ISP_RESP_H

#include "isp_regs.h"
#include "im_field.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Trigger clearing all RESP interrupt information.
 * @param ispx ISP register block pointer.
 * @note Writing 1 to INT_CTRL.ALL_CLR clears COMMON, UNUSUAL, BACKUP, and
 *       related interrupt information registers. The read-modify-write keeps
 *       the C0/U0/B0 read-clear configuration bits unchanged. Hardware clears
 *       ALL_CLR back to 0 after the clear request is accepted.
 */
static inline void ll_isp_resp_trigger_all_clear(isp_regs_t *ispx)
{
    ispx->resp.int_ctrl |= ISP_RESP_CTRL_ALL_CLR_MASK;
}

/**
 * @brief Enable read-clear for COMMON_0 interrupt state reads.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_resp_enable_common0_read_clear(isp_regs_t *ispx)
{
    ispx->resp.int_ctrl |= ISP_RESP_CTRL_C0_RD_CLR_MASK;
}

/**
 * @brief Disable read-clear for COMMON_0 interrupt state reads.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_resp_disable_common0_read_clear(isp_regs_t *ispx)
{
    ispx->resp.int_ctrl &= ~ISP_RESP_CTRL_C0_RD_CLR_MASK;
}

/**
 * @brief Read whether COMMON_0 interrupt state uses read-clear mode.
 * @param ispx ISP register block pointer.
 * @return true when INT_CTRL.C0_RD_CLR is set, otherwise false.
 */
static inline bool ll_isp_resp_is_common0_read_clear_enabled(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->resp.int_ctrl,
                            ISP_RESP_CTRL_C0_RD_CLR_MASK,
                            ISP_RESP_CTRL_C0_RD_CLR_SHIFT) != 0U;
}

/**
 * @brief Enable read-clear for UNUSUAL_0 interrupt state reads.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_resp_enable_unusual0_read_clear(isp_regs_t *ispx)
{
    ispx->resp.int_ctrl |= ISP_RESP_CTRL_U0_RD_CLR_MASK;
}

/**
 * @brief Disable read-clear for UNUSUAL_0 interrupt state reads.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_resp_disable_unusual0_read_clear(isp_regs_t *ispx)
{
    ispx->resp.int_ctrl &= ~ISP_RESP_CTRL_U0_RD_CLR_MASK;
}

/**
 * @brief Read whether UNUSUAL_0 interrupt state uses read-clear mode.
 * @param ispx ISP register block pointer.
 * @return true when INT_CTRL.U0_RD_CLR is set, otherwise false.
 */
static inline bool ll_isp_resp_is_unusual0_read_clear_enabled(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->resp.int_ctrl,
                            ISP_RESP_CTRL_U0_RD_CLR_MASK,
                            ISP_RESP_CTRL_U0_RD_CLR_SHIFT) != 0U;
}

/**
 * @brief Enable read-clear for BACKUP_0 interrupt state reads.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_resp_enable_backup0_read_clear(isp_regs_t *ispx)
{
    ispx->resp.int_ctrl |= ISP_RESP_CTRL_B0_RD_CLR_MASK;
}

/**
 * @brief Disable read-clear for BACKUP_0 interrupt state reads.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_resp_disable_backup0_read_clear(isp_regs_t *ispx)
{
    ispx->resp.int_ctrl &= ~ISP_RESP_CTRL_B0_RD_CLR_MASK;
}

/**
 * @brief Read whether BACKUP_0 interrupt state uses read-clear mode.
 * @param ispx ISP register block pointer.
 * @return true when INT_CTRL.B0_RD_CLR is set, otherwise false.
 */
static inline bool ll_isp_resp_is_backup0_read_clear_enabled(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->resp.int_ctrl,
                            ISP_RESP_CTRL_B0_RD_CLR_MASK,
                            ISP_RESP_CTRL_B0_RD_CLR_SHIFT) != 0U;
}

/**
 * @brief Write the complete COMMON_0 interrupt enable register.
 * @param ispx ISP register block pointer.
 * @param enable_mask Full raw INT_EN value. This overwrites all COMMON_0
 *                    enable bits; bit 1 enables the corresponding interrupt
 *                    source, and bit 0 disables it.
 * @note COMMON_0 bit2  reports AE static done.
 * @note COMMON_0 bit3  reports AE histogram done.
 * @note COMMON_0 bit16 reports TOP stop done.
 * @note COMMON_0 bit20 reports GPL_WDMA frame done.
 * @note COMMON_0 bit26 reports IPC frame start.
 * @note COMMON_0 bit27 reports IPC frame done.
 * @note COMMON_0 bit28 reports IPC channel 0 start.
 * @note COMMON_0 bit30 reports IPC channel 0 end.
 */
static inline void ll_isp_resp_set_common0_interrupt_enable(isp_regs_t *ispx,
                                                            uint32_t enable_mask)
{
    ispx->resp.common0.int_en = enable_mask;
}

/**
 * @brief Clear selected COMMON_0 pending interrupt bits.
 * @param ispx ISP register block pointer.
 * @param clear_mask Raw INT_CLR value. Bit 1 clears the corresponding pending
 *                   bit, and bit 0 leaves it unchanged.
 * @note COMMON_0 bit meanings: see
 *       ll_isp_resp_set_common0_interrupt_enable().
 */
static inline void ll_isp_resp_clear_common0_interrupt(isp_regs_t *ispx,
                                                       uint32_t clear_mask)
{
    ispx->resp.common0.int_clr = clear_mask;
}

/**
 * @brief Read raw COMMON_0 pending interrupt state.
 * @param ispx ISP register block pointer.
 * @return Raw INT_STATE value. Bit 1 means the corresponding interrupt is
 *         pending, and bit 0 means it is not pending.
 * @note If INT_CTRL.C0_RD_CLR is enabled, this read also clears the returned
 *       pending bits in hardware. COMMON_0 bit meanings: see
 *       ll_isp_resp_set_common0_interrupt_enable().
 */
static inline uint32_t ll_isp_resp_read_common0_interrupt_state(const isp_regs_t *ispx)
{
    return ispx->resp.common0.int_state;
}

/**
 * @brief Write the complete COMMON_0 interrupt mask register.
 * @param ispx ISP register block pointer.
 * @param mask Full raw INT_MASK value. This overwrites all COMMON_0 mask bits;
 *             for each bit, 1 allows a pending state to generate a CPU
 *             interrupt, and 0 prevents a pending state from generating a CPU
 *             interrupt.
 * @note COMMON_0 bit meanings: see
 *       ll_isp_resp_set_common0_interrupt_enable().
 */
static inline void ll_isp_resp_set_common0_interrupt_mask(isp_regs_t *ispx,
                                                          uint32_t mask)
{
    ispx->resp.common0.int_mask = mask;
}

/**
 * @brief Write the complete UNUSUAL_0 interrupt enable register.
 * @param ispx ISP register block pointer.
 * @param enable_mask Full raw INT_EN value. This overwrites all UNUSUAL_0
 *                    enable bits; bit 1 enables the corresponding interrupt
 *                    source, and bit 0 disables it.
 * @note UNUSUAL_0 bit2 reports IPC size error.
 * @note UNUSUAL_0 bit3 reports IPC overflow.
 * @note UNUSUAL_0 bit6 reports AE statistics DMA error.
 * @note UNUSUAL_0 bit7 reports AE histogram DMA error.
 */
static inline void ll_isp_resp_set_unusual0_interrupt_enable(isp_regs_t *ispx,
                                                             uint32_t enable_mask)
{
    ispx->resp.unusual0.int_en = enable_mask;
}

/**
 * @brief Clear selected UNUSUAL_0 pending interrupt bits.
 * @param ispx ISP register block pointer.
 * @param clear_mask Raw INT_CLR value. Bit 1 clears the corresponding pending
 *                   bit, and bit 0 leaves it unchanged.
 * @note UNUSUAL_0 bit meanings: see
 *       ll_isp_resp_set_unusual0_interrupt_enable().
 */
static inline void ll_isp_resp_clear_unusual0_interrupt(isp_regs_t *ispx,
                                                        uint32_t clear_mask)
{
    ispx->resp.unusual0.int_clr = clear_mask;
}

/**
 * @brief Read raw UNUSUAL_0 pending interrupt state.
 * @param ispx ISP register block pointer.
 * @return Raw INT_STATE value. Bit 1 means the corresponding interrupt is
 *         pending, and bit 0 means it is not pending.
 * @note If INT_CTRL.U0_RD_CLR is enabled, this read also clears the returned
 *       pending bits in hardware. UNUSUAL_0 bit meanings: see
 *       ll_isp_resp_set_unusual0_interrupt_enable().
 */
static inline uint32_t ll_isp_resp_read_unusual0_interrupt_state(const isp_regs_t *ispx)
{
    return ispx->resp.unusual0.int_state;
}

/**
 * @brief Write the complete UNUSUAL_0 interrupt mask register.
 * @param ispx ISP register block pointer.
 * @param mask Full raw INT_MASK value. This overwrites all UNUSUAL_0 mask
 *             bits; for each bit, 1 allows a pending state to generate a CPU
 *             interrupt, and 0 prevents a pending state from generating a CPU
 *             interrupt.
 * @note UNUSUAL_0 bit meanings: see
 *       ll_isp_resp_set_unusual0_interrupt_enable().
 */
static inline void ll_isp_resp_set_unusual0_interrupt_mask(isp_regs_t *ispx,
                                                           uint32_t mask)
{
    ispx->resp.unusual0.int_mask = mask;
}

/**
 * @brief Write the complete BACKUP_0 interrupt enable register.
 * @param ispx ISP register block pointer.
 * @param enable_mask Full raw INT_EN value. This overwrites all BACKUP_0
 *                    enable bits; bit 1 enables the corresponding interrupt
 *                    source, and bit 0 disables it.
 * @note BACKUP_0 bit9 reports DMSC frame done.
 * @note BACKUP_0 bit23 reports AE frame done.
 */
static inline void ll_isp_resp_set_backup0_interrupt_enable(isp_regs_t *ispx,
                                                            uint32_t enable_mask)
{
    ispx->resp.backup0.int_en = enable_mask;
}

/**
 * @brief Clear selected BACKUP_0 pending interrupt bits.
 * @param ispx ISP register block pointer.
 * @param clear_mask Raw INT_CLR value. Bit 1 clears the corresponding pending
 *                   bit, and bit 0 leaves it unchanged.
 * @note BACKUP_0 bit meanings: see
 *       ll_isp_resp_set_backup0_interrupt_enable().
 */
static inline void ll_isp_resp_clear_backup0_interrupt(isp_regs_t *ispx,
                                                       uint32_t clear_mask)
{
    ispx->resp.backup0.int_clr = clear_mask;
}

/**
 * @brief Read raw BACKUP_0 pending interrupt state.
 * @param ispx ISP register block pointer.
 * @return Raw INT_STATE value. Bit 1 means the corresponding interrupt is
 *         pending, and bit 0 means it is not pending.
 * @note If INT_CTRL.B0_RD_CLR is enabled, this read also clears the returned
 *       pending bits in hardware. BACKUP_0 bit meanings: see
 *       ll_isp_resp_set_backup0_interrupt_enable().
 */
static inline uint32_t ll_isp_resp_read_backup0_interrupt_state(const isp_regs_t *ispx)
{
    return ispx->resp.backup0.int_state;
}

/**
 * @brief Write the complete BACKUP_0 interrupt mask register.
 * @param ispx ISP register block pointer.
 * @param mask Full raw INT_MASK value. This overwrites all BACKUP_0 mask bits;
 *             for each bit, 1 allows a pending state to generate a CPU
 *             interrupt, and 0 prevents a pending state from generating a CPU
 *             interrupt.
 * @note BACKUP_0 bit meanings: see
 *       ll_isp_resp_set_backup0_interrupt_enable().
 */
static inline void ll_isp_resp_set_backup0_interrupt_mask(isp_regs_t *ispx,
                                                          uint32_t mask)
{
    ispx->resp.backup0.int_mask = mask;
}

/**
 * @brief Read the first raw RESP breakpoint/debug information word.
 * @param ispx ISP register block pointer.
 * @return Packed BP_INFO value as latched by hardware.
 * @note BP_INFO bit0 reports DMSC input back pressure.
 * @note BP_INFO bit1 reports AE input back pressure.
 * @note BP_INFO bit2 reports GPL_WDMA input back pressure.
 */
static inline uint32_t ll_isp_resp_read_breakpoint_info(const isp_regs_t *ispx)
{
    return ispx->resp.bp_info;
}

/**
 * @brief Get one RESP output-position horizontal count.
 * @param ispx ISP register block pointer.
 * @param index Position entry index: 0 for IPC, 1 for DMSC Y, 2 for DMSC C.
 * @return HCNT field value, 0 through 0xFFFF.
 */
static inline uint32_t ll_isp_resp_get_position_hcount(const isp_regs_t *ispx,
                                                       uint8_t index)
{
    return im_field_read_32(ispx->resp.position_info[index],
                            ISP_RESP_POS_HCNT_MASK,
                            ISP_RESP_POS_HCNT_SHIFT);
}

/**
 * @brief Get one RESP output-position vertical count.
 * @param ispx ISP register block pointer.
 * @param index Position entry index: 0 for IPC, 1 for DMSC Y, 2 for DMSC C.
 * @return VCNT field value, 0 through 0xFFFF.
 */
static inline uint32_t ll_isp_resp_get_position_vcount(const isp_regs_t *ispx,
                                                       uint8_t index)
{
    return im_field_read_32(ispx->resp.position_info[index],
                            ISP_RESP_POS_VCNT_MASK,
                            ISP_RESP_POS_VCNT_SHIFT);
}

#ifdef __cplusplus
}
#endif

#endif /* LL_ISP_RESP_H */
