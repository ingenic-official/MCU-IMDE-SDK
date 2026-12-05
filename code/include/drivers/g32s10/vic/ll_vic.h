/**
 * @file ll_vic.h
 * @brief Inline low-level helpers for the G32S10 VIC capture front-end.
 * @note VIC selects BT656, MIPI CSI, or DVP input, normalizes the stream, and
 *       routes channel 0 output to the ISP/Tiziano pipeline.
 * @note LL APIs do not validate parameters. The caller must pass a valid
 *       isp_regs_t instance and values within the ranges documented in each
 *       parameter description. All functions are simple register accesses.
 */
#ifndef LL_VIC_H
#define LL_VIC_H

#include "isp_regs.h"
#include "im_mmio.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a pointer refers to a supported VIC/ISP instance.
 * @param ispx ISP register block pointer.
 * @return true when @p ispx is a known VIC/ISP instance, otherwise false.
 */
static inline bool ll_vic_is_instance(const isp_regs_t *ispx)
{
    return (ispx == ISP0) ||
           (ispx == ISP1);
}

/**
 * @brief Request VIC global reset.
 * @param ispx ISP register block pointer.
 * @note Set VIC_CTRL.GLB_RST to 1. Hardware resets VIC internal registers
 *       after the VIC bus is safe and then clears the reset bit.
 */
static inline void ll_vic_reset(isp_regs_t *ispx)
{
    ispx->vic.ctrl |= VIC_CTRL_RST_MASK;
}

/**
 * @brief Check whether the VIC reset sequence is complete.
 * @param ispx ISP register block pointer.
 * @return true when VIC_CTRL has returned to zero, otherwise false.
 */
static inline bool ll_vic_reset_done(const isp_regs_t *ispx)
{
    return im_mmio_read_32((uintptr_t)&ispx->vic.ctrl) == 0U;
}

/**
 * @brief Request VIC register initialization/update.
 * @param ispx ISP register block pointer.
 * @note Set VIC_CTRL.REG_EN to 1. Hardware starts VIC initialization and
 *       latches the configured register values.
 */
static inline void ll_vic_update_enable(isp_regs_t *ispx)
{
    ispx->vic.ctrl |= VIC_CTRL_REG_EN_MASK;
}

/**
 * @brief Check whether a VIC register update is still pending.
 * @param ispx ISP register block pointer.
 * @return true when VIC_CTRL.REG_EN is still set, otherwise false.
 */
static inline bool ll_vic_update_pending(const isp_regs_t *ispx)
{
    return im_mmio_read_bit_32((uintptr_t)&ispx->vic.ctrl,
                               VIC_CTRL_REG_EN_SHIFT) != 0U;
}

/**
 * @brief Enable VIC capture work.
 * @param ispx ISP register block pointer.
 * @note Set VIC_CTRL.VIC_START to 1 after selecting the input interface,
 *       programming the resolution, and configuring the selected input mode.
 */
static inline void ll_vic_start(isp_regs_t *ispx)
{
    ispx->vic.ctrl |= VIC_CTRL_START_MASK;
}

/**
 * @brief Disable VIC capture work.
 * @param ispx ISP register block pointer.
 * @note Clear VIC_CTRL.VIC_START to stop VIC capture work.
 */
static inline void ll_vic_stop(isp_regs_t *ispx)
{
    ispx->vic.ctrl &= ~VIC_CTRL_START_MASK;
}

/**
 * @brief Check whether VIC capture work is enabled.
 * @param ispx ISP register block pointer.
 * @return true when VIC_CTRL.VIC_START is set, otherwise false.
 */
static inline bool ll_vic_started(const isp_regs_t *ispx)
{
    return im_mmio_read_bit_32((uintptr_t)&ispx->vic.ctrl,
                               VIC_CTRL_START_SHIFT) != 0U;
}

/**
 * @brief Set VIC input interface selector.
 * @param ispx ISP register block pointer.
 * @param interface INPUT_INTF value: 0 for BT656, 2 for MIPI CSI, 3 for DVP.
 * @note This is the first mode-specific register in the VIC start sequence.
 */
static inline void ll_vic_intf_set(isp_regs_t *ispx, uint8_t interface)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.in_intf,
                           VIC_INTF_SEL_MASK,
                           VIC_INTF_SEL_SHIFT,
                           interface);
}

/**
 * @brief Get VIC input interface selector.
 * @param ispx ISP register block pointer.
 * @return INPUT_INTF value: 0 for BT656, 2 for MIPI CSI, 3 for DVP.
 */
static inline uint32_t ll_vic_intf_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.in_intf,
                                 VIC_INTF_SEL_MASK,
                                 VIC_INTF_SEL_SHIFT);
}

/**
 * @brief Set VIC output horizontal resolution.
 * @param ispx ISP register block pointer.
 * @param width HOR_RES image width in pixels.
 * @note The configured resolution is also used by DVP image-size checking when
 *       DVP_IMG_CHK is enabled.
 */
static inline void ll_vic_res_width_set(isp_regs_t *ispx, uint32_t width)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.res,
                           VIC_RES_H_MASK,
                           VIC_RES_H_SHIFT,
                           width);
}

/**
 * @brief Get VIC output horizontal resolution.
 * @param ispx ISP register block pointer.
 * @return HOR_RES image width in pixels.
 */
static inline uint32_t ll_vic_res_width_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.res,
                                 VIC_RES_H_MASK,
                                 VIC_RES_H_SHIFT);
}

/**
 * @brief Set VIC output vertical resolution.
 * @param ispx ISP register block pointer.
 * @param height VER_RES image height in lines.
 * @note The configured resolution is also used by DVP image-size checking when
 *       DVP_IMG_CHK is enabled.
 */
static inline void ll_vic_res_height_set(isp_regs_t *ispx, uint32_t height)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.res,
                           VIC_RES_V_MASK,
                           VIC_RES_V_SHIFT,
                           height);
}

/**
 * @brief Get VIC output vertical resolution.
 * @param ispx ISP register block pointer.
 * @return VER_RES image height in lines.
 */
static inline uint32_t ll_vic_res_height_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.res,
                                 VIC_RES_V_MASK,
                                 VIC_RES_V_SHIFT);
}

/**
 * @brief Set VIC horizontal active width.
 * @param ispx ISP register block pointer.
 * @param active_cycles HACT_NUM value in pixel clocks.
 * @note RAW input uses the image width. Serial YUV422 input uses image width
 *       multiplied by 2.
 */
static inline void ll_vic_hact_set(isp_regs_t *ispx, uint32_t active_cycles)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.in_hor_para0,
                           VIC_HOR_HACT_MASK,
                           VIC_HOR_HACT_SHIFT,
                           active_cycles);
}

/**
 * @brief Get VIC horizontal active width.
 * @param ispx ISP register block pointer.
 * @return HACT_NUM value in pixel clocks.
 * @note RAW input returns image width. Serial YUV422 input returns image width
 *       multiplied by 2.
 */
static inline uint32_t ll_vic_hact_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.in_hor_para0,
                                 VIC_HOR_HACT_MASK,
                                 VIC_HOR_HACT_SHIFT);
}

/**
 * @brief Set VIC valid-frame height check value.
 * @param ispx ISP register block pointer.
 * @param valid_height VLD_FRM_SAV value in lines.
 * @note When DVP_IMG_CHK is 1, program these registers with configured image
 *       height and width.
 * @note When DVP_IMG_CHK is 0, hardware checks valid height and width.
 */
static inline void ll_vic_vld_frame_height_set(isp_regs_t *ispx,
                                               uint32_t valid_height)
{
    im_mmio_write_32((uintptr_t)&ispx->vic.vld_frm_sav,
                     valid_height & VIC_VLD_FRM_H_MASK);
}

/**
 * @brief Get VIC valid-frame height check value.
 * @param ispx ISP register block pointer.
 * @return VLD_FRM_SAV value in lines.
 * @note When DVP_IMG_CHK is 1, this value represents configured image height.
 *       When DVP_IMG_CHK is 0, it represents the valid-height check limit.
 */
static inline uint32_t ll_vic_vld_frame_height_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.vld_frm_sav,
                                 VIC_VLD_FRM_H_MASK,
                                 VIC_VLD_FRM_H_SHIFT);
}

/**
 * @brief Set VIC valid-frame width check value.
 * @param ispx ISP register block pointer.
 * @param valid_width VLD_FRM_EAV value in pixels.
 * @note When DVP_IMG_CHK is 1, program these registers with configured image
 *       height and width.
 * @note When DVP_IMG_CHK is 0, hardware checks valid height and width.
 */
static inline void ll_vic_vld_frame_width_set(isp_regs_t *ispx,
                                              uint32_t valid_width)
{
    im_mmio_write_32((uintptr_t)&ispx->vic.vld_frm_eav,
                     valid_width & VIC_VLD_FRM_W_MASK);
}

/**
 * @brief Get VIC valid-frame width check value.
 * @param ispx ISP register block pointer.
 * @return VLD_FRM_EAV value in pixels.
 * @note When DVP_IMG_CHK is 1, this value represents configured image width.
 *       When DVP_IMG_CHK is 0, it represents the valid-width check limit.
 */
static inline uint32_t ll_vic_vld_frame_width_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.vld_frm_eav,
                                 VIC_VLD_FRM_W_MASK,
                                 VIC_VLD_FRM_W_SHIFT);
}

/**
 * @brief Set DVP or BT656 packet-check mask.
 * @param ispx ISP register block pointer.
 * @param mask PCK_MASK value selecting SAV/EAV bits for DVP/BT656 checking.
 * @note The normal bring-up value from the specification is 0xffff.
 */
static inline void ll_vic_pck_mask_set(isp_regs_t *ispx, uint32_t mask)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.pck_mask,
                           VIC_PCK_MASK,
                           VIC_PCK_SHIFT,
                           mask);
}

/**
 * @brief Get DVP or BT656 packet-check mask.
 * @param ispx ISP register block pointer.
 * @return PCK_MASK value selecting which SAV/EAV bits participate in DVP/BT656
 *         checking.
 */
static inline uint32_t ll_vic_pck_mask_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.pck_mask,
                                 VIC_PCK_MASK,
                                 VIC_PCK_SHIFT);
}

/**
 * @brief Set VIC DVP input data format.
 * @param ispx ISP register block pointer.
 * @param format DVP_DATA_FORMAT value: 0 for RAW8, 1 for RAW10, 2 for RAW12,
 *        3 for YUV422 16-bit IO, 6 for YUV422 8-bit IO.
 * @note This field describes the parallel DVP input data type. BT656 uses the
 *       BT656-specific width and SAV/EAV settings in the same register.
 */
static inline void ll_vic_dvp_fmt_set(isp_regs_t *ispx, uint8_t format)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.in_dvp,
                           VIC_DVP_FMT_MASK,
                           VIC_DVP_FMT_SHIFT,
                           format);
}

/**
 * @brief Get VIC DVP input data format.
 * @param ispx ISP register block pointer.
 * @return DVP_DATA_FORMAT value: 0 for RAW8, 1 for RAW10, 2 for RAW12, 3 for
 *         YUV422 16-bit IO, 6 for YUV422 8-bit IO.
 */
static inline uint32_t ll_vic_dvp_fmt_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.in_dvp,
                                 VIC_DVP_FMT_MASK,
                                 VIC_DVP_FMT_SHIFT);
}

/**
 * @brief Set VIC YUV422 byte order.
 * @param ispx ISP register block pointer.
 * @param order YUV_ORDER value: 0 for Y1,V0,Y0,U0; 1 for Y1,U0,Y0,V0; 2 for
 *        V0,Y1,U0,Y0; 3 for U0,Y1,V0,Y0.
 * @note For 16-bit input, the same values describe two-word order:
 *       {Y1,V0},{Y0,U0}, {Y1,U0},{Y0,V0}, {V0,Y1},{U0,Y0}, or
 *       {U0,Y1},{V0,Y0}.
 */
static inline void ll_vic_dvp_yuv_set(isp_regs_t *ispx, uint8_t order)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.in_dvp,
                           VIC_DVP_YUV_MASK,
                           VIC_DVP_YUV_SHIFT,
                           order);
}

/**
 * @brief Get VIC YUV422 byte order.
 * @param ispx ISP register block pointer.
 * @return YUV_ORDER value: 0 for Y1,V0,Y0,U0; 1 for Y1,U0,Y0,V0; 2 for
 *         V0,Y1,U0,Y0; 3 for U0,Y1,V0,Y0.
 * @note For 16-bit input, the same values represent the two-word order
 *       documented by ll_vic_dvp_yuv_set().
 */
static inline uint32_t ll_vic_dvp_yuv_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.in_dvp,
                                 VIC_DVP_YUV_MASK,
                                 VIC_DVP_YUV_SHIFT);
}

/**
 * @brief Set VIC DVP timing mode.
 * @param ispx ISP register block pointer.
 * @param mode DVP_MODE value: 0 for HREF mode, 1 for HSYNC mode, 2 for Sony
 *        mode, 3 reserved.
 * @note HREF mode has no blanking period. HSYNC mode and Sony mode use the
 *       blanking and valid-code registers.
 */
static inline void ll_vic_dvp_mode_set(isp_regs_t *ispx, uint8_t mode)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.in_dvp,
                           VIC_DVP_MODE_MASK,
                           VIC_DVP_MODE_SHIFT,
                           mode);
}

/**
 * @brief Get VIC DVP timing mode.
 * @param ispx ISP register block pointer.
 * @return DVP_MODE value: 0 for HREF mode, 1 for HSYNC mode, 2 for Sony mode,
 *         3 reserved.
 */
static inline uint32_t ll_vic_dvp_mode_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.in_dvp,
                                 VIC_DVP_MODE_MASK,
                                 VIC_DVP_MODE_SHIFT);
}

/**
 * @brief Set VIC DVP HSYNC polarity.
 * @param ispx ISP register block pointer.
 * @param polarity HSYNC_POLAR value: 0 for active high, 1 for active low.
 * @note This field describes the external DVP HSYNC signal polarity.
 */
static inline void ll_vic_dvp_hsync_pol_set(isp_regs_t *ispx,
                                            uint8_t polarity)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.in_dvp,
                           VIC_DVP_HSYNC_POL_MASK,
                           VIC_DVP_HSYNC_POL_SHIFT,
                           polarity);
}

/**
 * @brief Get VIC DVP HSYNC polarity.
 * @param ispx ISP register block pointer.
 * @return HSYNC_POLAR value: 0 for active high, 1 for active low.
 */
static inline uint32_t ll_vic_dvp_hsync_pol_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.in_dvp,
                                 VIC_DVP_HSYNC_POL_MASK,
                                 VIC_DVP_HSYNC_POL_SHIFT);
}

/**
 * @brief Set VIC DVP VSYNC polarity.
 * @param ispx ISP register block pointer.
 * @param polarity VSYNC_POLAR value: 0 for active high, 1 for active low.
 * @note This field describes the external DVP VSYNC signal polarity.
 */
static inline void ll_vic_dvp_vsync_pol_set(isp_regs_t *ispx,
                                            uint8_t polarity)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.in_dvp,
                           VIC_DVP_VSYNC_POL_MASK,
                           VIC_DVP_VSYNC_POL_SHIFT,
                           polarity);
}

/**
 * @brief Get VIC DVP VSYNC polarity.
 * @param ispx ISP register block pointer.
 * @return VSYNC_POLAR value: 0 for active high, 1 for active low.
 */
static inline uint32_t ll_vic_dvp_vsync_pol_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.in_dvp,
                                 VIC_DVP_VSYNC_POL_MASK,
                                 VIC_DVP_VSYNC_POL_SHIFT);
}

/**
 * @brief Set VIC scan mode.
 * @param ispx ISP register block pointer.
 * @param mode INTERLACE_EN value: 0 for progressive, 1 for interlaced.
 * @note G32S10 does not support interlaced input; program 0 for progressive
 *       scan.
 */
static inline void ll_vic_dvp_scan_set(isp_regs_t *ispx, uint8_t mode)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.in_dvp,
                           VIC_DVP_INTERLACE_MASK,
                           VIC_DVP_INTERLACE_SHIFT,
                           mode);
}

/**
 * @brief Get VIC scan mode.
 * @param ispx ISP register block pointer.
 * @return INTERLACE_EN value: 0 for progressive scan, 1 for interlaced scan.
 * @note G32S10 does not support interlaced input; normal readback is 0.
 */
static inline uint32_t ll_vic_dvp_scan_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.in_dvp,
                                 VIC_DVP_INTERLACE_MASK,
                                 VIC_DVP_INTERLACE_SHIFT);
}

/**
 * @brief Set VIC start field for interlaced input.
 * @param ispx ISP register block pointer.
 * @param field START_FIELD value: 0 for odd field, 1 for even field.
 * @note This field is only meaningful for interlaced input, which G32S10 does
 *       not support in the normal VIC flow.
 */
static inline void ll_vic_dvp_field_set(isp_regs_t *ispx, uint8_t field)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.in_dvp,
                           VIC_DVP_FIELD_MASK,
                           VIC_DVP_FIELD_SHIFT,
                           field);
}

/**
 * @brief Get VIC start field for interlaced input.
 * @param ispx ISP register block pointer.
 * @return START_FIELD value: 0 for odd field, 1 for even field.
 * @note This value is meaningful only for interlaced input.
 */
static inline uint32_t ll_vic_dvp_field_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.in_dvp,
                                 VIC_DVP_FIELD_MASK,
                                 VIC_DVP_FIELD_SHIFT);
}

/**
 * @brief Set VIC RAW input alignment.
 * @param ispx ISP register block pointer.
 * @param align DVP_RAW_ALIGN value: 0 for low alignment, 1 for high alignment.
 * @note Low alignment maps RAW8 to [7:0], RAW10 to [9:0], and RAW12 to
 *       [11:0].
 * @note High alignment maps RAW8 to [11:4], RAW10 to [11:2], and RAW12 to
 *       [11:0].
 */
static inline void ll_vic_dvp_raw_align_set(isp_regs_t *ispx, uint8_t align)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.in_dvp,
                           VIC_DVP_RAW_ALIGN_MASK,
                           VIC_DVP_RAW_ALIGN_SHIFT,
                           align);
}

/**
 * @brief Get VIC RAW input alignment.
 * @param ispx ISP register block pointer.
 * @return DVP_RAW_ALIGN value: 0 for low alignment, 1 for high alignment.
 */
static inline uint32_t ll_vic_dvp_raw_align_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.in_dvp,
                                 VIC_DVP_RAW_ALIGN_MASK,
                                 VIC_DVP_RAW_ALIGN_SHIFT);
}

/**
 * @brief Set VIC DVP YUV422 8-bit bus selection.
 * @param ispx ISP register block pointer.
 * @param bus_select DVP_BUS_SELECT value from 0 to 8. The value selects
 *        dvp[7:0], dvp[8:1], ..., dvp[15:8].
 * @note This field is only valid when DVP_DATA_FORMAT is 6, YUV422 8-bit IO.
 */
static inline void ll_vic_dvp_bus_set(isp_regs_t *ispx, uint8_t bus_select)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.in_dvp,
                           VIC_DVP_BUS_MASK,
                           VIC_DVP_BUS_SHIFT,
                           bus_select);
}

/**
 * @brief Get VIC DVP YUV422 8-bit bus selection.
 * @param ispx ISP register block pointer.
 * @return DVP_BUS_SELECT value from 0 to 8. The value selects dvp[7:0],
 *         dvp[8:1], ..., dvp[15:8].
 * @note This readback is only meaningful when DVP_DATA_FORMAT is 6.
 */
static inline uint32_t ll_vic_dvp_bus_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.in_dvp,
                                 VIC_DVP_BUS_MASK,
                                 VIC_DVP_BUS_SHIFT);
}

/**
 * @brief Enable VIC DVP image-size check.
 * @param ispx ISP register block pointer.
 * @note Set DVP_IMG_CHK to 1. Hardware checks all width and height values.
 * @note VLD_FRM_SAV and VLD_FRM_EAV must be configured to the resolution
 *       height and width before enabling this check.
 */
static inline void ll_vic_dvp_img_check_enable(isp_regs_t *ispx)
{
    ispx->vic.in_dvp |= VIC_DVP_IMG_CHK_MASK;
}

/**
 * @brief Disable VIC DVP image-size check.
 * @param ispx ISP register block pointer.
 * @note Clear DVP_IMG_CHK to 0. Hardware checks valid height and width only.
 */
static inline void ll_vic_dvp_img_check_disable(isp_regs_t *ispx)
{
    ispx->vic.in_dvp &= ~VIC_DVP_IMG_CHK_MASK;
}

/**
 * @brief Check whether VIC DVP image-size check is enabled.
 * @param ispx ISP register block pointer.
 * @return true when IN_DVP.DVP_IMG_CHK is set, otherwise false.
 * @note Image-size check behavior is described by
 *       ll_vic_dvp_img_check_enable().
 */
static inline bool ll_vic_dvp_img_check_enabled(const isp_regs_t *ispx)
{
    return im_mmio_read_bit_32((uintptr_t)&ispx->vic.in_dvp,
                               VIC_DVP_IMG_CHK_SHIFT) != 0U;
}

/**
 * @brief Set DVP horizontal front blanking.
 * @param ispx ISP register block pointer.
 * @param blank_cycles HFB_NUM value in pixel clocks.
 * @note This field is used by DVP HSYNC mode and Sony mode.
 */
static inline void ll_vic_hfb_set(isp_regs_t *ispx, uint32_t blank_cycles)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.in_hor_para0,
                           VIC_HOR_HFB_MASK,
                           VIC_HOR_HFB_SHIFT,
                           blank_cycles);
}

/**
 * @brief Get DVP horizontal front blanking.
 * @param ispx ISP register block pointer.
 * @return HFB_NUM value in pixel clocks.
 * @note This readback is meaningful for DVP HSYNC mode and Sony mode.
 */
static inline uint32_t ll_vic_hfb_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.in_hor_para0,
                                 VIC_HOR_HFB_MASK,
                                 VIC_HOR_HFB_SHIFT);
}

/**
 * @brief Set DVP horizontal back blanking.
 * @param ispx ISP register block pointer.
 * @param blank_cycles HBB_NUM value in pixel clocks.
 * @note This field is used by DVP HSYNC mode and Sony mode.
 */
static inline void ll_vic_hbb_set(isp_regs_t *ispx, uint32_t blank_cycles)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.in_hor_para1,
                           VIC_HOR_HBB_MASK,
                           VIC_HOR_HBB_SHIFT,
                           blank_cycles);
}

/**
 * @brief Get DVP horizontal back blanking.
 * @param ispx ISP register block pointer.
 * @return HBB_NUM value in pixel clocks.
 * @note This readback is meaningful for DVP HSYNC mode and Sony mode.
 */
static inline uint32_t ll_vic_hbb_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.in_hor_para1,
                                 VIC_HOR_HBB_MASK,
                                 VIC_HOR_HBB_SHIFT);
}

/**
 * @brief Set DVP vertical blanking.
 * @param ispx ISP register block pointer.
 * @param blank_value VBLANK value in pixel clocks.
 * @note This register is used by DVP HSYNC mode and Sony mode.
 */
static inline void ll_vic_dvp_vblank_set(isp_regs_t *ispx,
                                         uint32_t blank_value)
{
    im_mmio_write_32((uintptr_t)&ispx->vic.in_ver_para3, blank_value);
}

/**
 * @brief Get DVP vertical blanking.
 * @param ispx ISP register block pointer.
 * @return VBLANK value in pixel clocks.
 * @note This readback is meaningful for DVP HSYNC mode and Sony mode.
 */
static inline uint32_t ll_vic_dvp_vblank_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.in_ver_para3,
                                 VIC_DVP_VBLANK_MASK,
                                 VIC_DVP_VBLANK_SHIFT);
}

/**
 * @brief Enable BF colorbar internal timing and data generation.
 * @param ispx ISP register block pointer.
 * @note BF colorbar is valid only for DVP/BT modes.
 */
static inline void ll_vic_bf_colorbar_enable(isp_regs_t *ispx)
{
    im_mmio_set_bits_32((uintptr_t)&ispx->vic.bf_bar_ctrl,
                        VIC_BF_BAR_COLOR_EN_MASK);
}

/**
 * @brief Disable BF colorbar internal timing and data generation.
 * @param ispx ISP register block pointer.
 */
static inline void ll_vic_bf_colorbar_disable(isp_regs_t *ispx)
{
    im_mmio_clear_bits_32((uintptr_t)&ispx->vic.bf_bar_ctrl,
                          VIC_BF_BAR_COLOR_EN_MASK);
}

/**
 * @brief Check whether BF colorbar is enabled.
 * @param ispx ISP register block pointer.
 * @return true when VIC_BF_BAR_CTRL.COLOR_BAR_EN is set.
 */
static inline bool ll_vic_bf_colorbar_enabled(const isp_regs_t *ispx)
{
    return im_mmio_read_bit_32((uintptr_t)&ispx->vic.bf_bar_ctrl,
                               VIC_BF_BAR_COLOR_EN_SHIFT) != 0U;
}

/**
 * @brief Enable BF DVP data replacement without replacing sync signals.
 * @param ispx ISP register block pointer.
 */
static inline void ll_vic_bf_colorbar_replace_enable(isp_regs_t *ispx)
{
    im_mmio_set_bits_32((uintptr_t)&ispx->vic.bf_bar_ctrl,
                        VIC_BF_BAR_REPLACE_EN_MASK);
}

/**
 * @brief Disable BF DVP data replacement.
 * @param ispx ISP register block pointer.
 */
static inline void ll_vic_bf_colorbar_replace_disable(isp_regs_t *ispx)
{
    im_mmio_clear_bits_32((uintptr_t)&ispx->vic.bf_bar_ctrl,
                          VIC_BF_BAR_REPLACE_EN_MASK);
}

/**
 * @brief Check whether BF DVP data replacement is enabled.
 * @param ispx ISP register block pointer.
 * @return true when VIC_BF_BAR_CTRL.REPLACE_EN is set.
 */
static inline bool ll_vic_bf_colorbar_replace_enabled(const isp_regs_t *ispx)
{
    return im_mmio_read_bit_32((uintptr_t)&ispx->vic.bf_bar_ctrl,
                               VIC_BF_BAR_REPLACE_EN_SHIFT) != 0U;
}

/**
 * @brief Enable BF colorbar continuous-frame generation.
 * @param ispx ISP register block pointer.
 */
static inline void ll_vic_bf_colorbar_frame_infinite_enable(isp_regs_t *ispx)
{
    im_mmio_set_bits_32((uintptr_t)&ispx->vic.bf_bar_ctrl,
                        VIC_BF_BAR_FRAME_INFINITE_MASK);
}

/**
 * @brief Disable BF colorbar continuous-frame generation.
 * @param ispx ISP register block pointer.
 */
static inline void ll_vic_bf_colorbar_frame_infinite_disable(isp_regs_t *ispx)
{
    im_mmio_clear_bits_32((uintptr_t)&ispx->vic.bf_bar_ctrl,
                          VIC_BF_BAR_FRAME_INFINITE_MASK);
}

/**
 * @brief Check whether BF colorbar is configured for continuous generation.
 * @param ispx ISP register block pointer.
 * @return true when VIC_BF_BAR_CTRL.FRAME_INFINIT is set.
 */
static inline bool ll_vic_bf_colorbar_frame_infinite(const isp_regs_t *ispx)
{
    return im_mmio_read_bit_32((uintptr_t)&ispx->vic.bf_bar_ctrl,
                               VIC_BF_BAR_FRAME_INFINITE_SHIFT) != 0U;
}

/**
 * @brief Set BF colorbar finite frame count.
 * @param ispx ISP register block pointer.
 * @param frame_num VIC_BF_BAR_CTRL.FRAME_NUM field value.
 */
static inline void ll_vic_bf_colorbar_frame_num_set(isp_regs_t *ispx,
                                                    uint32_t frame_num)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.bf_bar_ctrl,
                           VIC_BF_BAR_FRAME_NUM_MASK,
                           VIC_BF_BAR_FRAME_NUM_SHIFT,
                           frame_num);
}

/**
 * @brief Get BF colorbar frame count.
 * @param ispx ISP register block pointer.
 * @return VIC_BF_BAR_CTRL.FRAME_NUM field.
 */
static inline uint32_t ll_vic_bf_colorbar_frame_num_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.bf_bar_ctrl,
                                 VIC_BF_BAR_FRAME_NUM_MASK,
                                 VIC_BF_BAR_FRAME_NUM_SHIFT);
}

/**
 * @brief Set BF colorbar horizontal blanking.
 * @param ispx ISP register block pointer.
 * @param horizontal_blank VIC_BF_BAR_BLANK.HOR_BLACK field value.
 */
static inline void ll_vic_bf_colorbar_hblank_set(isp_regs_t *ispx,
                                                 uint32_t horizontal_blank)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.bf_bar_blank,
                           VIC_BF_BAR_HBLANK_MASK,
                           VIC_BF_BAR_HBLANK_SHIFT,
                           horizontal_blank);
}

/**
 * @brief Set BF colorbar vertical blanking.
 * @param ispx ISP register block pointer.
 * @param vertical_blank VIC_BF_BAR_BLANK.VOR_BLACK field value.
 */
static inline void ll_vic_bf_colorbar_vblank_set(isp_regs_t *ispx,
                                                 uint32_t vertical_blank)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.bf_bar_blank,
                           VIC_BF_BAR_VBLANK_MASK,
                           VIC_BF_BAR_VBLANK_SHIFT,
                           vertical_blank);
}

/**
 * @brief Get BF colorbar horizontal blanking.
 * @param ispx ISP register block pointer.
 * @return VIC_BF_BAR_BLANK.HOR_BLACK field.
 */
static inline uint32_t ll_vic_bf_colorbar_hblank_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.bf_bar_blank,
                                 VIC_BF_BAR_HBLANK_MASK,
                                 VIC_BF_BAR_HBLANK_SHIFT);
}

/**
 * @brief Get BF colorbar vertical blanking.
 * @param ispx ISP register block pointer.
 * @return VIC_BF_BAR_BLANK.VOR_BLACK field.
 */
static inline uint32_t ll_vic_bf_colorbar_vblank_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.bf_bar_blank,
                                 VIC_BF_BAR_VBLANK_MASK,
                                 VIC_BF_BAR_VBLANK_SHIFT);
}

/**
 * @brief Pack one colorbar YCbCr value.
 * @param y Y value.
 * @param cb Cb value.
 * @param cr Cr value.
 * @return Register value for VIC colorbar value registers.
 */
static inline uint32_t ll_vic_colorbar_pack_ycbcr(uint8_t y,
                                                  uint8_t cb,
                                                  uint8_t cr)
{
    return ((uint32_t)y << VIC_COLOR_Y_SHIFT) |
           ((uint32_t)cb << VIC_COLOR_CB_SHIFT) |
           ((uint32_t)cr << VIC_COLOR_CR_SHIFT);
}

/**
 * @brief Write one first-set colorbar YCbCr entry.
 * @param ispx ISP register block pointer.
 * @param index color index from 0 to 7.
 * @param value packed YCbCr value.
 */
static inline void ll_vic_colorbar_value_set(isp_regs_t *ispx,
                                             uint32_t index,
                                             uint32_t value)
{
    im_mmio_write_32((uintptr_t)&ispx->vic.color_bar[index],
                     value & (VIC_COLOR_Y_MASK | VIC_COLOR_CB_MASK |
                              VIC_COLOR_CR_MASK));
}

/**
 * @brief Read one first-set colorbar YCbCr entry.
 * @param ispx ISP register block pointer.
 * @param index color index from 0 to 7.
 * @return packed YCbCr register value.
 */
static inline uint32_t ll_vic_colorbar_value_get(const isp_regs_t *ispx,
                                                 uint32_t index)
{
    return im_mmio_read_32((uintptr_t)&ispx->vic.color_bar[index]) &
           (VIC_COLOR_Y_MASK | VIC_COLOR_CB_MASK | VIC_COLOR_CR_MASK);
}

/**
 * @brief Write one second-set colorbar YCbCr entry.
 * @param ispx ISP register block pointer.
 * @param index color index from 0 to 7.
 * @param value packed YCbCr value.
 */
static inline void ll_vic_colorbar2_value_set(isp_regs_t *ispx,
                                              uint32_t index,
                                              uint32_t value)
{
    im_mmio_write_32((uintptr_t)&ispx->vic.color_bar2[index],
                     value & (VIC_COLOR_Y_MASK | VIC_COLOR_CB_MASK |
                              VIC_COLOR_CR_MASK));
}

/**
 * @brief Read one second-set colorbar YCbCr entry.
 * @param ispx ISP register block pointer.
 * @param index color index from 0 to 7.
 * @return packed YCbCr register value.
 */
static inline uint32_t ll_vic_colorbar2_value_get(const isp_regs_t *ispx,
                                                  uint32_t index)
{
    return im_mmio_read_32((uintptr_t)&ispx->vic.color_bar2[index]) &
           (VIC_COLOR_Y_MASK | VIC_COLOR_CB_MASK | VIC_COLOR_CR_MASK);
}

/**
 * @brief Set DVP input sample edge.
 * @param ispx ISP register block pointer.
 * @param edge DVP_CLK_SEL value: 0 for falling-edge sample, 1 for rising-edge
 *        sample.
 * @note This selects which DVP pixel-clock edge is used to sample input data.
 */
static inline void ll_vic_dvp_edge_set(isp_regs_t *ispx, uint8_t edge)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.dvp_clk_sel,
                           VIC_DVP_CLK_EDGE_MASK,
                           VIC_DVP_CLK_EDGE_SHIFT,
                           edge);
}

/**
 * @brief Get DVP input sample edge.
 * @param ispx ISP register block pointer.
 * @return DVP_CLK_SEL value: 0 for falling-edge sample, 1 for rising-edge
 *         sample.
 */
static inline uint32_t ll_vic_dvp_edge_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.dvp_clk_sel,
                                 VIC_DVP_CLK_EDGE_MASK,
                                 VIC_DVP_CLK_EDGE_SHIFT);
}

/**
 * @brief Set Sony-mode line SAV code.
 * @param ispx ISP register block pointer.
 * @param sav_code VIC_VLD_LINE_SAV raw 24-bit code.
 * @note This register provides the SAV detection code for Sony DVP mode.
 */
static inline void ll_vic_vld_line_sav_set(isp_regs_t *ispx,
                                           uint32_t sav_code)
{
    im_mmio_write_32((uintptr_t)&ispx->vic.vld_line_sav,
                     sav_code & VIC_VLD_LINE_SAV_MASK);
}

/**
 * @brief Get Sony-mode line SAV code.
 * @param ispx ISP register block pointer.
 * @return VIC_VLD_LINE_SAV raw 24-bit code used for Sony-mode SAV detection.
 */
static inline uint32_t ll_vic_vld_line_sav_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.vld_line_sav,
                                 VIC_VLD_LINE_SAV_MASK,
                                 VIC_VLD_LINE_SAV_SHIFT);
}

/**
 * @brief Set Sony-mode line EAV code.
 * @param ispx ISP register block pointer.
 * @param eav_code VIC_VLD_LINE_EAV raw 24-bit code.
 * @note This register provides the EAV detection code for Sony DVP mode.
 */
static inline void ll_vic_vld_line_eav_set(isp_regs_t *ispx,
                                           uint32_t eav_code)
{
    im_mmio_write_32((uintptr_t)&ispx->vic.vld_line_eav,
                     eav_code & VIC_VLD_LINE_EAV_MASK);
}

/**
 * @brief Get Sony-mode line EAV code.
 * @param ispx ISP register block pointer.
 * @return VIC_VLD_LINE_EAV raw 24-bit code used for Sony-mode EAV detection.
 */
static inline uint32_t ll_vic_vld_line_eav_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.vld_line_eav,
                                 VIC_VLD_LINE_EAV_MASK,
                                 VIC_VLD_LINE_EAV_SHIFT);
}

/**
 * @brief Enable DVP or BT656 horizontal completion logic.
 * @param ispx ISP register block pointer.
 * @note Set DVP_HCOMP to 1. Hardware enables DVP/BT line crop and completion
 *       logic, including automatic completion of missing lines.
 */
static inline void ll_vic_dvp_hcomp_enable(isp_regs_t *ispx)
{
    ispx->vic.in_dvp |= VIC_DVP_HCOMP_MASK;
}

/**
 * @brief Disable DVP or BT656 horizontal completion logic.
 * @param ispx ISP register block pointer.
 * @note Clear DVP_HCOMP to 0.
 */
static inline void ll_vic_dvp_hcomp_disable(isp_regs_t *ispx)
{
    ispx->vic.in_dvp &= ~VIC_DVP_HCOMP_MASK;
}

/**
 * @brief Check whether DVP or BT656 horizontal completion logic is enabled.
 * @param ispx ISP register block pointer.
 * @return true when IN_DVP.DVP_HCOMP is set, otherwise false.
 * @note Horizontal completion behavior is described by
 *       ll_vic_dvp_hcomp_enable().
 */
static inline bool ll_vic_dvp_hcomp_enabled(const isp_regs_t *ispx)
{
    return im_mmio_read_bit_32((uintptr_t)&ispx->vic.in_dvp,
                               VIC_DVP_HCOMP_SHIFT) != 0U;
}

/**
 * @brief Set BT656 bus width.
 * @param ispx ISP register block pointer.
 * @param width BT_INTF_WIDE value: 0 for 8-bit, 1 for 16-bit.
 * @note This field is used when VIC_IN_INTF selects BT656 input.
 */
static inline void ll_vic_bt_width_set(isp_regs_t *ispx, uint8_t width)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.in_dvp,
                           VIC_DVP_BT_WIDTH_MASK,
                           VIC_DVP_BT_WIDTH_SHIFT,
                           width);
}

/**
 * @brief Get BT656 bus width.
 * @param ispx ISP register block pointer.
 * @return BT_INTF_WIDE value: 0 for 8-bit bus, 1 for 16-bit bus.
 * @note This readback is meaningful when VIC_IN_INTF selects BT656 input.
 */
static inline uint32_t ll_vic_bt_width_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.in_dvp,
                                 VIC_DVP_BT_WIDTH_MASK,
                                 VIC_DVP_BT_WIDTH_SHIFT);
}

/**
 * @brief Set BT656 SAV and EAV order.
 * @param ispx ISP register block pointer.
 * @param order BT_SAV_EAV value: 0 when EAV is before SAV, 1 when SAV is
 *        before EAV.
 * @note This field is used when VIC_IN_INTF selects BT656 input.
 */
static inline void ll_vic_bt_sync_set(isp_regs_t *ispx, uint8_t order)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.in_dvp,
                           VIC_DVP_BT_SYNC_MASK,
                           VIC_DVP_BT_SYNC_SHIFT,
                           order);
}

/**
 * @brief Get BT656 SAV and EAV order.
 * @param ispx ISP register block pointer.
 * @return BT_SAV_EAV value: 0 when EAV is before SAV, 1 when SAV is before
 *         EAV.
 * @note This readback is meaningful when VIC_IN_INTF selects BT656 input.
 */
static inline uint32_t ll_vic_bt_sync_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.in_dvp,
                                 VIC_DVP_BT_SYNC_MASK,
                                 VIC_DVP_BT_SYNC_SHIFT);
}

/**
 * @brief Set VIC MIPI pixel format.
 * @param ispx ISP register block pointer.
 * @param format PIXEL_FORMAT value: 0 for RAW8, 1 for RAW10, 2 for RAW12,
 *        7 for YUV422.
 * @note This field selects the unpacked MIPI pixel format consumed by VIC.
 */
static inline void ll_vic_mipi_fmt_set(isp_regs_t *ispx, uint8_t format)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.in_csi_fmt,
                           VIC_CSI_FMT_MASK,
                           VIC_CSI_FMT_SHIFT,
                           format);
}

/**
 * @brief Get VIC MIPI pixel format.
 * @param ispx ISP register block pointer.
 * @return PIXEL_FORMAT value: 0 for RAW8, 1 for RAW10, 2 for RAW12, 7 for
 *         YUV422.
 */
static inline uint32_t ll_vic_mipi_fmt_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.in_csi_fmt,
                                 VIC_CSI_FMT_MASK,
                                 VIC_CSI_FMT_SHIFT);
}

/**
 * @brief Set MIPI line width in 4-byte words.
 * @param ispx ISP register block pointer.
 * @param width_4byte WIDTH4 value.
 * @note This value is the total line width, including valid and invalid
 *       pixels, rounded up to 4-byte words.
 * @note RAW10 formula: ceil((width + invalid_before + invalid_after) * 10 /
 *       32).
 * @note RAW8 formula: ceil((width + invalid_before + invalid_after) * 8 /
 *       32).
 * @note RAW12 formula: ceil((width + invalid_before + invalid_after) * 12 /
 *       32).
 * @note YUV422 formula: ceil((width + invalid_before + invalid_after) * 16 /
 *       32).
 */
static inline void ll_vic_mipi_width4_set(isp_regs_t *ispx,
                                          uint32_t width_4byte)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.mipi_all_width_4byte,
                           VIC_MIPI_WIDTH4_MASK,
                           VIC_MIPI_WIDTH4_SHIFT,
                           width_4byte);
}

/**
 * @brief Get MIPI line width in 4-byte words.
 * @param ispx ISP register block pointer.
 * @return WIDTH4 value. This is the total MIPI line width, including valid and
 *         invalid pixels, rounded up to 4-byte words.
 */
static inline uint32_t ll_vic_mipi_width4_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.mipi_all_width_4byte,
                                 VIC_MIPI_WIDTH4_MASK,
                                 VIC_MIPI_WIDTH4_SHIFT);
}

/**
 * @brief Set MIPI horizontal all-image width.
 * @param ispx ISP register block pointer.
 * @param all_width ALL_IMAGE_WIDTH value. This is the total valid and invalid
 *        pixel span in one line.
 */
static inline void ll_vic_mipi_hcrop_all_width_set(isp_regs_t *ispx,
                                                   uint32_t all_width)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.mipi_hcrop_ch0,
                           VIC_MIPI_HCROP_WIDTH_MASK,
                           VIC_MIPI_HCROP_WIDTH_SHIFT,
                           all_width);
}

/**
 * @brief Get MIPI horizontal all-image width.
 * @param ispx ISP register block pointer.
 * @return ALL_IMAGE_WIDTH value. This is the total valid and invalid pixel
 *         span in one line.
 */
static inline uint32_t ll_vic_mipi_hcrop_all_width_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.mipi_hcrop_ch0,
                                 VIC_MIPI_HCROP_WIDTH_MASK,
                                 VIC_MIPI_HCROP_WIDTH_SHIFT);
}

/**
 * @brief Set MIPI horizontal crop start pixel.
 * @param ispx ISP register block pointer.
 * @param start_pixel HCROP_DEL_START_PIXEL value. This is the number of
 *        leading invalid pixels removed from one line.
 * @note Hardware keeps pixels after HCROP_DEL_START_PIXEL within the all-image
 *       line span.
 */
static inline void ll_vic_mipi_hcrop_start_pixel_set(isp_regs_t *ispx,
                                                     uint32_t start_pixel)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.mipi_hcrop_ch0,
                           VIC_MIPI_HCROP_START_MASK,
                           VIC_MIPI_HCROP_START_SHIFT,
                           start_pixel);
}

/**
 * @brief Get MIPI horizontal crop start pixel.
 * @param ispx ISP register block pointer.
 * @return HCROP_DEL_START_PIXEL value. This is the number of leading invalid
 *         pixels removed from one line.
 */
static inline uint32_t ll_vic_mipi_hcrop_start_pixel_get(
    const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.mipi_hcrop_ch0,
                                 VIC_MIPI_HCROP_START_MASK,
                                 VIC_MIPI_HCROP_START_SHIFT);
}

/**
 * @brief Set MIPI vertical crop start line.
 * @param ispx ISP register block pointer.
 * @param start_line VCROP_DEL0 value. This is the number of leading invalid
 *        lines removed from the input stream.
 * @note This field crops invalid lines before the first valid MIPI line.
 */
static inline void ll_vic_mipi_vcrop_set(isp_regs_t *ispx, uint32_t start_line)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.mipi_vcrop_del01,
                           VIC_MIPI_VCROP_MASK,
                           VIC_MIPI_VCROP_SHIFT,
                           start_line);
}

/**
 * @brief Get MIPI vertical crop start line.
 * @param ispx ISP register block pointer.
 * @return VCROP_DEL0 value. This is the number of leading invalid lines
 *         removed from the input stream.
 */
static inline uint32_t ll_vic_mipi_vcrop_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.mipi_vcrop_del01,
                                 VIC_MIPI_VCROP_MASK,
                                 VIC_MIPI_VCROP_SHIFT);
}

/**
 * @brief Enable MIPI vertical compare.
 * @param ispx ISP register block pointer.
 * @note Set MIPI_VCOMP_EN to 1 to enable MIPI line-count detection.
 */
static inline void ll_vic_mipi_vcomp_enable(isp_regs_t *ispx)
{
    ispx->vic.mipi_sensor_control |= VIC_MIPI_CTRL_VCOMP_MASK;
}

/**
 * @brief Disable MIPI vertical compare.
 * @param ispx ISP register block pointer.
 * @note Clear MIPI_VCOMP_EN to 0 to disable MIPI line-count detection.
 */
static inline void ll_vic_mipi_vcomp_disable(isp_regs_t *ispx)
{
    ispx->vic.mipi_sensor_control &= ~VIC_MIPI_CTRL_VCOMP_MASK;
}

/**
 * @brief Check whether MIPI vertical compare is enabled.
 * @param ispx ISP register block pointer.
 * @return true when MIPI_SENSOR_CONTROL.MIPI_VCOMP_EN is set, otherwise false.
 * @note Vertical compare behavior is described by
 *       ll_vic_mipi_vcomp_enable().
 */
static inline bool ll_vic_mipi_vcomp_enabled(const isp_regs_t *ispx)
{
    return im_mmio_read_bit_32((uintptr_t)&ispx->vic.mipi_sensor_control,
                               VIC_MIPI_CTRL_VCOMP_SHIFT) != 0U;
}

/**
 * @brief Enable MIPI horizontal compare.
 * @param ispx ISP register block pointer.
 * @note Set MIPI_HCOMP_EN to 1 to enable MIPI column-count detection.
 */
static inline void ll_vic_mipi_hcomp_enable(isp_regs_t *ispx)
{
    ispx->vic.mipi_sensor_control |= VIC_MIPI_CTRL_HCOMP_MASK;
}

/**
 * @brief Disable MIPI horizontal compare.
 * @param ispx ISP register block pointer.
 * @note Clear MIPI_HCOMP_EN to 0 to disable MIPI column-count detection.
 */
static inline void ll_vic_mipi_hcomp_disable(isp_regs_t *ispx)
{
    ispx->vic.mipi_sensor_control &= ~VIC_MIPI_CTRL_HCOMP_MASK;
}

/**
 * @brief Check whether MIPI horizontal compare is enabled.
 * @param ispx ISP register block pointer.
 * @return true when MIPI_SENSOR_CONTROL.MIPI_HCOMP_EN is set, otherwise false.
 * @note Horizontal compare behavior is described by
 *       ll_vic_mipi_hcomp_enable().
 */
static inline bool ll_vic_mipi_hcomp_enabled(const isp_regs_t *ispx)
{
    return im_mmio_read_bit_32((uintptr_t)&ispx->vic.mipi_sensor_control,
                               VIC_MIPI_CTRL_HCOMP_SHIFT) != 0U;
}

/**
 * @brief Set MIPI synchronization mode.
 * @param ispx ISP register block pointer.
 * @param mode LINE_SYNC_MODE value: 0 for MIPI header sync, 1 for packet sync.
 * @note Header sync follows CSI-2 packet header timing. Packet sync follows
 *       data-packet timing.
 */
static inline void ll_vic_mipi_sync_set(isp_regs_t *ispx, uint8_t mode)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.mipi_sensor_control,
                           VIC_MIPI_CTRL_SYNC_MASK,
                           VIC_MIPI_CTRL_SYNC_SHIFT,
                           mode);
}

/**
 * @brief Get MIPI synchronization mode.
 * @param ispx ISP register block pointer.
 * @return LINE_SYNC_MODE value: 0 for MIPI header sync, 1 for packet sync.
 */
static inline uint32_t ll_vic_mipi_sync_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.mipi_sensor_control,
                                 VIC_MIPI_CTRL_SYNC_MASK,
                                 VIC_MIPI_CTRL_SYNC_SHIFT);
}

/**
 * @brief Enable MIPI data-type check.
 * @param ispx ISP register block pointer.
 * @note Set DATA_TYPE_EN to 1. Hardware checks the incoming CSI-2 data type
 *       against DATA_TYPE_VALUE.
 */
static inline void ll_vic_mipi_dt_check_enable(isp_regs_t *ispx)
{
    ispx->vic.mipi_sensor_control |= VIC_MIPI_CTRL_DT_EN_MASK;
}

/**
 * @brief Disable MIPI data-type check.
 * @param ispx ISP register block pointer.
 * @note Clear DATA_TYPE_EN to 0. Hardware does not check the CSI-2 data type.
 */
static inline void ll_vic_mipi_dt_check_disable(isp_regs_t *ispx)
{
    ispx->vic.mipi_sensor_control &= ~VIC_MIPI_CTRL_DT_EN_MASK;
}

/**
 * @brief Check whether MIPI data-type check is enabled.
 * @param ispx ISP register block pointer.
 * @return true when MIPI_SENSOR_CONTROL.DATA_TYPE_EN is set, otherwise false.
 * @note Data-type check behavior is described by
 *       ll_vic_mipi_dt_check_enable().
 */
static inline bool ll_vic_mipi_dt_check_enabled(const isp_regs_t *ispx)
{
    return im_mmio_read_bit_32((uintptr_t)&ispx->vic.mipi_sensor_control,
                               VIC_MIPI_CTRL_DT_EN_SHIFT) != 0U;
}

/**
 * @brief Set MIPI data-type check value.
 * @param ispx ISP register block pointer.
 * @param data_type DATA_TYPE_VALUE raw 6-bit value: 0x1E for YUV422 8-bit,
 *        0x2A for RAW8, 0x2B for RAW10, 0x2C for RAW12.
 * @note This value is used only when DATA_TYPE_EN is enabled.
 */
static inline void ll_vic_mipi_dt_set(isp_regs_t *ispx, uint8_t data_type)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.mipi_sensor_control,
                           VIC_MIPI_CTRL_DT_MASK,
                           VIC_MIPI_CTRL_DT_SHIFT,
                           data_type);
}

/**
 * @brief Get MIPI data-type check value.
 * @param ispx ISP register block pointer.
 * @return DATA_TYPE_VALUE raw 6-bit value: 0x1E for YUV422 8-bit, 0x2A for
 *         RAW8, 0x2B for RAW10, 0x2C for RAW12.
 * @note This readback is used only when DATA_TYPE_EN is enabled.
 */
static inline uint32_t ll_vic_mipi_dt_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.mipi_sensor_control,
                                 VIC_MIPI_CTRL_DT_MASK,
                                 VIC_MIPI_CTRL_DT_SHIFT);
}

/**
 * @brief Set MIPI sensor start delay.
 * @param ispx ISP register block pointer.
 * @param delay DEL_START value. Sony sensors usually use 1, other sensors
 *        usually use 0.
 * @note The specification calls this the sensor start configuration field.
 */
static inline void ll_vic_mipi_start_delay_set(isp_regs_t *ispx, uint8_t delay)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.mipi_sensor_control,
                           VIC_MIPI_CTRL_START_DELAY_MASK,
                           VIC_MIPI_CTRL_START_DELAY_SHIFT,
                           delay);
}

/**
 * @brief Get MIPI sensor start delay.
 * @param ispx ISP register block pointer.
 * @return DEL_START value. Sony sensors usually use 1; other sensors usually
 *         use 0.
 */
static inline uint32_t ll_vic_mipi_start_delay_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.mipi_sensor_control,
                                 VIC_MIPI_CTRL_START_DELAY_MASK,
                                 VIC_MIPI_CTRL_START_DELAY_SHIFT);
}

/**
 * @brief Set MIPI work start channel.
 * @param ispx ISP register block pointer.
 * @param channel WORK_START_FLAG value. G32S10 only supports channel 0, so the
 *        normal value is 0.
 * @note Program 0 on G32S10 because only MIPI channel 0 is supported.
 */
static inline void ll_vic_mipi_start_ch_set(isp_regs_t *ispx, uint8_t channel)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.mipi_sensor_control,
                           VIC_MIPI_CTRL_START_CH_MASK,
                           VIC_MIPI_CTRL_START_CH_SHIFT,
                           channel);
}

/**
 * @brief Get MIPI work start channel.
 * @param ispx ISP register block pointer.
 * @return WORK_START_FLAG value. G32S10 supports only channel 0, so normal
 *         readback is 0.
 */
static inline uint32_t ll_vic_mipi_start_ch_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.mipi_sensor_control,
                                 VIC_MIPI_CTRL_START_CH_MASK,
                                 VIC_MIPI_CTRL_START_CH_SHIFT);
}

/**
 * @brief Set MIPI sensor frame mode.
 * @param ispx ISP register block pointer.
 * @param mode SENSOR_FRAME_NUM value. G32S10 normally uses 0 for linear mode.
 * @note G32S10 does not support WDR mode, so the normal configuration is 0.
 */
static inline void ll_vic_mipi_frame_set(isp_regs_t *ispx, uint8_t mode)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.mipi_sensor_control,
                           VIC_MIPI_CTRL_FRAME_MASK,
                           VIC_MIPI_CTRL_FRAME_SHIFT,
                           mode);
}

/**
 * @brief Get MIPI sensor frame mode.
 * @param ispx ISP register block pointer.
 * @return SENSOR_FRAME_NUM value. G32S10 does not support WDR mode, so normal
 *         readback is 0.
 */
static inline uint32_t ll_vic_mipi_frame_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.mipi_sensor_control,
                                 VIC_MIPI_CTRL_FRAME_MASK,
                                 VIC_MIPI_CTRL_FRAME_SHIFT);
}

/**
 * @brief Set VIC output valid-line leading delay.
 * @param ispx ISP register block pointer.
 * @param vertical_delay VC_VDELEY value in clock cycles before valid-line
 *        output.
 * @note This delay is used by the output state machine. The specification
 *       recommends 16, and the minimum valid value is 1.
 */
static inline void ll_vic_out_vertical_delay_set(isp_regs_t *ispx,
                                                 uint32_t vertical_delay)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.vc_control_delay,
                           VIC_VC_DELAY_V_MASK,
                           VIC_VC_DELAY_V_SHIFT,
                           vertical_delay);
}

/**
 * @brief Get VIC output valid-line leading delay.
 * @param ispx ISP register block pointer.
 * @return VC_VDELEY value in clock cycles before valid-line output.
 */
static inline uint32_t ll_vic_out_vertical_delay_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.vc_control_delay,
                                 VIC_VC_DELAY_V_MASK,
                                 VIC_VC_DELAY_V_SHIFT);
}

/**
 * @brief Set VIC output valid-line trailing delay.
 * @param ispx ISP register block pointer.
 * @param horizontal_delay VC_HDELEY value in clock cycles after valid-line
 *        output.
 * @note This delay is used by the output state machine. The specification
 *       recommends 16, and the minimum valid value is 1.
 */
static inline void ll_vic_out_horizontal_delay_set(isp_regs_t *ispx,
                                                   uint32_t horizontal_delay)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.vc_control_delay,
                           VIC_VC_DELAY_H_MASK,
                           VIC_VC_DELAY_H_SHIFT,
                           horizontal_delay);
}

/**
 * @brief Get VIC output valid-line trailing delay.
 * @param ispx ISP register block pointer.
 * @return VC_HDELEY value in clock cycles after valid-line output.
 */
static inline uint32_t ll_vic_out_horizontal_delay_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.vc_control_delay,
                                 VIC_VC_DELAY_H_MASK,
                                 VIC_VC_DELAY_H_SHIFT);
}

/**
 * @brief Set VIC output route.
 * @param ispx ISP register block pointer.
 * @param route TIZIANO_ROUTE_VC0 value: 0 to route output to ISP/Tiziano, 4 to
 *        stop routing output to ISP.
 * @note Use 0 for the normal ISP path. Use 4 when VIC output should not be
 *       delivered to ISP/Tiziano.
 */
static inline void ll_vic_out_route_set(isp_regs_t *ispx, uint8_t route)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.vc_control_route,
                           VIC_VC_ROUTE_MASK,
                           VIC_VC_ROUTE_SHIFT,
                           route);
}

/**
 * @brief Get VIC output route.
 * @param ispx ISP register block pointer.
 * @return TIZIANO_ROUTE_VC0 value: 0 routes output to ISP/Tiziano, 4 stops
 *         routing output to ISP/Tiziano.
 */
static inline uint32_t ll_vic_out_route_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.vc_control_route,
                                 VIC_VC_ROUTE_MASK,
                                 VIC_VC_ROUTE_SHIFT);
}

/**
 * @brief Set frame-end delay.
 * @param ispx ISP register block pointer.
 * @param delay VC_CONTROL_DELEY_BLK value in clock cycles.
 * @note This delay is used by the output state machine after one frame is
 *       output. The specification recommends 16, and the minimum valid value
 *       is 1.
 */
static inline void ll_vic_fend_delay_set(isp_regs_t *ispx, uint32_t delay)
{
    im_mmio_field_write_32((uintptr_t)&ispx->vic.vc_control_delay_blk,
                           VIC_VC_FEND_DELAY_MASK,
                           VIC_VC_FEND_DELAY_SHIFT,
                           delay);
}

/**
 * @brief Get frame-end delay.
 * @param ispx ISP register block pointer.
 * @return VC_CONTROL_DELEY_BLK value in clock cycles after one frame output.
 */
static inline uint32_t ll_vic_fend_delay_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.vc_control_delay_blk,
                                 VIC_VC_FEND_DELAY_MASK,
                                 VIC_VC_FEND_DELAY_SHIFT);
}

/**
 * @brief Read VIC interrupt status.
 * @param ispx ISP register block pointer.
 * @return Raw INT_STA value.
 * @note bit0  reports channel 0 frame done.
 * @note bit4  reports channel 0 frame start.
 * @note bit8  reports frame reset; only DVP/BT656 can report this source.
 * @note bit9  reports image asynchronous FIFO overflow.
 * @note bit10 reports channel 0 width error.
 * @note bit14 reports channel 0 height error.
 * @note bit18 reports DVP/BT656 SAV or EAV error.
 * @note bit19 reports DVP horizontal completion error.
 * @note bit22 reports line-buffer SYFIFO overflow.
 * @note bit24 reports MIPI channel 0 horizontal compare error.
 * @note bit28 reports MIPI channel 0 vertical compare error.
 */
static inline uint32_t ll_vic_irq_status_get(const isp_regs_t *ispx)
{
    return im_mmio_read_32((uintptr_t)&ispx->vic.int_sta);
}

/**
 * @brief Clear VIC interrupt status.
 * @param ispx ISP register block pointer.
 * @param mask Write-one-to-clear mask value shared with INT_STA.
 * @note VIC interrupt bit meanings: see ll_vic_irq_status_get().
 */
static inline void ll_vic_irq_status_clear(isp_regs_t *ispx, uint32_t mask)
{
    im_mmio_write_32((uintptr_t)&ispx->vic.int_clr, mask);
}

/**
 * @brief Set the full VIC interrupt mask register.
 * @param ispx ISP register block pointer.
 * @param mask Raw INT_MASK value. Hardware uses 1 as masked and 0 as unmasked.
 * @note VIC interrupt bit meanings: see ll_vic_irq_status_get().
 */
static inline void ll_vic_irq_mask_set(isp_regs_t *ispx, uint32_t mask)
{
    im_mmio_write_32((uintptr_t)&ispx->vic.int_mask, mask);
}

/**
 * @brief Read the full VIC interrupt mask register.
 * @param ispx ISP register block pointer.
 * @return Raw INT_MASK value.
 * @note VIC interrupt bit meanings: see ll_vic_irq_status_get().
 */
static inline uint32_t ll_vic_irq_mask_get(const isp_regs_t *ispx)
{
    return im_mmio_read_32((uintptr_t)&ispx->vic.int_mask);
}

/**
 * @brief Mask selected VIC interrupt sources.
 * @param ispx ISP register block pointer.
 * @param mask Interrupt-source mask. A set bit masks the corresponding source.
 * @note VIC interrupt bit meanings: see ll_vic_irq_status_get().
 */
static inline void ll_vic_irq_mask(isp_regs_t *ispx, uint32_t mask)
{
    im_mmio_set_bits_32((uintptr_t)&ispx->vic.int_mask, mask);
}

/**
 * @brief Unmask selected VIC interrupt sources.
 * @param ispx ISP register block pointer.
 * @param mask Interrupt-source mask. A cleared bit unmasks the corresponding
 *        source.
 * @note VIC interrupt bit meanings: see ll_vic_irq_status_get().
 */
static inline void ll_vic_irq_unmask(isp_regs_t *ispx, uint32_t mask)
{
    im_mmio_clear_bits_32((uintptr_t)&ispx->vic.int_mask, mask);
}

/**
 * @brief Read VIC work-state value.
 * @param ispx ISP register block pointer.
 * @return Raw W_STATE value.
 * @note Work-state value meanings are listed in the VIC work-state macro
 *       group above.
 */
static inline uint32_t ll_vic_state_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.w_state,
                                 VIC_STATE_MASK,
                                 VIC_STATE_SHIFT);
}

/**
 * @brief Read current VIC channel 0 pixel position.
 * @param ispx ISP register block pointer.
 * @return Current pixel index within the line being output on channel 0.
 */
static inline uint32_t ll_vic_cur_pixel_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.vc_control_ch0_pix,
                                 VIC_CUR_PIX_MASK,
                                 VIC_CUR_PIX_SHIFT);
}

/**
 * @brief Read current VIC channel 0 line position.
 * @param ispx ISP register block pointer.
 * @return Current line index within the frame being output on channel 0.
 */
static inline uint32_t ll_vic_cur_line_get(const isp_regs_t *ispx)
{
    return im_mmio_field_read_32((uintptr_t)&ispx->vic.vc_control_ch0_line,
                                 VIC_CUR_LINE_MASK,
                                 VIC_CUR_LINE_SHIFT);
}

#ifdef __cplusplus
}
#endif

#endif /* LL_VIC_H */
