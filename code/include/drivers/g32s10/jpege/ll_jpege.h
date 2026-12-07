/**
 * @file ll_jpege.h
 * @brief Inline low-level helpers for the G32S10 JPEGE register block.
 */
#ifndef LL_JPEGE_H
#define LL_JPEGE_H

#include "jpege_regs.h"
#include "im_mmio.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==========================================================================
 * TRIG register (0x00)
 * ========================================================================== */

/**
 * @brief Set frame-end hold cycles before entering the reset FSM.
 * @param frm_end_cycles Frame-end hold cycle count, 16-bit field.
 */
static inline void ll_jpege_set_trig_frm_end_cycles(uint32_t frm_end_cycles)
{
    im_mmio_field_write_32((uintptr_t)&JPEGE->trig,
                           JPEGE_FRM_END_CYCLES_MASK,
                           JPEGE_FRM_END_CYCLES_SHIFT,
                           frm_end_cycles);
}

/** @brief Include jpeg_slv sequence registers in the next SW sequence reset. */
static inline void ll_jpege_enable_trig_sw_seq_rst_regs(void)
{
    JPEGE->trig |= JPEGE_SW_SEQ_RST_REGS_MASK;
}

/** @brief Keep jpeg_slv sequence registers out of the next SW sequence reset. */
static inline void ll_jpege_disable_trig_sw_seq_rst_regs(void)
{
    JPEGE->trig &= ~JPEGE_SW_SEQ_RST_REGS_MASK;
}

/**
 * @brief Set software reset pulse width.
 * @param reset_cycle Reset cycle value encoded as cycles minus one, 4-bit
 *                    field.
 */
static inline void ll_jpege_set_trig_sw_reset_cycle(uint32_t reset_cycle)
{
    im_mmio_field_write_32((uintptr_t)&JPEGE->trig,
                           JPEGE_SW_RESET_CYCLE_MASK,
                           JPEGE_SW_RESET_CYCLE_SHIFT,
                           reset_cycle);
}

/**
 * @brief Apply shadowed register updates to the current frame; used for frame 0.
 *
 * SHADOW_CUR_EN is a one-shot trigger bit that hardware clears to 0 after the
 * current-frame shadow update takes effect.
 */
static inline void ll_jpege_enable_shadow_cur(void)
{
    JPEGE->trig |= JPEGE_SHADOW_CUR_EN_MASK;
}

/**
 * @brief Apply shadowed register updates at the next frame end.
 *
 * SHADOW_NEXT_END_EN is a one-shot trigger bit that hardware clears to 0 after
 * the frame-end shadow update takes effect.
 */
static inline void ll_jpege_enable_shadow_next_end(void)
{
    JPEGE->trig |= JPEGE_SHADOW_NEXT_END_EN_MASK;
}

/**
 * @brief Apply shadowed register updates at the next frame start.
 *
 * SHADOW_NEXT_START_EN is a one-shot trigger bit that hardware clears to 0
 * after the frame-start shadow update takes effect.
 */
static inline void ll_jpege_enable_shadow_next_start(void)
{
    JPEGE->trig |= JPEGE_SHADOW_NEXT_START_EN_MASK;
}

/** @brief Enable shadow register update handling before setting a SHADOW_*_EN bit. */
static inline void ll_jpege_set_shadow_flag(void)
{
    JPEGE->trig |= JPEGE_SHADOW_FLAG_MASK;
}

/** @brief Trigger software FSM reset when the JPEG FSM must be recovered. */
static inline void ll_jpege_enable_fsm_reset(void)
{
    JPEGE->trig |= JPEGE_SW_FSM_RESET_MASK;
}

/** @brief Trigger software sequence reset. */
static inline void ll_jpege_enable_seq_reset(void)
{
    JPEGE->trig |= JPEGE_SW_SEQ_RESET_MASK;
}

/** @brief Trigger software frame reset; use after frame end when AUTO_RESET is disabled. */
static inline void ll_jpege_enable_frm_reset(void)
{
    JPEGE->trig |= JPEGE_SW_FRM_RESET_MASK;
}

/** @brief Trigger one frame; only for manual, scaler-disabled, or Bayer mode. */
static inline void ll_jpege_start(void)
{
    JPEGE->trig |= JPEGE_START_MASK;
}

/* ==========================================================================
 * CTRL register (0x04)
 * ========================================================================== */

/** @brief Select automatic ISP/scaler frame-start mode by setting AUTO_MODE to 1. */
static inline void ll_jpege_set_auto_mode(void)
{
    JPEGE->ctrl |= JPEGE_AUTO_MODE_MASK;
}

/** @brief Select software START trigger mode by clearing AUTO_MODE to 0. */
static inline void ll_jpege_set_trig_mode(void)
{
    JPEGE->ctrl &= ~JPEGE_AUTO_MODE_MASK;
}

/** @brief Enable automatic frame-level reset by setting AUTO_RESET to 1. */
static inline void ll_jpege_enable_auto_reset(void)
{
    JPEGE->ctrl |= JPEGE_AUTO_RESET_MASK;
}

/** @brief Disable automatic frame-level reset by clearing AUTO_RESET to 0. */
static inline void ll_jpege_disable_auto_reset(void)
{
    JPEGE->ctrl &= ~JPEGE_AUTO_RESET_MASK;
}

/**
 * @brief Set quantization table source mode.
 * @param table_mode TABLE_MODE field value: 0 selects software table mode
 *                   where QK_TAB_SEL chooses one of the programmed software
 *                   quantization table groups; 1 selects hardware-QP mode
 *                   where hardware computes the quantization table from QP.
 */
static inline void ll_jpege_set_table_mode(uint32_t table_mode)
{
    im_mmio_field_write_32((uintptr_t)&JPEGE->ctrl,
                           JPEGE_TABLE_MODE_MASK,
                           JPEGE_TABLE_MODE_SHIFT,
                           table_mode);
}

/**
 * @brief Set hardware quantization parameter.
 * @param qp QP field value used only when TABLE_MODE is 1. Valid range is
 *           0 to 98. The caller must validate the range.
 */
static inline void ll_jpege_set_qp(uint32_t qp)
{
    im_mmio_field_write_32((uintptr_t)&JPEGE->ctrl,
                           JPEGE_QP_MASK,
                           JPEGE_QP_SHIFT,
                           qp);
}

/**
 * @brief Set software quantization table group selector.
 * @param qk_table QK_TAB_SEL field value used only when TABLE_MODE is 0:
 *                 0 selects the high-compression table group, 1 selects the
 *                 medium-compression table group, and 2 selects the
 *                 low-compression table group.
 */
static inline void ll_jpege_set_qk_table(uint32_t qk_table)
{
    im_mmio_field_write_32((uintptr_t)&JPEGE->ctrl,
                           JPEGE_QK_TAB_SEL_MASK,
                           JPEGE_QK_TAB_SEL_SHIFT,
                           qk_table);
}

/** @brief Enable frame timeout detection by setting TIME_OUT_EN to 1. */
static inline void ll_jpege_set_enable_time_out(void)
{
    JPEGE->ctrl |= JPEGE_TIME_OUT_EN_MASK;
}

/** @brief Disable frame timeout detection by clearing TIME_OUT_EN to 0. */
static inline void ll_jpege_set_disable_time_out(void)
{
    JPEGE->ctrl &= ~JPEGE_TIME_OUT_EN_MASK;
}

/**
 * @brief Set frame timeout threshold.
 * @param threshold TIMEOUT_THRD register value compared by hardware when
 *                  TIME_OUT_EN is 1.
 */
static inline void ll_jpege_set_timeout_threshold(uint32_t threshold)
{
    im_mmio_write_32((uintptr_t)&JPEGE->timeout_thrd, threshold);
}

/**
 * @brief Set AXI write burst length selector.
 * @param awlen AWLEN selector field value: 0 writes AXI awlen=3 for burst
 *              length 4, 1 writes awlen=7 for burst length 8, 2 writes
 *              awlen=15 for burst length 16, and 3 writes awlen=31 for
 *              burst length 32.
 */
static inline void ll_jpege_set_awlen(uint32_t awlen)
{
    im_mmio_field_write_32((uintptr_t)&JPEGE->ctrl,
                           JPEGE_AWLEN_MASK,
                           JPEGE_AWLEN_SHIFT,
                           awlen);
}

/**
 * @brief Set same-frame counter logic selector.
 * SAME_FRM_SEL field value: 0 selects the newer frame count logic where START 
 * increments and overflow clears the count; 1 selects the older logic where
 * sequence reset clears, START increments, and a different-frame interrupt adds 2. 
 * Default 0.
 */
static inline void ll_jpege_set_new_frm_sel(void)
{
    JPEGE->ctrl &= ~JPEGE_SAME_FRM_SEL_MASK;
}

/** @brief Enable scaler-linked ISP input mode by setting ISP_EN to 1. */
static inline void ll_jpege_enable_isp(void)
{
    JPEGE->ctrl |= JPEGE_ISP_EN_MASK;
}

/** @brief Disable scaler linkage by clearing ISP_EN to 0 for direct PSRAM input. */
static inline void ll_jpege_disable_isp(void)
{
    JPEGE->ctrl &= ~JPEGE_ISP_EN_MASK;
}

/** @brief Enable AXI cross-4K boundary handling by clearing CROSS_4K_DIS to 0. */
static inline void ll_jpege_set_cross_4k_enable(void)
{
    JPEGE->ctrl &= ~JPEGE_CROSS_4K_DIS_MASK;
}

/**
 * @brief Set the quantization table index used for the Y component.
 * @param qt_y QT_Y field value. Default 0.
 */
static inline void ll_jpege_set_ctrl_qt_y(uint32_t qt_y)
{
    im_mmio_field_write_32((uintptr_t)&JPEGE->ctrl,
                           JPEGE_QT_Y_MASK,
                           JPEGE_QT_Y_SHIFT,
                           qt_y);
}

/**
 * @brief Set the quantization table index used for the U component.
 * @param qt_u QT_U field value. Default 1.
 */
static inline void ll_jpege_set_ctrl_qt_u(uint32_t qt_u)
{
    im_mmio_field_write_32((uintptr_t)&JPEGE->ctrl,
                           JPEGE_QT_U_MASK,
                           JPEGE_QT_U_SHIFT,
                           qt_u);
}

/**
 * @brief Set the quantization table index used for the V component.
 * @param qt_v QT_V field value. Default 1.
 */
static inline void ll_jpege_set_ctrl_qt_v(uint32_t qt_v)
{
    im_mmio_field_write_32((uintptr_t)&JPEGE->ctrl,
                           JPEGE_QT_V_MASK,
                           JPEGE_QT_V_SHIFT,
                           qt_v);
}

/**
 * @brief Set the quantization table indexes used for Y/U/V components.
 * @param qt_y QT_Y field value, default 0.
 * @param qt_u QT_U field value, default 1.
 * @param qt_v QT_V field value, default 1.
 */
static inline void ll_jpege_set_ctrl_qt(uint32_t qt_y, uint32_t qt_u, uint32_t qt_v)
{
    ll_jpege_set_ctrl_qt_y(qt_y);
    ll_jpege_set_ctrl_qt_u(qt_u);
    ll_jpege_set_ctrl_qt_v(qt_v);
}

/* ==========================================================================
 * MCU_NUMBER register (0x08)
 * ========================================================================== */

/**
 * @brief Set frame MCU count.
 * @param mcu_number Actual MCU count; hardware stores this value minus one.
 *                   Caller must pass a value greater than zero.
 */
static inline void ll_jpege_set_mcu_number(uint32_t mcu_number)
{
    JPEGE->nmcu = mcu_number - 1;
}

/**
 * @brief Read configured MCU count.
 * @return Actual MCU count, decoded from the stored minus-one value.
 */
static inline uint32_t ll_jpege_get_mcu_number(void)
{
    return JPEGE->nmcu + 1;
}

/* ==========================================================================
 * FRM_INFO register (0x0C)
 * ========================================================================== */

/**
 * @brief Set source frame width.
 * @param width Original source frame width in pixels. Caller must satisfy the
 *              hardware range and 4-pixel alignment constraints.
 */
static inline void ll_jpege_set_frame_width(uint32_t width)
{
    im_mmio_field_write_32((uintptr_t)&JPEGE->frm_info,
                           JPEGE_FRM_WIDTH_MASK,
                           JPEGE_FRM_WIDTH_SHIFT,
                           width);
}

/**
 * @brief Set source frame height.
 * @param height Original source frame height in pixels. Caller must satisfy the
 *               hardware range and 4-pixel alignment constraints.
 */
static inline void ll_jpege_set_frame_height(uint32_t height)
{
    im_mmio_field_write_32((uintptr_t)&JPEGE->frm_info,
                           JPEGE_FRM_HEIGHT_MASK,
                           JPEGE_FRM_HEIGHT_SHIFT,
                           height);
}

/**
 * @brief Set source frame width and height.
 * @param width Original source frame width in pixels.
 * @param height Original source frame height in pixels.
 */
static inline void ll_jpege_set_frame_info(uint32_t width, uint32_t height)
{
    ll_jpege_set_frame_width(width);
    ll_jpege_set_frame_height(height);
}

/* ==========================================================================
 * LINE_STRD register (0x10)
 * ========================================================================== */

/**
 * @brief Set source frame line stride.
 * @param line_stride Source line stride in bytes, 16-bit field. Caller must
 *                    pass the format-specific aligned stride.
 */
static inline void ll_jpege_set_line_stride(uint32_t line_stride)
{
    im_mmio_field_write_32((uintptr_t)&JPEGE->line_strd,
                           JPEGE_LINE_STRD_MASK,
                           JPEGE_LINE_STRD_SHIFT,
                           line_stride);
}

/* ==========================================================================
 * RAWY_ADDR register (0x14)
 * ========================================================================== */

/**
 * @brief Set source Y/RAWY plane start address.
 * @param y_addr Source Y/RAWY plane address. Caller must provide a 256-byte
 *               aligned address.
 */
static inline void ll_jpege_set_src_y_addr(uint32_t y_addr)
{
    JPEGE->rawy_addr = y_addr;
}

/* ==========================================================================
 * RAWC_ADDR register (0x18)
 * ========================================================================== */

/**
 * @brief Set source UV plane start address for NV12/YUV420 input.
 * @param uv_addr Source UV plane address. Caller must provide a 256-byte
 *                aligned address. This register is unused for Y-only,
 *                YUV422 and Bayer input.
 */
static inline void ll_jpege_set_src_uv_addr(uint32_t uv_addr)
{
    JPEGE->rawc_addr = uv_addr;
}

/* ==========================================================================
 * FORMAT_CTRL register (0x1C)
 * ========================================================================== */

/**
 * @brief Set input picture format.
 * @param pixel_format FORMAT_SEL field value: 0 selects NV12/YUV420, 1 selects
 *                     YUYV/YUV422, 2 selects Y-only, and 3 selects Bayer.
 */
static inline void ll_jpege_set_pix_format(uint32_t pixel_format)
{
    im_mmio_field_write_32((uintptr_t)&JPEGE->format_ctrl,
                           JPEGE_FORMAT_SEL_MASK,
                           JPEGE_FORMAT_SEL_SHIFT,
                           pixel_format);
}

/**
 * @brief Set Bayer input pattern.
 * @param bayer_format BAYER_FORMAT field value used only when FORMAT_SEL is 3:
 *                     0 selects RGGB, 1 selects BGGR, 2 selects GBRG, and
 *                     3 selects GRBG.
 */
static inline void ll_jpege_set_bayer_format(uint32_t bayer_format)
{
    im_mmio_field_write_32((uintptr_t)&JPEGE->format_ctrl,
                           JPEGE_BAYER_FORMAT_MASK,
                           JPEGE_BAYER_FORMAT_SHIFT,
                           bayer_format);
}

/**
 * @brief Set input picture format and Bayer pattern.
 * @param pixel_format FORMAT_SEL field value: 0 NV12/YUV420, 1 YUYV/YUV422,
 *                     2 Y-only, 3 Bayer.
 * @param bayer_format BAYER_FORMAT field value. Ignored unless pixel_format is
 *                     3 for Bayer input.
 */
static inline void ll_jpege_set_format(uint32_t pixel_format, uint32_t bayer_format)
{
    ll_jpege_set_pix_format(pixel_format);
    ll_jpege_set_bayer_format(bayer_format);
}

/**
 * @brief Set AXI read outstanding capability.
 * @param ar_outstanding Actual AXI read outstanding capability in range 1 to
 *                       16. Hardware stores this value minus one in
 *                       AR_OUTSTANDING.
 */
static inline void ll_jpege_set_ar_outstanding(uint32_t ar_outstanding)
{
    im_mmio_field_write_32((uintptr_t)&JPEGE->format_ctrl,
                           JPEGE_AR_OUTSTANDING_MASK,
                           JPEGE_AR_OUTSTANDING_SHIFT,
                           ar_outstanding);
}

/* ==========================================================================
 * WRAP register (0x20)
 * ========================================================================== */

/**
 * @brief Set OCM wrap pixel block count.
 * @param wrap JPEG_WRAP field value: number of available 8-line pixel spaces
 *             in OCM for ISP/JPEG. NV12/YUV420 requires at least 4, YUYV/YUV422
 *             and Y-only require at least 2, and Bayer input does not use this
 *             register.
 */
static inline void ll_jpege_set_wrap(uint32_t wrap)
{
    im_mmio_field_write_32((uintptr_t)&JPEGE->wrap,
                           JPEGE_WRAP_MASK,
                           JPEGE_WRAP_SHIFT,
                           wrap);
}

/* ==========================================================================
 * MARKERS register (0x24)
 * ========================================================================== */

/** @brief Enable JPEG restart marker insertion. */
static inline void ll_jpege_enable_restart_markers(void)
{
    JPEGE->marker |= JPEGE_MARKERS_ENABLE_MASK;
}

/** @brief Disable JPEG restart marker insertion. */
static inline void ll_jpege_disable_restart_markers(void)
{
    JPEGE->marker &= ~JPEGE_MARKERS_ENABLE_MASK;
}

/**
 * @brief Set restart marker MCU interval.
 * @param markers_number Actual MCU interval; hardware stores this value minus
 *                       one. When restart markers are enabled, caller must pass
 *                       1 to MCU count minus 1.
 */
static inline void ll_jpege_set_restart_markers_number(uint32_t markers_number)
{
    im_mmio_field_write_32((uintptr_t)&JPEGE->marker,
                           JPEGE_MARKERS_NUMBER_MASK,
                           JPEGE_MARKERS_NUMBER_SHIFT,
                           markers_number - 1);
}

/* ==========================================================================
 * CODE_PIX_TOTAL register (0x028)
 * ========================================================================== */

/**
 * @brief Set encoded pixel total.
 * @param code_pixel_number Pixel total after JPEG MCU alignment.
 */
static inline void ll_jpege_set_code_pixel_number(uint32_t code_pixel_number)
{
    JPEGE->code_pix_total = code_pixel_number;
}

/* ==========================================================================
 * BS_ADDR register (0x034)
 * ========================================================================== */

/**
 * @brief Set bitstream output start address.
 * @param dst_addr Bitstream output address. Caller must provide a 256-byte
 *                 aligned address.
 */
static inline void ll_jpege_set_dst_addr(uint32_t dst_addr)
{
    JPEGE->bs_addr = dst_addr;
}

/* ==========================================================================
 * GLB_STAT register (0x100)
 * ========================================================================== */

/**
 * @brief Read encoded bitstream size.
 * @return Encoded bitstream length in bytes from GLB_STAT.BS_LEN.
 */
static inline uint32_t ll_jpege_get_output_size(void)
{
    return im_mmio_field_read_32((uintptr_t)&JPEGE->glb_stat,
                                 JPEGE_BS_LEN_MASK,
                                 JPEGE_BS_LEN_SHIFT);
}

/**
 * @brief Read frame-end level status.
 * @return Non-zero when the current frame has finished and BS_LEN is stable.
 */
static inline uint32_t ll_jpege_get_frame_end(void)
{
    return im_mmio_field_read_32((uintptr_t)&JPEGE->glb_stat,
                                 JPEGE_FRM_END_MASK,
                                 JPEGE_FRM_END_SHIFT);
}

/**
 * @brief Read QP used by the current frame.
 * @return Current-frame QP when hardware table mode is used.
 */
static inline uint32_t ll_jpege_get_qp_in_cur_frame(void)
{
    return im_mmio_field_read_32((uintptr_t)&JPEGE->glb_stat,
                                 JPEGE_QP_IN_CUR_FRAME_MASK,
                                 JPEGE_QP_IN_CUR_FRAME_SHIFT);
}

/* ==========================================================================
 * GLB_FSM register (0x104)
 * ========================================================================== */

/**
 * @brief Read global FSM state register.
 * @return Raw GLB_FSM debug state value.
 */
static inline uint32_t ll_jpege_get_glb_fsm(void)
{
    return JPEGE->glb_fsm;
}

/**
 * @brief Read reset FSM done status.
 * @return Reset FSM done bit value.
 */
static inline uint32_t ll_jpege_get_reset_fsm_done(void)
{
    return im_mmio_field_read_32((uintptr_t)&JPEGE->glb_fsm,
                                 JPEGE_RESET_FSM_DONE_MASK,
                                 JPEGE_RESET_FSM_DONE_SHIFT);
}

/* ==========================================================================
 * GLB_FE_FRM_CNT register (0x108)
 * ========================================================================== */

/**
 * @brief Read the JPEG frame number currently being processed.
 * @return Current JPEG frame number, cleared by sequence reset.
 */
static inline uint32_t ll_jpege_get_frm_cnt(void)
{
    return im_mmio_field_read_32((uintptr_t)&JPEGE->glb_fe_frm_cnt,
                                 JPEGE_FE_FRM_CNT_MASK,
                                 JPEGE_FE_FRM_CNT_SHIFT);
}

/**
 * @brief Read the ISP frame number currently being processed.
 * @return Current ISP frame number, cleared by sequence reset.
 */
static inline uint32_t ll_jpege_get_isp_frm_cnt(void)
{
    return im_mmio_field_read_32((uintptr_t)&JPEGE->glb_fe_frm_cnt,
                                 JPEGE_ISP_FE_FRM_CNT_MASK,
                                 JPEGE_ISP_FE_FRM_CNT_SHIFT);
}

/* ==========================================================================
 * INTR_ENABLE register (0x10C)
 * ========================================================================== */

/** @brief Enable frame-end interrupt. */
static inline void ll_jpege_enable_frame_end_intr(void)
{
    JPEGE->intr_enable |= JPEGE_FRAME_END_MASK;
}

/** @brief Disable frame-end interrupt. */
static inline void ll_jpege_disable_frame_end_intr(void)
{
    JPEGE->intr_enable &= ~JPEGE_FRAME_END_MASK;
}

/** @brief Enable PSRAM overlap abnormal interrupt. */
static inline void ll_jpege_enable_overflow_intr(void)
{
    JPEGE->intr_enable |= JPEGE_OVERFLOW_MASK;
}

/** @brief Disable PSRAM overlap abnormal interrupt. */
static inline void ll_jpege_disable_overflow_intr(void)
{
    JPEGE->intr_enable &= ~JPEGE_OVERFLOW_MASK;
}

/** @brief Enable frame-start abnormal interrupt. */
static inline void ll_jpege_enable_frame_start_abnormal_intr(void)
{
    JPEGE->intr_enable |= JPEGE_FRAME_START_ABNORMAL_MASK;
}

/** @brief Disable frame-start abnormal interrupt. */
static inline void ll_jpege_disable_frame_start_abnormal_intr(void)
{
    JPEGE->intr_enable &= ~JPEGE_FRAME_START_ABNORMAL_MASK;
}

/** @brief Enable timeout interrupt. */
static inline void ll_jpege_enable_timeout_intr(void)
{
    JPEGE->intr_enable |= JPEGE_TIMEOUT_INTERRUPT_MASK;
}

/** @brief Disable timeout interrupt. */
static inline void ll_jpege_disable_timeout_intr(void)
{
    JPEGE->intr_enable &= ~JPEGE_TIMEOUT_INTERRUPT_MASK;
}

/**
 * @brief Enable one interrupt bit.
 * @param shift Interrupt bit index. Supported bits are 0 to 3.
 */
static inline void ll_jpege_enable_intr(uint32_t shift)
{
    JPEGE->intr_enable |= ((uint32_t)1U << shift);
}

/**
 * @brief Disable one interrupt bit.
 * @param shift Interrupt bit index. Supported bits are 0 to 3.
 */
static inline void ll_jpege_disable_intr(uint32_t shift)
{
    JPEGE->intr_enable &= ~((uint32_t)1U << shift);
}

/** @brief Enable all supported interrupt bits. */
static inline void ll_jpege_enable_all_intr(void)
{
    JPEGE->intr_enable = JPEGE_ALL_INTR_MASK;
}

/** @brief Disable all interrupt bits. */
static inline void ll_jpege_disable_all_intr(void)
{
    JPEGE->intr_enable = 0U;
}

/* ==========================================================================
 * INTR_STAT register (0x110)
 * ========================================================================== */

/**
 * @brief Read masked interrupt status bits.
 * @param mask Interrupt status mask. Supported bits are 0 to 3.
 * @return Masked interrupt status value.
 */
static inline uint32_t ll_jpege_get_intr_status(uint32_t mask)
{
    return JPEGE->intr_stat & mask;
}

/**
 * @brief Read frame-end interrupt status.
 * @return Frame-end interrupt status bit value.
 */
static inline uint32_t ll_jpege_get_frame_end_info(void)
{
    return im_mmio_field_read_32((uintptr_t)&JPEGE->intr_stat,
                                 JPEGE_FRAME_END_MASK,
                                 JPEGE_FRAME_END_SHIFT);
}

/**
 * @brief Read PSRAM overlap abnormal interrupt status.
 * @return Status bit for the abnormal condition where ISP PSRAM writes cover
 *         the JPEG read region.
 */
static inline uint32_t ll_jpege_get_overflow_info(void)
{
    return im_mmio_field_read_32((uintptr_t)&JPEGE->intr_stat,
                                 JPEGE_OVERFLOW_MASK,
                                 JPEGE_OVERFLOW_SHIFT);
}

/**
 * @brief Read frame-start abnormal interrupt status.
 * @return Frame-start abnormal interrupt status bit value.
 */
static inline uint32_t ll_jpege_get_frame_start_abnormal_info(void)
{
    return im_mmio_field_read_32((uintptr_t)&JPEGE->intr_stat,
                                 JPEGE_FRAME_START_ABNORMAL_MASK,
                                 JPEGE_FRAME_START_ABNORMAL_SHIFT);
}

/**
 * @brief Read timeout interrupt status.
 * @return Timeout interrupt status bit value.
 */
static inline uint32_t ll_jpege_get_timeout_info(void)
{
    return im_mmio_field_read_32((uintptr_t)&JPEGE->intr_stat,
                                 JPEGE_TIMEOUT_INTERRUPT_MASK,
                                 JPEGE_TIMEOUT_INTERRUPT_SHIFT);
}

/* ==========================================================================
 * INTR_CLR register (0x114)
 * ========================================================================== */

/**
 * @brief Clear masked interrupt status bits by writing 1.
 * @param status Interrupt status bits to clear. Supported bits are 0 to 3.
 */
static inline void ll_jpege_clear_intr_status(uint32_t status)
{
    JPEGE->intr_clr = status;
}

/** @brief Clear frame-end interrupt by writing 1 to its clear bit. */
static inline void ll_jpege_clear_frame_end_intr(void)
{
    JPEGE->intr_clr = JPEGE_FRAME_END_MASK;
}

/** @brief Clear PSRAM overlap abnormal interrupt by writing 1 to its clear bit. */
static inline void ll_jpege_clear_overflow_intr(void)
{
    JPEGE->intr_clr = JPEGE_OVERFLOW_MASK;
}

/** @brief Clear frame-start abnormal interrupt by writing 1 to its clear bit. */
static inline void ll_jpege_clear_frame_start_abnormal_intr(void)
{
    JPEGE->intr_clr = JPEGE_FRAME_START_ABNORMAL_MASK;
}

/** @brief Clear timeout interrupt by writing 1 to its clear bit. */
static inline void ll_jpege_clear_timeout_intr(void)
{
    JPEGE->intr_clr = JPEGE_TIMEOUT_INTERRUPT_MASK;
}

/**
 * @brief Clear one interrupt bit by writing 1.
 * @param shift Interrupt bit index. Supported bits are 0 to 3.
 */
static inline void ll_jpege_clear_intr(uint32_t shift)
{
    JPEGE->intr_clr = ((uint32_t)1U << shift);
}

/** @brief Clear all supported interrupt bits by writing 1. */
static inline void ll_jpege_clear_all_intr(void)
{
    JPEGE->intr_clr = JPEGE_ALL_INTR_MASK;
}

/**
 * @brief Program hardware-QP base quantization table words.
 * @param table Base table word array.
 * @param word_count Number of words to write. JPEG_QT_BASE_TAB occupies
 *                   register offsets 0x0300 to 0x037C, i.e. 32 writable
 *                   32-bit words. The LL helper does not validate or clamp
 *                   word_count; callers must keep it <= 32 to avoid writing
 *                   outside the hardware-QP base table window.
 */
static inline void ll_jpege_set_quant_base_table(const uint32_t *table,
                                                 uint32_t word_count)
{
    uint32_t i;

    for (i = 0U; i < word_count; i++) {
        im_mmio_write_32((uintptr_t)&JPEGE->qt_base_tab[i], table[i]);
    }
}

/**
 * @brief Program software quantization table words.
 * @param table Software table word array.
 * @param word_count Number of words to write. JPEG_QT_TAB occupies register
 *                   offsets 0x0400 to 0x09FC, i.e. 384 writable 32-bit words.
 *                   The LL helper does not validate or clamp word_count;
 *                   callers must keep it <= 384 to avoid writing outside the
 *                   software quantization table window.
 */
static inline void ll_jpege_set_quant_table(const uint32_t *table,
                                            uint32_t word_count)
{
    uint32_t i;

    for (i = 0U; i < word_count; i++) {
        im_mmio_write_32((uintptr_t)&JPEGE->qt_tab[i], table[i]);
    }
}

#ifdef __cplusplus
}
#endif

#endif /* LL_JPEGE_H */
