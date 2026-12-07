/**
 * @file ll_jpegd.h
 * @brief Inline low-level helpers for the G32S10 JPEG decoder register block.
 */
#ifndef LL_JPEGD_H
#define LL_JPEGD_H

#include "jpegd_regs.h"
#include "im_mmio.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==========================================================================
 * TRIG register (0x000)
 * ========================================================================== */

/**
 * @brief Read software-reset completion status.
 * @return RESET_END bit value: 0 means reset is not complete, 1 means the
 *         JPEGD software reset has completed. This is a read-only status bit.
 */
static inline uint32_t ll_jpegd_get_reset_end(void)
{
    return im_mmio_field_read_32((uintptr_t)&JPEGD->trig,
                                 JPEGD_RESET_END_MASK,
                                 JPEGD_RESET_END_SHIFT);
}

/**
 * @brief Include sequence-level registers in the next software sequence reset.
 *
 * SW_SEQ_RST_REGS value 1 means SW_SEQ_RESET also resets jpeg_slv sequence
 * registers, such as frame size and NMCU.
 */
static inline void ll_jpegd_enable_sw_seq_rst_regs(void)
{
    JPEGD->trig |= JPEGD_SW_SEQ_RST_REGS_MASK;
}

/**
 * @brief Keep sequence-level registers out of the next software sequence reset.
 *
 * SW_SEQ_RST_REGS value 0 means SW_SEQ_RESET does not reset the sequence-level
 * jpeg_slv registers.
 */
static inline void ll_jpegd_disable_sw_seq_rst_regs(void)
{
    JPEGD->trig &= ~JPEGD_SW_SEQ_RST_REGS_MASK;
}

/**
 * @brief Set software reset pulse width.
 * @param reset_cycle SW_RESET_CYCLE field value, encoded as reset active
 *                    cycles minus one. This is a 4-bit field; hardware default
 *                    is 10. If caller leaves this field untouched after reset,
 *                    hardware uses the default value 10.
 */
static inline void ll_jpegd_set_sw_reset_cycle(uint32_t reset_cycle)
{
    im_mmio_field_write_32((uintptr_t)&JPEGD->trig,
                           JPEGD_SW_RESET_CYCLE_MASK,
                           JPEGD_SW_RESET_CYCLE_SHIFT,
                           reset_cycle);
}

/**
 * @brief Trigger software FSM reset.
 *
 * SW_FSM_RESET value 1 requests JPEGD FSM recovery. If caller leaves this
 * field untouched after reset, hardware keeps the default value 0 and no FSM
 * reset is triggered.
 */
static inline void ll_jpegd_enable_fsm_reset(void)
{
    JPEGD->trig |= JPEGD_SW_FSM_RESET_MASK;
}

/**
 * @brief Trigger software sequence reset.
 *
 * SW_SEQ_RESET value 1 resets JPEGD sequence-level and frame-level state. If
 * caller leaves this field untouched after reset, hardware keeps the default
 * value 0 and no sequence reset is triggered.
 */
static inline void ll_jpegd_enable_seq_reset(void)
{
    JPEGD->trig |= JPEGD_SW_SEQ_RESET_MASK;
}

/**
 * @brief Trigger software frame reset.
 *
 * SW_FRM_RESET value 1 resets JPEGD frame-level state. If caller leaves this
 * field untouched after reset, hardware keeps the default value 0 and no frame
 * reset is triggered.
 */
static inline void ll_jpegd_enable_frm_reset(void)
{
    JPEGD->trig |= JPEGD_SW_FRM_RESET_MASK;
}

/**
 * @brief Trigger one JPEG decode frame.
 *
 * START value 1 starts one decode frame. It is a per-frame trigger bit; caller
 * should write it for each frame start. If caller leaves this field untouched
 * after reset, hardware keeps the default value 0 and no frame is started.
 */
static inline void ll_jpegd_start(void)
{
    JPEGD->trig |= JPEGD_START_MASK;
}

/* ==========================================================================
 * CTRL register (0x004)
 * ========================================================================== */

/**
 * @brief Enable AXI cross-4KB-boundary handling by clearing CROSS_4K_DIS to 0.
 *
 * CROSS_4K_DIS value 0 enables cross-4KB-boundary handling; value 1 disables
 * it. Default 0.
 */
static inline void ll_jpegd_enable_cross_4k_boundary(void)
{
    JPEGD->ctrl &= ~JPEGD_CROSS_4K_DIS_MASK;
}

/**
 * @brief Enable hardware timeout detection by setting TIME_OUT_EN to 1.
 *
 * TIME_OUT_EN value 1 enables hardware timeout checking. If caller leaves this
 * field untouched after reset, hardware uses the default value 0 and timeout
 * checking stays disabled.
 */
static inline void ll_jpegd_enable_timeout(void)
{
    JPEGD->ctrl |= JPEGD_TIME_OUT_EN_MASK;
}

/**
 * @brief Disable hardware timeout detection by clearing TIME_OUT_EN to 0.
 *
 * If caller leaves TIME_OUT_EN untouched after reset, hardware already uses
 * this default disabled behavior.
 */
static inline void ll_jpegd_disable_timeout(void)
{
    JPEGD->ctrl &= ~JPEGD_TIME_OUT_EN_MASK;
}

/**
 * @brief Set the quantization table index used for the V component.
 * @param qt_v QT_V field value. Default 1.
 */
static inline void ll_jpegd_set_qt_v(uint32_t qt_v)
{
    im_mmio_field_write_32((uintptr_t)&JPEGD->ctrl,
                           JPEGD_QT_V_MASK,
                           JPEGD_QT_V_SHIFT,
                           qt_v);
}

/**
 * @brief Set the Huffman AC table index used for the V component.
 * @param ha_v HA_V field value. Default 1.
 */
static inline void ll_jpegd_set_ha_v(uint32_t ha_v)
{
    im_mmio_field_write_32((uintptr_t)&JPEGD->ctrl,
                           JPEGD_HA_V_MASK,
                           JPEGD_HA_V_SHIFT,
                           ha_v);
}

/**
 * @brief Set the Huffman DC table index used for the V component.
 * @param hd_v HD_V field value. Default 1.
 */
static inline void ll_jpegd_set_hd_v(uint32_t hd_v)
{
    im_mmio_field_write_32((uintptr_t)&JPEGD->ctrl,
                           JPEGD_HD_V_MASK,
                           JPEGD_HD_V_SHIFT,
                           hd_v);
}

/**
 * @brief Set the quantization table index used for the U component.
 * @param qt_u QT_U field value. Default 1.
 */
static inline void ll_jpegd_set_qt_u(uint32_t qt_u)
{
    im_mmio_field_write_32((uintptr_t)&JPEGD->ctrl,
                           JPEGD_QT_U_MASK,
                           JPEGD_QT_U_SHIFT,
                           qt_u);
}

/**
 * @brief Set the Huffman AC table index used for the U component.
 * @param ha_u HA_U field value. Default 1.
 */
static inline void ll_jpegd_set_ha_u(uint32_t ha_u)
{
    im_mmio_field_write_32((uintptr_t)&JPEGD->ctrl,
                           JPEGD_HA_U_MASK,
                           JPEGD_HA_U_SHIFT,
                           ha_u);
}

/**
 * @brief Set the Huffman DC table index used for the U component.
 * @param hd_u HD_U field value. Default 1.
 */
static inline void ll_jpegd_set_hd_u(uint32_t hd_u)
{
    im_mmio_field_write_32((uintptr_t)&JPEGD->ctrl,
                           JPEGD_HD_U_MASK,
                           JPEGD_HD_U_SHIFT,
                           hd_u);
}

/**
 * @brief Set the quantization table index used for the Y component.
 * @param qt_y QT_Y field value. Default 0.
 */
static inline void ll_jpegd_set_qt_y(uint32_t qt_y)
{
    im_mmio_field_write_32((uintptr_t)&JPEGD->ctrl,
                           JPEGD_QT_Y_MASK,
                           JPEGD_QT_Y_SHIFT,
                           qt_y);
}

/**
 * @brief Set the Huffman AC table index used for the Y component.
 * @param ha_y HA_Y field value. Default 0.
 */
static inline void ll_jpegd_set_ha_y(uint32_t ha_y)
{
    im_mmio_field_write_32((uintptr_t)&JPEGD->ctrl,
                           JPEGD_HA_Y_MASK,
                           JPEGD_HA_Y_SHIFT,
                           ha_y);
}

/**
 * @brief Set the Huffman DC table index used for the Y component.
 * @param hd_y HD_Y field value. Default 0.
 */
static inline void ll_jpegd_set_hd_y(uint32_t hd_y)
{
    im_mmio_field_write_32((uintptr_t)&JPEGD->ctrl,
                           JPEGD_HD_Y_MASK,
                           JPEGD_HD_Y_SHIFT,
                           hd_y);
}

/* ==========================================================================
 * NMCU register (0x008)
 * ========================================================================== */

/**
 * @brief Set frame MCU count.
 * @param mcu_number Actual MCU count. Hardware stores this value minus one.
 *                   Caller must pass a value greater than zero. Calculate it
 *                   from the same aligned frame size programmed into
 *                   FRM_INFO:
 *                   mcu_number = (width_aligned / block_w) *
 *                                (height_aligned / block_h).
 *                   The block size depends on output format: NV12/YUV420 uses
 *                   16x16, YUYV/YUV422 uses 16x8, and Y-only uses 8x8.
 */
static inline void ll_jpegd_set_mcu_number(uint32_t mcu_number)
{
    im_mmio_field_write_32((uintptr_t)&JPEGD->nmcu,
                           JPEGD_FRM_MCU_NUMBER_MASK,
                           JPEGD_FRM_MCU_NUMBER_SHIFT,
                           mcu_number - 1U);
}

/**
 * @brief Read configured frame MCU count.
 * @return Actual MCU count, decoded from the stored minus-one value.
 */
static inline uint32_t ll_jpegd_get_mcu_number(void)
{
    return im_mmio_field_read_32((uintptr_t)&JPEGD->nmcu,
                                 JPEGD_FRM_MCU_NUMBER_MASK,
                                 JPEGD_FRM_MCU_NUMBER_SHIFT) + 1U;
}

/* ==========================================================================
 * FRM_INFO register (0x00C)
 * ========================================================================== */

/**
 * @brief Set aligned decode frame height.
 * @param height_aligned Frame height in pixels after JPEGD format alignment.
 *                       Align the source height up to the output-format block
 *                       height: 16 for NV12/YUV420, 8 for YUYV/YUV422 and
 *                       Y-only. Use this same aligned height when calculating
 *                       NMCU.
 */
static inline void ll_jpegd_set_frame_height(uint32_t height_aligned)
{
    im_mmio_field_write_32((uintptr_t)&JPEGD->frm_info,
                           JPEGD_FRM_HEIGHT_MASK,
                           JPEGD_FRM_HEIGHT_SHIFT,
                           height_aligned);
}

/**
 * @brief Set aligned decode frame width.
 * @param width_aligned Frame width in pixels after JPEGD format alignment.
 *                      Align the source width up to the output-format block
 *                      width: 16 for NV12/YUV420 and YUYV/YUV422, 8 for
 *                      Y-only. Use this same aligned width when calculating
 *                      NMCU.
 */
static inline void ll_jpegd_set_frame_width(uint32_t width_aligned)
{
    im_mmio_field_write_32((uintptr_t)&JPEGD->frm_info,
                           JPEGD_FRM_WIDTH_MASK,
                           JPEGD_FRM_WIDTH_SHIFT,
                           width_aligned);
}

/**
 * @brief Set aligned decode frame width and height.
 * @param width_aligned Frame width in pixels after JPEGD format alignment.
 * @param height_aligned Frame height in pixels after JPEGD format alignment.
 *
 * The aligned width/height must match the values used to calculate the NMCU
 * register. See ll_jpegd_set_mcu_number() for the format-specific formula.
 */
static inline void ll_jpegd_set_frame_info(uint32_t width_aligned,
                                           uint32_t height_aligned)
{
    ll_jpegd_set_frame_width(width_aligned);
    ll_jpegd_set_frame_height(height_aligned);
}

/* ==========================================================================
 * LINE_STRD register (0x010)
 * ========================================================================== */

/**
 * @brief Set output line stride.
 * @param line_stride Output line stride in bytes, format-specific and aligned.
 */
static inline void ll_jpegd_set_line_stride(uint32_t line_stride)
{
    im_mmio_field_write_32((uintptr_t)&JPEGD->line_strd,
                           JPEGD_LINE_STRD_MASK,
                           JPEGD_LINE_STRD_SHIFT,
                           line_stride);
}

/* ==========================================================================
 * Address and size registers (0x014-0x028)
 * ========================================================================== */

/**
 * @brief Set output Y/RAWY plane start address.
 * @param y_addr Output Y/RAWY plane address. Caller should provide a 16-byte
 *               aligned address.
 */
static inline void ll_jpegd_set_dst_y_addr(uint32_t y_addr)
{
    JPEGD->rawy_addr = y_addr;
}

/**
 * @brief Set output UV/RAWC plane start address for NV12/YUV420 output.
 * @param uv_addr Output UV/RAWC plane address. Caller should provide a 16-byte
 *                aligned address.
 *                This register is unused for YUYV/YUV422 and Y-only output.
 */
static inline void ll_jpegd_set_dst_uv_addr(uint32_t uv_addr)
{
    JPEGD->rawc_addr = uv_addr;
}

/**
 * @brief Set input entropy bitstream base address.
 * @param bs_addr Input bitstream address. The hardware expects the address of
 *                the entropy stream bytes passed to JPEGD; this address has no
 *                hardware alignment requirement.
 */
static inline void ll_jpegd_set_src_addr(uint32_t bs_addr)
{
    JPEGD->bs_addr = bs_addr;
}

/**
 * @brief Set hardware timeout threshold.
 * @param timeout TIMEOUT_THRD register value compared by hardware when
 *                TIME_OUT_EN is 1. If caller leaves this register untouched
 *                after reset, hardware uses the default value 0. The SPEC
 *                recommends 0x0105dad3 for 1080p as an empirical value
 *                calculated from 3432183 * 5.
 */
static inline void ll_jpegd_set_timeout_thrd(uint32_t timeout)
{
    JPEGD->timeout_thrd = timeout;
}

/**
 * @brief Set output pixel format.
 * @param pixel_format FORMAT_SEL field value: 0 selects NV12/YUV420, 1 selects
 *                     YUYV/YUV422, and 2 selects Y-only.
 */
static inline void ll_jpegd_set_output_format(uint32_t pixel_format)
{
    im_mmio_field_write_32((uintptr_t)&JPEGD->format_ctrl,
                           JPEGD_FORMAT_SEL_MASK,
                           JPEGD_FORMAT_SEL_SHIFT,
                           pixel_format);
}

/**
 * @brief Set decoded aligned output byte total.
 * @param code_pixel_number Output byte total after JPEGD format alignment.
 */
static inline void ll_jpegd_set_code_pixel_number(uint32_t code_pixel_number)
{
    JPEGD->code_pix_total = code_pixel_number;
}

/* ==========================================================================
 * MARKERS register (0x02C)
 * ========================================================================== */

/**
 * @brief Set restart-marker MCU interval.
 * @param mcu_number Actual restart interval in MCU units. Hardware stores this
 *                   value minus one. When restart markers are enabled, caller
 *                   must pass the interval from the input stream.
 */
static inline void ll_jpegd_set_restart_marker_mcu_number(uint32_t mcu_number)
{
    im_mmio_field_write_32((uintptr_t)&JPEGD->markers,
                           JPEGD_MARKERS_NUMBER_MASK,
                           JPEGD_MARKERS_NUMBER_SHIFT,
                           mcu_number - 1);
}

/**
 * @brief Enable restart-marker decoding by setting MARKERS_ENABLE to 1.
 *
 * MARKERS_ENABLE value 1 means the input stream contains restart markers and
 * the marker interval field must also be configured. If caller leaves this
 * field untouched after reset, hardware uses the default value 0 and restart
 * marker decoding stays disabled.
 */
static inline void ll_jpegd_enable_restart_markers(void)
{
    JPEGD->markers |= JPEGD_MARKERS_ENABLE_MASK;
}

/**
 * @brief Disable restart-marker decoding by clearing MARKERS_ENABLE to 0.
 *
 * MARKERS_ENABLE value 0 means restart-marker decoding is disabled. If caller
 * leaves this field untouched after reset, hardware already uses this default
 * disabled behavior.
 */
static inline void ll_jpegd_disable_restart_markers(void)
{
    JPEGD->markers &= ~JPEGD_MARKERS_ENABLE_MASK;
}

/* ==========================================================================
 * POST_RDY_KEY and VERSION registers (0x030-0x038)
 * ========================================================================== */

/**
 * @brief Program post-ready debug key 0.
 *
 * POST_READY_KEY0 default is 0. Writing 0x01234567 with key1's paired value
 * enables the hardware debug/test post-ready behavior defined by the spec.
 */
static inline void ll_jpegd_enable_post_ready_key0(void)
{
    JPEGD->post_ready_key0 = JPEGD_POST_READY_KEY0_VALUE;
}

/**
 * @brief Program post-ready debug key 1.
 *
 * POST_READY_KEY1 default is 0. Writing 0x76543210 with key0's paired value
 * enables the hardware debug/test post-ready behavior defined by the spec.
 */
static inline void ll_jpegd_enable_post_ready_key1(void)
{
    JPEGD->post_ready_key1 = JPEGD_POST_READY_KEY1_VALUE;
}

/** @brief Program both post-ready debug keys with the required magic values. */
static inline void ll_jpegd_enable_post_ready_keys(void)
{
    ll_jpegd_enable_post_ready_key0();
    ll_jpegd_enable_post_ready_key1();
}

/**
 * @brief Read RTL version number.
 * @return Raw VERSION_NUM register value.
 */
static inline uint32_t ll_jpegd_get_version_num(void)
{
    return JPEGD->version_num;
}

/* ==========================================================================
 * Interrupt registers (0x03C-0x044)
 * ========================================================================== */

/**
 * @brief Enable timeout interrupt/status by setting bit 1 to 1.
 *
 * Bit value 1 enables timeout reporting when hardware timeout detection is
 * active.
 */
static inline void ll_jpegd_enable_timeout_intr(void)
{
    JPEGD->intr_enable |= JPEGD_TIMEOUT_INTR_MASK;
}

/** @brief Disable timeout interrupt. */
static inline void ll_jpegd_disable_timeout_intr(void)
{
    JPEGD->intr_enable &= ~JPEGD_TIMEOUT_INTR_MASK;
}

/**
 * @brief Enable frame-end interrupt/status by setting bit 0 to 1.
 *
 * Bit value 1 enables JPEG frame-end reporting. Spec default is enabled.
 */
static inline void ll_jpegd_enable_frame_end_intr(void)
{
    JPEGD->intr_enable |= JPEGD_FRAME_END_INTR_MASK;
}

/** @brief Disable frame-end interrupt. */
static inline void ll_jpegd_disable_frame_end_intr(void)
{
    JPEGD->intr_enable &= ~JPEGD_FRAME_END_INTR_MASK;
}

/**
 * @brief Enable one interrupt bit.
 * @param shift Interrupt bit index. Supported bits are 0 for frame end and
 *              1 for timeout.
 */
static inline void ll_jpegd_enable_intr(uint32_t shift)
{
    JPEGD->intr_enable |= ((uint32_t)1U << shift);
}

/**
 * @brief Disable one interrupt bit.
 * @param shift Interrupt bit index. Supported bits are 0 for frame end and
 *              1 for timeout.
 */
static inline void ll_jpegd_disable_intr(uint32_t shift)
{
    JPEGD->intr_enable &= ~((uint32_t)1U << shift);
}

/** @brief Enable all implemented JPEGD interrupt bits. */
static inline void ll_jpegd_enable_all_intr(void)
{
    JPEGD->intr_enable = JPEGD_INTR_ALL_MASK;
}

/** @brief Disable all implemented JPEGD interrupt bits. */
static inline void ll_jpegd_disable_all_intr(void)
{
    JPEGD->intr_enable = 0U;
}

/**
 * @brief Read raw interrupt status.
 * @return Raw INTR_STAT bits. Bit 0 is frame end; bit 1 is timeout.
 */
static inline uint32_t ll_jpegd_get_intr_status(void)
{
    return JPEGD->intr_stat;
}

/**
 * @brief Read timeout interrupt status.
 * @return TIMEOUT status bit value: 0 not reported, 1 timeout reported.
 */
static inline uint32_t ll_jpegd_get_timeout_info(void)
{
    return im_mmio_field_read_32((uintptr_t)&JPEGD->intr_stat,
                                 JPEGD_TIMEOUT_INTR_MASK,
                                 JPEGD_TIMEOUT_INTR_SHIFT);
}

/**
 * @brief Read frame-end interrupt status.
 * @return FRAME_END status bit value: 0 not reported, 1 frame end reported.
 */
static inline uint32_t ll_jpegd_get_frame_end_info(void)
{
    return im_mmio_field_read_32((uintptr_t)&JPEGD->intr_stat,
                                 JPEGD_FRAME_END_INTR_MASK,
                                 JPEGD_FRAME_END_INTR_SHIFT);
}

/** @brief Clear timeout interrupt status by writing 1 to its clear bit. */
static inline void ll_jpegd_clear_timeout_intr(void)
{
    JPEGD->intr_clr = JPEGD_TIMEOUT_INTR_MASK;
}

/** @brief Clear frame-end interrupt status by writing 1 to its clear bit. */
static inline void ll_jpegd_clear_frame_end_intr(void)
{
    JPEGD->intr_clr = JPEGD_FRAME_END_INTR_MASK;
}

/**
 * @brief Clear one interrupt status bit by writing 1.
 * @param shift Interrupt bit index. Supported bits are 0 for frame end and
 *              1 for timeout.
 */
static inline void ll_jpegd_clear_intr(uint32_t shift)
{
    JPEGD->intr_clr = ((uint32_t)1U << shift);
}

/**
 * @brief Clear selected interrupt status bits by writing 1s.
 * @param status Interrupt status bit mask to clear. Supported bits are 0 and 1.
 */
static inline void ll_jpegd_clear_intr_status(uint32_t status)
{
    JPEGD->intr_clr = status;
}

/** @brief Clear all implemented interrupt status bits by writing 1s. */
static inline void ll_jpegd_clear_all_intr(void)
{
    JPEGD->intr_clr = JPEGD_INTR_ALL_MASK;
}

/* ==========================================================================
 * Status registers (0x100-0x104)
 * ========================================================================== */

/**
 * @brief Read raw global status.
 * @return Raw GLB_STAT value. Bit 31 is frame-end level status, bits 23:0 are
 *         decoded RAW output length in bytes.
 */
static inline uint32_t ll_jpegd_get_glb_stat(void)
{
    return JPEGD->glb_stat;
}

/**
 * @brief Read frame-end level status.
 * @return FRM_END bit value: non-zero when the current frame has finished and
 *         RAW_LEN is stable.
 */
static inline uint32_t ll_jpegd_get_frame_end(void)
{
    return im_mmio_field_read_32((uintptr_t)&JPEGD->glb_stat,
                                 JPEGD_FRM_END_MASK,
                                 JPEGD_FRM_END_SHIFT);
}

/**
 * @brief Read decoded RAW byte length after frame end.
 * @return RAW_LEN field value in bytes.
 */
static inline uint32_t ll_jpegd_get_raw_len(void)
{
    return im_mmio_field_read_32((uintptr_t)&JPEGD->glb_stat,
                                 JPEGD_RAW_LEN_MASK,
                                 JPEGD_RAW_LEN_SHIFT);
}

/** @brief Backward-compatible alias for reading decoded RAW byte length. */
static inline uint32_t ll_jpegd_get_output_size(void)
{
    return ll_jpegd_get_raw_len();
}

/**
 * @brief Read raw global FSM status.
 * @return Raw GLB_FSM debug state value. Field idle values follow the SPEC:
 *         SLV_FSM1 uses 7 as idle; SLV_FSM0, RESET_FSM, and CTRL_FSM use 0
 *         as idle.
 */
static inline uint32_t ll_jpegd_get_glb_fsm(void)
{
    return JPEGD->glb_fsm;
}

/**
 * @brief Read reset-FSM-done status bit.
 * @return RESET_FSM_DONE bit value: 1 means reset FSM has finished.
 */
static inline uint32_t ll_jpegd_get_reset_fsm_done(void)
{
    return im_mmio_field_read_32((uintptr_t)&JPEGD->glb_fsm,
                                 JPEGD_RESET_FSM_DONE_MASK,
                                 JPEGD_RESET_FSM_DONE_SHIFT);
}

/**
 * @brief Read SLV FSM1 status.
 * @return SLV_FSM1 debug field value. Per SPEC, value 7 means idle.
 */
static inline uint32_t ll_jpegd_get_slv_fsm1(void)
{
    return im_mmio_field_read_32((uintptr_t)&JPEGD->glb_fsm,
                                 JPEGD_SLV_FSM1_MASK,
                                 JPEGD_SLV_FSM1_SHIFT);
}

/**
 * @brief Read SLV FSM0 status.
 * @return SLV_FSM0 debug field value. Per SPEC, value 0 means idle.
 */
static inline uint32_t ll_jpegd_get_slv_fsm0(void)
{
    return im_mmio_field_read_32((uintptr_t)&JPEGD->glb_fsm,
                                 JPEGD_SLV_FSM0_MASK,
                                 JPEGD_SLV_FSM0_SHIFT);
}

/**
 * @brief Read reset FSM status.
 * @return RESET_FSM debug field value. Per SPEC, value 0 means idle.
 */
static inline uint32_t ll_jpegd_get_reset_fsm(void)
{
    return im_mmio_field_read_32((uintptr_t)&JPEGD->glb_fsm,
                                 JPEGD_RESET_FSM_MASK,
                                 JPEGD_RESET_FSM_SHIFT);
}

/**
 * @brief Read global control FSM status.
 * @return CTRL_FSM debug field value. Per SPEC, value 0 means idle.
 */
static inline uint32_t ll_jpegd_get_ctrl_fsm(void)
{
    return im_mmio_field_read_32((uintptr_t)&JPEGD->glb_fsm,
                                 JPEGD_CTRL_FSM_MASK,
                                 JPEGD_CTRL_FSM_SHIFT);
}

/* ==========================================================================
 * Quantization and Huffman table registers (0x300-0xB3C)
 * ========================================================================== */

/**
 * @brief Program Y-component quantization table words.
 * @param qt_y Y quantization table word array.
 * @param word_count Must be exactly 16. QT_TAB_Y occupies register offsets
 *                   0x0300 to 0x033C, i.e. 16 writable 32-bit words. Other
 *                   values are invalid for the JPEGD hardware table payload.
 */
static inline void ll_jpegd_set_qt_y_table(const uint32_t *qt_y, uint32_t word_count)
{
    for (uint32_t i = 0U; i < word_count; i++) {
        JPEGD->qt_tab_y[i] = qt_y[i];
    }
}

/**
 * @brief Program U-component quantization table words.
 * @param qt_u U quantization table word array.
 * @param word_count Must be exactly 16. QT_TAB_U occupies register offsets
 *                   0x0340 to 0x037C, i.e. 16 writable 32-bit words. Other
 *                   values are invalid for the JPEGD hardware table payload.
 */
static inline void ll_jpegd_set_qt_u_table(const uint32_t *qt_u, uint32_t word_count)
{
    for (uint32_t i = 0U; i < word_count; i++) {
        JPEGD->qt_tab_u[i] = qt_u[i];
    }
}

/**
 * @brief Program V-component quantization table words.
 * @param qt_v V quantization table word array.
 * @param word_count Must be exactly 16. QT_TAB_V occupies register offsets
 *                   0x0380 to 0x03BC, i.e. 16 writable 32-bit words. Other
 *                   values are invalid for the JPEGD hardware table payload.
 */
static inline void ll_jpegd_set_qt_v_table(const uint32_t *qt_v, uint32_t word_count)
{
    for (uint32_t i = 0U; i < word_count; i++) {
        JPEGD->qt_tab_v[i] = qt_v[i];
    }
}

/**
 * @brief Program Huffman minimum table words.
 * @param huffmin Huffman minimum table word array.
 * @param word_count Must be exactly 16. HUFFMIN occupies register offsets
 *                   0x0400 to 0x043C, i.e. 16 writable 32-bit words. Other
 *                   values are invalid for the JPEGD hardware table payload.
 */
static inline void ll_jpegd_set_huffmin_table(const uint32_t *huffmin, uint32_t word_count)
{
    for (uint32_t i = 0U; i < word_count; i++) {
        JPEGD->huffmin[i] = huffmin[i];
    }
}

/**
 * @brief Program Huffman base table words.
 * @param huffbase Huffman base table word array.
 * @param word_count Must be exactly 64. HUFFBASE occupies register offsets
 *                   0x0500 to 0x05FC, i.e. 64 writable 32-bit words. Other
 *                   values are invalid for the JPEGD hardware table payload.
 */
static inline void ll_jpegd_set_huffbase_table(const uint32_t *huffbase, uint32_t word_count)
{
    for (uint32_t i = 0U; i < word_count; i++) {
        JPEGD->huffbase[i] = huffbase[i];
    }
}

/**
 * @brief Program Huffman symbol table words.
 * @param huffsymb Huffman symbol table word array.
 * @param word_count Must be exactly 336. HUFFSYMB occupies register offsets
 *                   0x0600 to 0x0B3C, i.e. 336 writable 32-bit words. Other
 *                   values are invalid for the JPEGD hardware table payload.
 */
static inline void ll_jpegd_set_huffsymb_table(const uint32_t *huffsymb, uint32_t word_count)
{
    for (uint32_t i = 0U; i < word_count; i++) {
        JPEGD->huffsymb[i] = huffsymb[i];
    }
}

#ifdef __cplusplus
}
#endif

#endif /* LL_JPEGD_H */
