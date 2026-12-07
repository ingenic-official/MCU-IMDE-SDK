/**
 * @file ll_isp_top.h
 * @brief Inline low-level helpers for the G32S10 TOP block.
 * @note LL APIs do not validate parameters. The caller must pass a valid
 *       isp_regs_t instance and values within the ranges documented in each
 *       parameter description. All functions may be called from interrupt
 *       context.
 */
#ifndef LL_ISP_TOP_H
#define LL_ISP_TOP_H

#include "isp_regs.h"
#include "im_field.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Read the TOP hardware version register.
 * @param ispx ISP register block pointer.
 * @return TOP version register value.
 */
static inline uint32_t ll_isp_top_read_version(const isp_regs_t *ispx)
{
    return ispx->top.version;
}

/**
 * @brief Select whether TOP writes target shadow or active registers.
 * @param ispx ISP register block pointer.
 * @param select SHD_SEL value: 0 for active registers, 1 for shadow registers.
 */
static inline void ll_isp_top_set_shadow_select(isp_regs_t *ispx, uint8_t select)
{
    ispx->top.con = im_field_write_32(ispx->top.con,
                                      ISP_TOP_SHD_SEL_MASK,
                                      ISP_TOP_SHD_SEL_SHIFT,
                                      select);
}

/**
 * @brief Get TOP shadow write target selection.
 * @param ispx ISP register block pointer.
 * @return SHD_SEL value: 0 for active registers, 1 for shadow registers.
 */
static inline uint32_t ll_isp_top_get_shadow_select(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->top.con, ISP_TOP_SHD_SEL_MASK, ISP_TOP_SHD_SEL_SHIFT);
}

/**
 * @brief Trigger a TOP function-register reset.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_top_trigger_reset(isp_regs_t *ispx)
{
    ispx->top.rst |= ISP_TOP_FUN_RST_MASK;
}

/**
 * @brief Check whether a TOP function-register reset request is latched.
 * @param ispx ISP register block pointer.
 * @return true when RST.FUN_RST is set, otherwise false.
 */
static inline bool ll_isp_top_is_reset_requested(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->top.rst, ISP_TOP_FUN_RST_MASK, ISP_TOP_FUN_RST_SHIFT) != 0U;
}

/**
 * @brief Bypass the DMSC module in the TOP pipeline.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_top_enable_dmsc_bypass(isp_regs_t *ispx)
{
    ispx->top.bypass |= ISP_TOP_DMSC_BYPASS_MASK;
}

/**
 * @brief Route the TOP pipeline through the DMSC module.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_top_disable_dmsc_bypass(isp_regs_t *ispx)
{
    ispx->top.bypass &= ~ISP_TOP_DMSC_BYPASS_MASK;
}

/**
 * @brief Check whether the DMSC stage is bypassed.
 * @param ispx ISP register block pointer.
 * @return true when BYPASS.ISP_DMSC_BYPASS is set, otherwise false.
 */
static inline bool ll_isp_top_is_dmsc_bypass_enabled(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->top.bypass,
                            ISP_TOP_DMSC_BYPASS_MASK,
                            ISP_TOP_DMSC_BYPASS_SHIFT) != 0U;
}

/**
 * @brief Enable raw-domain color-bar test-pattern replacement.
 * @param ispx ISP register block pointer.
 * @note Hardware uses 0 to replace normal raw data with color bar.
 */
static inline void ll_isp_top_enable_raw_test_pattern(isp_regs_t *ispx)
{
    ispx->top.bypass1 &= ~ISP_TOP_TPRAW_BYPASS_MASK;
}

/**
 * @brief Disable raw-domain color-bar test-pattern replacement.
 * @param ispx ISP register block pointer.
 * @note Hardware uses 1 to bypass color bar and keep normal raw data.
 */
static inline void ll_isp_top_disable_raw_test_pattern(isp_regs_t *ispx)
{
    ispx->top.bypass1 |= ISP_TOP_TPRAW_BYPASS_MASK;
}

/**
 * @brief Check whether raw-domain color-bar test-pattern replacement is enabled.
 * @param ispx ISP register block pointer.
 * @return true when normal raw data is replaced with color bar, otherwise false.
 */
static inline bool ll_isp_top_is_raw_test_pattern_enabled(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->top.bypass1,
                            ISP_TOP_TPRAW_BYPASS_MASK,
                            ISP_TOP_TPRAW_BYPASS_SHIFT) == 0U;
}

/**
 * @brief Enable RGB-domain color-bar test-pattern replacement.
 * @param ispx ISP register block pointer.
 * @note Hardware uses 0 to replace normal RGB data with color bar.
 */
static inline void ll_isp_top_enable_rgb_test_pattern(isp_regs_t *ispx)
{
    ispx->top.bypass1 &= ~ISP_TOP_TPRGB_BYPASS_MASK;
}

/**
 * @brief Disable RGB-domain color-bar test-pattern replacement.
 * @param ispx ISP register block pointer.
 * @note Hardware uses 1 to bypass color bar and keep normal RGB data.
 */
static inline void ll_isp_top_disable_rgb_test_pattern(isp_regs_t *ispx)
{
    ispx->top.bypass1 |= ISP_TOP_TPRGB_BYPASS_MASK;
}

/**
 * @brief Check whether RGB-domain color-bar test-pattern replacement is enabled.
 * @param ispx ISP register block pointer.
 * @return true when normal RGB data is replaced with color bar, otherwise false.
 */
static inline bool ll_isp_top_is_rgb_test_pattern_enabled(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->top.bypass1,
                            ISP_TOP_TPRGB_BYPASS_MASK,
                            ISP_TOP_TPRGB_BYPASS_SHIFT) == 0U;
}

/**
 * @brief Enable YUV-domain color-bar test-pattern replacement.
 * @param ispx ISP register block pointer.
 * @note Hardware uses 0 to replace normal YUV data with color bar.
 */
static inline void ll_isp_top_enable_yuv_test_pattern(isp_regs_t *ispx)
{
    ispx->top.bypass1 &= ~ISP_TOP_TPYUV_BYPASS_MASK;
}

/**
 * @brief Disable YUV-domain color-bar test-pattern replacement.
 * @param ispx ISP register block pointer.
 * @note Hardware uses 1 to bypass color bar and keep normal YUV data.
 */
static inline void ll_isp_top_disable_yuv_test_pattern(isp_regs_t *ispx)
{
    ispx->top.bypass1 |= ISP_TOP_TPYUV_BYPASS_MASK;
}

/**
 * @brief Check whether YUV-domain color-bar test-pattern replacement is enabled.
 * @param ispx ISP register block pointer.
 * @return true when normal YUV data is replaced with color bar, otherwise false.
 */
static inline bool ll_isp_top_is_yuv_test_pattern_enabled(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->top.bypass1,
                            ISP_TOP_TPYUV_BYPASS_MASK,
                            ISP_TOP_TPYUV_BYPASS_SHIFT) == 0U;
}

/**
 * @brief Select DMSC shadow-register writes with shadow disabled.
 * @param ispx ISP register block pointer.
 * @note Hardware uses 0 to write the shadow register with shadow disabled.
 */
static inline void ll_isp_top_select_dmsc_shadow_register_write(isp_regs_t *ispx)
{
    ispx->top.reg_con &= ~ISP_TOP_DMSC_WRITE_SEL_MASK;
}

/**
 * @brief Select DMSC pre-shadow-register writes with shadow enabled.
 * @param ispx ISP register block pointer.
 * @note Hardware uses 1 to write the pre-shadow register with shadow enabled.
 */
static inline void ll_isp_top_select_dmsc_pre_shadow_register_write(isp_regs_t *ispx)
{
    ispx->top.reg_con |= ISP_TOP_DMSC_WRITE_SEL_MASK;
}

/**
 * @brief Get the DMSC shadow write-selection bit.
 * @param ispx ISP register block pointer.
 * @return 0 for shadow-register writes with shadow disabled, 1 for
 *         pre-shadow-register writes with shadow enabled.
 */
static inline uint32_t ll_isp_top_get_dmsc_shadow_write_select(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->top.reg_con,
                            ISP_TOP_DMSC_WRITE_SEL_MASK,
                            ISP_TOP_DMSC_WRITE_SEL_SHIFT);
}

/**
 * @brief Enable AE statistics collection from TOP.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_top_enable_ae_statistics(isp_regs_t *ispx)
{
    ispx->top.static_en |= ISP_TOP_AE_STATIC_EN_MASK;
}

/**
 * @brief Disable AE statistics collection from TOP.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_top_disable_ae_statistics(isp_regs_t *ispx)
{
    ispx->top.static_en &= ~ISP_TOP_AE_STATIC_EN_MASK;
}

/**
 * @brief Check whether AE statistics collection is enabled.
 * @param ispx ISP register block pointer.
 * @return true when STATIC_EN.ISP_AE_STATIC_EN is set, otherwise false.
 */
static inline bool ll_isp_top_is_ae_statistics_enabled(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->top.static_en,
                            ISP_TOP_AE_STATIC_EN_MASK,
                            ISP_TOP_AE_STATIC_EN_SHIFT) != 0U;
}

/**
 * @brief Enable AE histogram collection from TOP.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_top_enable_histogram(isp_regs_t *ispx)
{
    ispx->top.static_en |= ISP_TOP_AE_HIST_EN_MASK;
}

/**
 * @brief Disable AE histogram collection from TOP.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_top_disable_histogram(isp_regs_t *ispx)
{
    ispx->top.static_en &= ~ISP_TOP_AE_HIST_EN_MASK;
}

/**
 * @brief Check whether AE histogram collection is enabled.
 * @param ispx ISP register block pointer.
 * @return true when STATIC_EN.ISP_AE_HIST_EN is set, otherwise false.
 */
static inline bool ll_isp_top_is_histogram_enabled(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->top.static_en,
                            ISP_TOP_AE_HIST_EN_MASK,
                            ISP_TOP_AE_HIST_EN_SHIFT) != 0U;
}

/**
 * @brief Request AE statistics collection to stop.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_top_stop_ae_statistics(isp_regs_t *ispx)
{
    ispx->top.static_stop |= ISP_TOP_AE_STATIC_STOP_MASK;
}

/**
 * @brief Request AE histogram collection to stop.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_top_stop_histogram(isp_regs_t *ispx)
{
    ispx->top.static_stop |= ISP_TOP_AE_HIST_STOP_MASK;
}

/**
 * @brief Check whether AE statistics stop is requested.
 * @param ispx ISP register block pointer.
 * @return true when STATIC_STOP.ISP_AE_STATIC_STOP is set, otherwise false.
 */
static inline bool ll_isp_top_is_ae_statistics_stop_requested(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->top.static_stop,
                            ISP_TOP_AE_STATIC_STOP_MASK,
                            ISP_TOP_AE_STATIC_STOP_SHIFT) != 0U;
}

/**
 * @brief Check whether AE histogram stop is requested.
 * @param ispx ISP register block pointer.
 * @return true when STATIC_STOP.ISP_AE_HIST_STOP is set, otherwise false.
 */
static inline bool ll_isp_top_is_histogram_stop_requested(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->top.static_stop,
                            ISP_TOP_AE_HIST_STOP_MASK,
                            ISP_TOP_AE_HIST_STOP_SHIFT) != 0U;
}

/**
 * @brief Trigger a reset of AE statistics and histogram counters.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_top_trigger_statistics_reset(isp_regs_t *ispx)
{
    ispx->top.static_rst |= ISP_TOP_AE_STATIC_RSTN_MASK;
}

/**
 * @brief Check whether AE statistics and histogram reset is requested.
 * @param ispx ISP register block pointer.
 * @return true when STATIC_RST.ISP_AE_STATIC_RSTN is set, otherwise false.
 */
static inline bool ll_isp_top_is_statistics_reset_requested(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->top.static_rst,
                            ISP_TOP_AE_STATIC_RSTN_MASK,
                            ISP_TOP_AE_STATIC_RSTN_SHIFT) != 0U;
}

/**
 * @brief Select the TOP tap point used by AE statistics.
 * @param ispx ISP register block pointer.
 * @param position ISP_AE_POS_SEL field value: 0 for IPC output (YUV sensor),
 *                 1 for DMSC output (RAW sensor), 2 through 7 reserved.
 */
static inline void ll_isp_top_set_statistics_position(isp_regs_t *ispx, uint8_t position)
{
    ispx->top.static_pos = im_field_write_32(ispx->top.static_pos,
                                             ISP_TOP_AE_POS_SEL_MASK,
                                             ISP_TOP_AE_POS_SEL_SHIFT,
                                             position);
}

/**
 * @brief Get the TOP tap point used by AE statistics.
 * @param ispx ISP register block pointer.
 * @return ISP_AE_POS_SEL field value: 0 for IPC output (YUV sensor),
 *         1 for DMSC output (RAW sensor), 2 through 7 reserved.
 */
static inline uint32_t ll_isp_top_get_statistics_position(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->top.static_pos,
                            ISP_TOP_AE_POS_SEL_MASK,
                            ISP_TOP_AE_POS_SEL_SHIFT);
}

/**
 * @brief Program the TOP input frame width.
 * @param ispx ISP register block pointer.
 * @param width WIDTH field value, 0 through 0xFFFF.
 */
static inline void ll_isp_top_set_frame_width(isp_regs_t *ispx, uint32_t width)
{
    ispx->top.frm_size = im_field_write_32(ispx->top.frm_size,
                                           ISP_TOP_WIDTH_MASK,
                                           ISP_TOP_WIDTH_SHIFT,
                                           width);
}

/**
 * @brief Program the TOP input frame height.
 * @param ispx ISP register block pointer.
 * @param height HEIGHT field value, 0 through 0xFFFF.
 */
static inline void ll_isp_top_set_frame_height(isp_regs_t *ispx, uint32_t height)
{
    ispx->top.frm_size = im_field_write_32(ispx->top.frm_size,
                                           ISP_TOP_HEIGHT_MASK,
                                           ISP_TOP_HEIGHT_SHIFT,
                                           height);
}

/**
 * @brief Get the TOP input frame width.
 * @param ispx ISP register block pointer.
 * @return WIDTH field value.
 */
static inline uint32_t ll_isp_top_get_frame_width(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->top.frm_size, ISP_TOP_WIDTH_MASK, ISP_TOP_WIDTH_SHIFT);
}

/**
 * @brief Get the TOP input frame height.
 * @param ispx ISP register block pointer.
 * @return HEIGHT field value.
 */
static inline uint32_t ll_isp_top_get_frame_height(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->top.frm_size, ISP_TOP_HEIGHT_MASK, ISP_TOP_HEIGHT_SHIFT);
}

/**
 * @brief Program TOP input data type.
 * @param ispx ISP register block pointer.
 * @param data_type DATA_TYPE value: 0 for RAW8, 1 for RAW10, 2 for RAW12,
 *        3 for YUV.
 */
static inline void ll_isp_top_set_input_data_type(isp_regs_t *ispx, uint8_t data_type)
{
    ispx->top.bayer_type = im_field_write_32(ispx->top.bayer_type,
                                             ISP_TOP_DATA_TYPE_MASK,
                                             ISP_TOP_DATA_TYPE_SHIFT,
                                             data_type);
}

/**
 * @brief Program TOP Bayer pattern selection.
 * @param ispx ISP register block pointer.
 * @param bayer_type BAYER_TYPE field value, 0 through 3. Common raw Bayer
 *        order values are 0 for RGGB, 1 for BGGR, 2 for GRBG, and 3 for GBRG.
 */
static inline void ll_isp_top_set_bayer_type(isp_regs_t *ispx, uint32_t bayer_type)
{
    ispx->top.bayer_type = im_field_write_32(ispx->top.bayer_type,
                                             ISP_TOP_BAYER_TYPE_MASK,
                                             ISP_TOP_BAYER_TYPE_SHIFT,
                                             bayer_type);
}

/**
 * @brief Get the TOP input data type.
 * @param ispx ISP register block pointer.
 * @return DATA_TYPE value: 0 for RAW8, 1 for RAW10, 2 for RAW12, 3 for YUV.
 */
static inline uint32_t ll_isp_top_get_input_data_type(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->top.bayer_type,
                            ISP_TOP_DATA_TYPE_MASK,
                            ISP_TOP_DATA_TYPE_SHIFT);
}

/**
 * @brief Get the TOP Bayer pattern selection.
 * @param ispx ISP register block pointer.
 * @return BAYER_TYPE field value, 0 through 3. Common raw Bayer order values
 *         are 0 for RGGB, 1 for BGGR, 2 for GRBG, and 3 for GBRG.
 */
static inline uint32_t ll_isp_top_get_bayer_type(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->top.bayer_type,
                            ISP_TOP_BAYER_TYPE_MASK,
                            ISP_TOP_BAYER_TYPE_SHIFT);
}

/**
 * @brief Program IPC output line spacing.
 * @param ispx ISP register block pointer.
 * @param ipc_line_space ISP_IPC_LINE_SPACE field value, 0 through 0xFFFF.
 */
static inline void ll_isp_top_set_ipc_line_space(isp_regs_t *ispx, uint32_t ipc_line_space)
{
    ispx->top.line_space_0 = im_field_write_32(ispx->top.line_space_0,
                                               ISP_TOP_IPC_LINE_SPACE_MASK,
                                               ISP_TOP_IPC_LINE_SPACE_SHIFT,
                                               ipc_line_space);
}

/**
 * @brief Program normal output line spacing.
 * @param ispx ISP register block pointer.
 * @param normal_line_space NML_LINE_SPACE field value, 0 through 0xFFFF.
 */
static inline void ll_isp_top_set_normal_line_space(isp_regs_t *ispx,
                                                    uint32_t normal_line_space)
{
    ispx->top.line_space_0 = im_field_write_32(ispx->top.line_space_0,
                                               ISP_TOP_NML_LINE_SPACE_MASK,
                                               ISP_TOP_NML_LINE_SPACE_SHIFT,
                                               normal_line_space);
}

/**
 * @brief Get the TOP IPC output line spacing.
 * @param ispx ISP register block pointer.
 * @return ISP_IPC_LINE_SPACE field value.
 */
static inline uint32_t ll_isp_top_get_ipc_line_space(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->top.line_space_0,
                            ISP_TOP_IPC_LINE_SPACE_MASK,
                            ISP_TOP_IPC_LINE_SPACE_SHIFT);
}

/**
 * @brief Get the TOP normal output line spacing.
 * @param ispx ISP register block pointer.
 * @return NML_LINE_SPACE field value.
 */
static inline uint32_t ll_isp_top_get_normal_line_space(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->top.line_space_0,
                            ISP_TOP_NML_LINE_SPACE_MASK,
                            ISP_TOP_NML_LINE_SPACE_SHIFT);
}

/**
 * @brief Enable pipeline stop on overflow events.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_top_enable_overflow_stop(isp_regs_t *ispx)
{
    ispx->top.overflow_stop_en |= ISP_TOP_OVERFLOW_STOP_EN_MASK;
}

/**
 * @brief Disable pipeline stop on overflow events.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_top_disable_overflow_stop(isp_regs_t *ispx)
{
    ispx->top.overflow_stop_en &= ~ISP_TOP_OVERFLOW_STOP_EN_MASK;
}

/**
 * @brief Check whether overflow-triggered stop is enabled.
 * @param ispx ISP register block pointer.
 * @return true when OVERFLOW_STOP_EN.overflow_stop_en is set, otherwise false.
 */
static inline bool ll_isp_top_is_overflow_stop_enabled(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->top.overflow_stop_en,
                            ISP_TOP_OVERFLOW_STOP_EN_MASK,
                            ISP_TOP_OVERFLOW_STOP_EN_SHIFT) != 0U;
}

/**
 * @brief Request the Tiziano pipeline to stop and enter reset handling.
 * @param ispx ISP register block pointer.
 * @note TIZIANO_STOP is used by hardware as the stop/reset request for the
 *       TOP-controlled Tiziano pipeline.
 */
static inline void ll_isp_top_stop(isp_regs_t *ispx)
{
    ispx->top.stop_con |= ISP_TOP_TIZIANO_STOP_MASK;
}

/**
 * @brief Check whether Tiziano pipeline stop/reset is requested.
 * @param ispx ISP register block pointer.
 * @return true when STOP_CON.TIZIANO_STOP is set, otherwise false.
 */
static inline bool ll_isp_top_is_stop_requested(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->top.stop_con,
                            ISP_TOP_TIZIANO_STOP_MASK,
                            ISP_TOP_TIZIANO_STOP_SHIFT) != 0U;
}

/**
 * @brief Read the Tiziano pipeline stop/reset state.
 * @param ispx ISP register block pointer.
 * @return ISP_TOP_STOP_STATE register value, including the hardware state for
 *         the Tiziano stop/reset sequence.
 * @note The TOP specification recommends reading STOP_STATE twice after a
 *       stop/reset request and using the second value as the stable state.
 */
static inline uint32_t ll_isp_top_read_stop_state(const isp_regs_t *ispx)
{
    return ispx->top.stop_state;
}

/**
 * @brief Trigger TOP shadow registers to take effect.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_top_trigger_shadow(isp_regs_t *ispx)
{
    ispx->top.shd_test_ctrl |= ISP_TOP_SHD_TRIGE_MASK;
}

/**
 * @brief Check whether TOP shadow-register update is requested.
 * @param ispx ISP register block pointer.
 * @return true when SHD_TEST_CTRL.SHD_TRIGE is set, otherwise false.
 */
static inline bool ll_isp_top_is_shadow_trigger_requested(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->top.shd_test_ctrl,
                            ISP_TOP_SHD_TRIGE_MASK,
                            ISP_TOP_SHD_TRIGE_SHIFT) != 0U;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_ISP_TOP_H */
