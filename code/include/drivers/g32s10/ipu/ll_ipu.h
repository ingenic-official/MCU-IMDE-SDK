/**
 * @file ll_ipu.h
 * @brief Inline low-level helpers for the G32S10 IPU register block.
 */
#ifndef LL_IPU_H
#define LL_IPU_H

#include "im_field.h"
#include "im_types.h"
#include "ipu_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief CSC coefficient and offset set for the IPU channel 0 CSC block.
 */
typedef struct ll_ipu_csc_coefficients_t {
    uint16_t c00;           /**< C00 coefficient, 12-bit field. */
    uint16_t c01;           /**< C01 coefficient, 12-bit field. */
    uint16_t c02;           /**< C02 coefficient, 12-bit field. */
    uint16_t c10;           /**< C10 coefficient, 12-bit field. */
    uint16_t c11;           /**< C11 coefficient, 12-bit field. */
    uint16_t c12;           /**< C12 coefficient, 12-bit field. */
    uint16_t c20;           /**< C20 coefficient, 12-bit field. */
    uint16_t c21;           /**< C21 coefficient, 12-bit field. */
    uint16_t c22;           /**< C22 coefficient, 12-bit field. */
    uint8_t luma_offset;    /**< Luma offset, 8-bit field. */
    uint8_t chroma_offset;  /**< Chroma offset, 8-bit field. */
} ll_ipu_csc_coefficients_t;

/**
 * @brief Read the IPU frame control register (IPU_FM_CONTROL 0x000).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @return IPU_FM_CONTROL register value.
 */
static inline uint32_t ll_ipu_get_frame_control(const ipu_regs_t *ipux)
{
    return ipux->fm_control;
}

/**
 * @brief Check whether the IPU chip-enable bit reads as enabled (IPU_FM_CONTROL.CHIP_EN 0x000).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @return true when IPU_FM_CONTROL.IPU_CHIP_EN is set, otherwise false.
 * @note The specification states this bit reads as 1 after reset and writes
 *       have no effect.
 */
static inline bool ll_ipu_is_chip_enabled(const ipu_regs_t *ipux)
{
    return (ipux->fm_control & IPU_FM_CONTROL_CHIP_EN_MASK) != 0U;
}


/**
 * @brief Read the IPU status register (IPU_STATUS 0x004).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @return IPU_STATUS register value.
 */
static inline uint32_t ll_ipu_get_status(const ipu_regs_t *ipux)
{
    return ipux->status;
}

/**
 * @brief Read the IPU version ID from a status snapshot (IPU_STATUS.ID 0x004).
 * @param status Value returned by ll_ipu_get_status().
 * @return IPU version ID field value.
 */
static inline uint32_t ll_ipu_status_get_id(uint32_t status)
{
    return im_field_read_32(status, IPU_STATUS_ID_MASK, IPU_STATUS_ID_SHIFT);
}

/**
 * @brief Read the IPU main status field from a status snapshot (IPU_STATUS.MSTATUS 0x004).
 * @param status Value returned by ll_ipu_get_status().
 * @return IPU_STATUS.MSTATUS field value.
 */
static inline uint32_t ll_ipu_status_get_main_state(uint32_t status)
{
    return im_field_read_32(status, IPU_STATUS_MSTATUS_MASK, IPU_STATUS_MSTATUS_SHIFT);
}

/**
 * @brief Check whether a status snapshot reports IPU idle (IPU_STATUS.MSTATUS 0x004).
 * @param status Value returned by ll_ipu_get_status().
 * @return true when IPU_STATUS.MSTATUS is idle, otherwise false.
 */
static inline bool ll_ipu_status_is_idle(uint32_t status)
{
    return ll_ipu_status_get_main_state(status) == IPU_STATUS_MSTATUS_IDLE;
}

/**
 * @brief Check whether the IPU controller is idle (IPU_STATUS.MSTATUS 0x004).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @return true when IPU_STATUS.MSTATUS is idle, otherwise false.
 */
static inline bool ll_ipu_is_idle(const ipu_regs_t *ipux)
{
    return ll_ipu_status_is_idle(ipux->status);
}

/**
 * @brief Check whether a status snapshot reports a size error (IPU_STATUS.SIZE_ERR 0x004).
 * @param status Value returned by ll_ipu_get_status().
 * @return true when IPU_STATUS.SIZE_ERR is set, otherwise false.
 */
static inline bool ll_ipu_status_has_size_error(uint32_t status)
{
    return (status & IPU_STATUS_SIZE_ERR_MASK) != 0U;
}

/**
 * @brief Check whether a status snapshot reports frame output completion (IPU_STATUS.OUT_END 0x004).
 * @param status Value returned by ll_ipu_get_status().
 * @return true when IPU_STATUS.OUT_END is set, otherwise false.
 */
static inline bool ll_ipu_status_has_output_end(uint32_t status)
{
    return (status & IPU_STATUS_OUT_END_MASK) != 0U;
}

/**
 * @brief Clear the frame output-completion flag (IPU_STATUS.OUT_END 0x004).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @note OUT_END is write-1-to-clear: the helper reads IPU_STATUS first and
 *       then writes the clear value, avoiding a write-back of the read-only
 *       status fields (ID, MSTATUS) from the same register.
 */
static inline void ll_ipu_clear_output_end(ipu_regs_t *ipux)
{
    (void)ipux->status;

    ipux->status = IPU_STATUS_OUT_END_MASK;
}


/**
 * @brief Configure the output data format register (IPU_D_FMT 0x008).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param output_format Output format value, see IPU_OUTPUT_FORMAT_*.
 * @param argb_order ARGB/RGB byte order, see IPU_ARGB_ORDER_*.
 */
static inline void ll_ipu_set_output_format(ipu_regs_t *ipux,
                                            uint32_t output_format,
                                            uint32_t argb_order)
{
    uint32_t value = 0U;

    value = im_field_write_32(value, IPU_D_FMT_OUT_ARGB_ORDER_MASK,
                              IPU_D_FMT_OUT_ARGB_ORDER_SHIFT, argb_order);
    value = im_field_write_32(value, IPU_D_FMT_OUT_FMT_MASK,
                              IPU_D_FMT_OUT_FMT_SHIFT, output_format);
    ipux->data_format = value;
}

/**
 * @brief Read the output data format register (IPU_D_FMT 0x008).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @return D_FMT register value.
 */
static inline uint32_t ll_ipu_get_output_format(const ipu_regs_t *ipux)
{
    return ipux->data_format;
}


/**
 * @brief Configure background/source image addresses (IPU_Y_ADDR 0x00C, IPU_UV_ADDR 0x010).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param y_addr Y or packed-pixel source address, 8-byte aligned.
 * @param uv_addr UV source address for NV formats, 8-byte aligned.
 */
static inline void ll_ipu_set_source_addresses(ipu_regs_t *ipux,
                                               uint32_t y_addr,
                                               uint32_t uv_addr)
{
    ipux->y_addr = y_addr;
    ipux->uv_addr = uv_addr;
}

/**
 * @brief Configure ping-pong background/source image addresses (IPU_Y_ADDR_PP 0x1C0, IPU_UV_ADDR_PP 0x1C4).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param y_addr_pp Ping-pong Y or packed-pixel source address, 8-byte aligned.
 * @param uv_addr_pp Ping-pong UV source address, 8-byte aligned.
 * @note Required only in continuous frame mode.
 */
static inline void ll_ipu_set_source_ping_pong_addresses(ipu_regs_t *ipux,
                                                         uint32_t y_addr_pp,
                                                         uint32_t uv_addr_pp)
{
    ipux->y_addr_pp = y_addr_pp;
    ipux->uv_addr_pp = uv_addr_pp;
}


/**
 * @brief Configure the input frame width and height (IPU_IN_FM_GS 0x018).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param width Input width in pixels. Both fields are 16-bit wide (0..65535);
 *              the HAL accepts 4..2560 and the datasheet maximum is 1280.
 * @param height Input height in pixels. Both fields are 16-bit wide (0..65535);
 *               the HAL accepts 4..65535 and the datasheet maximum is 1280.
 * @note The HAL logs a warning when width or height exceeds the datasheet
 *       1280x1280 limit.
 */
static inline void ll_ipu_set_input_size(ipu_regs_t *ipux,
                                         uint32_t width,
                                         uint32_t height)
{
    uint32_t value = 0U;

    value = im_field_write_32(value, IPU_IN_FM_GS_WIDTH_MASK, IPU_IN_FM_GS_WIDTH_SHIFT, width);
    value = im_field_write_32(value, IPU_IN_FM_GS_HEIGHT_MASK, IPU_IN_FM_GS_HEIGHT_SHIFT, height);
    ipux->input_size = value;
}

/**
 * @brief Read the input frame geometry register (IPU_IN_FM_GS 0x018).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @return IN_FM_GS register value.
 */
static inline uint32_t ll_ipu_get_input_size(const ipu_regs_t *ipux)
{
    return ipux->input_size;
}


/**
 * @brief Configure background/source image strides (IPU_Y_STRIDE 0x01C, IPU_UV_STRIDE 0x020).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param y_stride Y or packed-pixel source stride, 8-byte aligned.
 * @param uv_stride UV source stride for NV formats, 8-byte aligned.
 */
static inline void ll_ipu_set_source_strides(ipu_regs_t *ipux,
                                             uint32_t y_stride,
                                             uint32_t uv_stride)
{
    ipux->y_stride = im_field_write_32(0U, IPU_Y_STRIDE_Y_STRIDE_MASK,
                                       IPU_Y_STRIDE_Y_STRIDE_SHIFT, y_stride);
    ipux->uv_stride = im_field_write_32(0U, IPU_UV_STRIDE_U_STRIDE_MASK,
                                        IPU_UV_STRIDE_U_STRIDE_SHIFT, uv_stride);
}


/**
 * @brief Configure output frame addresses for DMA output (IPU_OUT_ADDR 0x024, IPU_OUT_V_ADDR 0x030, IPU_UV_OUT_ADDR 0x0B4).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param out_addr Y, S, or packed-pixel output address, 8-byte aligned.
 * @param uv_out_addr UV or H output address, 8-byte aligned.
 * @param out_v_addr V output address for HSV output, 8-byte aligned.
 * @note Required only when IPU_TRIGGER.DPU_EN selects PSRAM output.
 */
static inline void ll_ipu_set_output_addresses(ipu_regs_t *ipux,
                                               uint32_t out_addr,
                                               uint32_t uv_out_addr,
                                               uint32_t out_v_addr)
{
    ipux->out_addr = out_addr;
    ipux->uv_out_addr = uv_out_addr;
    ipux->out_v_addr = out_v_addr;
}


/**
 * @brief Configure output frame strides for DMA output (IPU_OUT_STRIDE 0x02C, IPU_OUT_V_STRIDE 0x034, IPU_UV_OUT_STRIDE 0x0B8).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param out_stride Y, S, or packed-pixel output stride, 8-byte aligned.
 * @param uv_out_stride UV or H output stride, 8-byte aligned.
 * @param out_v_stride V output stride for HSV output, 8-byte aligned.
 * @note Required only when IPU_TRIGGER.DPU_EN selects PSRAM output.
 */
static inline void ll_ipu_set_output_strides(ipu_regs_t *ipux,
                                             uint32_t out_stride,
                                             uint32_t uv_out_stride,
                                             uint32_t out_v_stride)
{
    ipux->out_stride = im_field_write_32(0U, IPU_OUT_STRIDE_OUT_STRIDE_MASK,
                                         IPU_OUT_STRIDE_OUT_STRIDE_SHIFT, out_stride);
    ipux->uv_out_stride = im_field_write_32(0U, IPU_UV_OUT_STRIDE_UV_OUT_STRIDE_MASK,
                                            IPU_UV_OUT_STRIDE_UV_OUT_STRIDE_SHIFT,
                                            uv_out_stride);
    ipux->out_v_stride = im_field_write_32(0U, IPU_OUT_V_STRIDE_OUT_V_STRIDE_MASK,
                                           IPU_OUT_V_STRIDE_OUT_V_STRIDE_SHIFT, out_v_stride);
}

/**
 * @brief Read the output Y/S/packed-pixel stride register (IPU_OUT_STRIDE 0x02C).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @return OUT_STRIDE register value.
 */
static inline uint32_t ll_ipu_get_output_stride(const ipu_regs_t *ipux)
{
    return ipux->out_stride;
}

/**
 * @brief Read the output UV/H stride register (IPU_UV_OUT_STRIDE 0x0B8).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @return UV_OUT_STRIDE register value.
 */
static inline uint32_t ll_ipu_get_uv_output_stride(const ipu_regs_t *ipux)
{
    return ipux->uv_out_stride;
}

/**
 * @brief Read the output V stride register (IPU_OUT_V_STRIDE 0x034).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @return OUT_V_STRIDE register value.
 */
static inline uint32_t ll_ipu_get_output_v_stride(const ipu_regs_t *ipux)
{
    return ipux->out_v_stride;
}


/**
 * @brief Mark selected shadowed IPU registers as ready for the next frame (IPU_REG_CTRL 0x064).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param ready_mask Combination of IPU_REG_CTRL_*_RY_MASK bits.
 * @note Hardware samples and clears this register at each frame start.
 */
static inline void ll_ipu_set_ready_mask(ipu_regs_t *ipux, uint32_t ready_mask)
{
    ipux->reg_ctrl = ready_mask & IPU_REG_CTRL_READY_MASK;
}

/**
 * @brief Add selected ready bits without clearing existing ready bits (IPU_REG_CTRL 0x064).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param ready_mask Combination of IPU_REG_CTRL_*_RY_MASK bits.
 */
static inline void ll_ipu_enable_ready_mask(ipu_regs_t *ipux, uint32_t ready_mask)
{
    ipux->reg_ctrl |= ready_mask & IPU_REG_CTRL_READY_MASK;
}

/**
 * @brief Read the register reconfiguration ready mask (IPU_REG_CTRL 0x064).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @return IPU_REG_CTRL ready bits.
 */
static inline uint32_t ll_ipu_get_ready_mask(const ipu_regs_t *ipux)
{
    return ipux->reg_ctrl & IPU_REG_CTRL_READY_MASK;
}


/**
 * @brief Configure frame refresh mode, output route, and debug signal source (IPU_TRIGGER 0x074).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param refresh_mode Frame mode, see IPU_REFRESH_MODE_*.
 * @param output_route Output route, see IPU_OUTPUT_ROUTE_*.
 * @param debug_select Debug signal source, see IPU_DEBUG_SELECT_*.
 * @note Preserves RUN while updating the configuration fields. The STOP and
 *       RESET command bits are not replayed.
 */
static inline void ll_ipu_set_trigger_config(ipu_regs_t *ipux,
                                             uint32_t refresh_mode,
                                             uint32_t output_route,
                                             uint32_t debug_select)
{
    uint32_t value = ipux->trigger & IPU_TRIGGER_RUN_MASK;

    value = im_field_write_32(value, IPU_TRIGGER_DEBUG_SEL_MASK,
                              IPU_TRIGGER_DEBUG_SEL_SHIFT, debug_select);
    value = im_field_write_32(value, IPU_TRIGGER_REFRESH_MODE_MASK,
                              IPU_TRIGGER_REFRESH_MODE_SHIFT, refresh_mode);
    value = im_field_write_32(value, IPU_TRIGGER_DPU_EN_MASK,
                              IPU_TRIGGER_DPU_EN_SHIFT, output_route);
    ipux->trigger = value & (IPU_TRIGGER_CONFIG_MASK | IPU_TRIGGER_RUN_MASK);
}

/**
 * @brief Read the trigger register (IPU_TRIGGER 0x074).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @return IPU_TRIGGER register value.
 */
static inline uint32_t ll_ipu_get_trigger(const ipu_regs_t *ipux)
{
    return ipux->trigger;
}

/**
 * @brief Start IPU processing with the current ready configuration (IPU_TRIGGER.RUN 0x074).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @note For continuous frame mode, STOP must be used to close the data stream.
 */
static inline void ll_ipu_start(ipu_regs_t *ipux)
{
    ipux->trigger = (ipux->trigger & IPU_TRIGGER_CONFIG_MASK) |
                    IPU_TRIGGER_RUN_MASK;
}

/**
 * @brief Request IPU to stop at a safe state (IPU_TRIGGER.STOP 0x074).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @note Clears REFRESH_MODE then sets STOP (measured: needed to close the
 *       stream cleanly on this FPGA build). REFRESH_MODE is sticky, so the
 *       caller must re-issue the config before the next start; the caller
 *       should wait for ll_ipu_is_idle().
 */
static inline void ll_ipu_stop(ipu_regs_t *ipux)
{
    ipux->trigger =
        (ipux->trigger & (IPU_TRIGGER_CONFIG_MASK & ~IPU_TRIGGER_REFRESH_MODE_MASK)) |
        IPU_TRIGGER_STOP_MASK;
}

/**
 * @brief Trigger an IPU reset (IPU_TRIGGER.RESET 0x074).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @note The specification requires the IPU to be idle before reset.
 */
static inline void ll_ipu_reset(ipu_regs_t *ipux)
{
    ipux->trigger = (ipux->trigger & IPU_TRIGGER_CONFIG_MASK) |
                    IPU_TRIGGER_RESET_MASK;
}


/**
 * @brief Enable IPU output-end interrupt generation (IPU_GLB_CTRL.IRQ_EN 0x07C).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 */
static inline void ll_ipu_interrupt_enable(ipu_regs_t *ipux)
{
    ipux->global_ctrl |= IPU_GLB_CTRL_IRQ_EN_MASK;
}

/**
 * @brief Disable IPU output-end interrupt generation (IPU_GLB_CTRL.IRQ_EN 0x07C).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 */
static inline void ll_ipu_interrupt_disable(ipu_regs_t *ipux)
{
    ipux->global_ctrl &= ~IPU_GLB_CTRL_IRQ_EN_MASK;
}

/**
 * @brief Check whether IPU interrupt generation is enabled (IPU_GLB_CTRL.IRQ_EN 0x07C).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @return true when GLB_CTRL.IRQ_EN is set, otherwise false.
 */
static inline bool ll_ipu_is_interrupt_enabled(const ipu_regs_t *ipux)
{
    return (ipux->global_ctrl & IPU_GLB_CTRL_IRQ_EN_MASK) != 0U;
}


/**
 * @brief Configure OSD channel 0 source addresses (IPU_OSD_IN_CH0_Y_ADDR 0x0BC, IPU_OSD_IN_CH0_UV_ADDR 0x0C4).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param y_addr Y or packed-pixel source address, 8-byte aligned.
 * @param uv_addr UV source address for NV formats, 8-byte aligned.
 */
static inline void ll_ipu_set_osd_ch0_addresses(ipu_regs_t *ipux,
                                                uint32_t y_addr,
                                                uint32_t uv_addr)
{
    ipux->osd_ch0_y_addr = y_addr;
    ipux->osd_ch0_uv_addr = uv_addr;
}

/**
 * @brief Configure ping-pong OSD channel 0 source addresses (IPU_OSD_IN_CH0_Y_ADDR_PP 0x1C8, IPU_OSD_IN_CH0_UV_ADDR_PP 0x1CC).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param y_addr_pp Ping-pong Y or packed-pixel source address, 8-byte aligned.
 * @param uv_addr_pp Ping-pong UV source address, 8-byte aligned.
 * @note Required only in continuous frame mode.
 */
static inline void ll_ipu_set_osd_ch0_ping_pong_addresses(ipu_regs_t *ipux,
                                                          uint32_t y_addr_pp,
                                                          uint32_t uv_addr_pp)
{
    ipux->osd_ch0_y_addr_pp = y_addr_pp;
    ipux->osd_ch0_uv_addr_pp = uv_addr_pp;
}


/**
 * @brief Configure OSD channel 0 source strides (IPU_OSD_IN_CH0_Y_STRIDE 0x0C0, IPU_OSD_IN_CH0_UV_STRIDE 0x0C8).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param y_stride Y or packed-pixel source stride, 8-byte aligned.
 * @param uv_stride UV source stride for NV formats, 8-byte aligned.
 */
static inline void ll_ipu_set_osd_ch0_strides(ipu_regs_t *ipux,
                                              uint32_t y_stride,
                                              uint32_t uv_stride)
{
    ipux->osd_ch0_y_stride = (y_stride << IPU_OSD_CH0_Y_STRIDE_SHIFT) &
                             IPU_OSD_CH0_Y_STRIDE_MASK;
    ipux->osd_ch0_uv_stride = (uv_stride << IPU_OSD_CH0_UV_STRIDE_SHIFT) &
                              IPU_OSD_CH0_UV_STRIDE_MASK;
}


/**
 * @brief Configure OSD channel 0 width and height fields (IPU_OSD_CH0_GS 0x0FC).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param width OSD_CH0_FM_W field value. Use line pixel count for NV12, NV21,
 *              and 2-bit mode; use pixel count multiplied by 4 for
 *              ARGB8888/RGB888 and by 2 for ARGB1555.
 * @param height OSD_CH0_FM_H field value, the channel 0 OSD frame height.
 * @note The channel 0 layer may be equal to the background size, but must not
 *       exceed it. Its position plus width/height must also stay inside the
 *       background image.
 */
static inline void ll_ipu_set_osd_ch0_size(ipu_regs_t *ipux,
                                           uint32_t width,
                                           uint32_t height)
{
    uint32_t value = 0U;

    value = im_field_write_32(value, IPU_OSD_CH0_GS_WIDTH_MASK,
                              IPU_OSD_CH0_GS_WIDTH_SHIFT, width);
    value = im_field_write_32(value, IPU_OSD_CH0_GS_HEIGHT_MASK,
                              IPU_OSD_CH0_GS_HEIGHT_SHIFT, height);
    ipux->osd_ch0_size = value;
}


/**
 * @brief Configure OSD channel 0 position in the background image (IPU_OSD_CH0_POS 0x10C).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param x_pos X start position in pixels.
 * @param y_pos Y start position in pixels.
 */
static inline void ll_ipu_set_osd_ch0_position(ipu_regs_t *ipux,
                                               uint32_t x_pos,
                                               uint32_t y_pos)
{
    uint32_t value = 0U;

    value = im_field_write_32(value, IPU_OSD_CH0_POS_X_MASK, IPU_OSD_CH0_POS_X_SHIFT, x_pos);
    value = im_field_write_32(value, IPU_OSD_CH0_POS_Y_MASK, IPU_OSD_CH0_POS_Y_SHIFT, y_pos);
    ipux->osd_ch0_pos = value;
}


/**
 * @brief Write the raw OSD channel 0 parameter register (IPU_OSD_CH0_PARA 0x11C).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param parameter OSD_CH0_PARA value.
 */
static inline void ll_ipu_set_osd_ch0_parameter(ipu_regs_t *ipux, uint32_t parameter)
{
    ipux->osd_ch0_para = parameter & IPU_OSD_CH0_PARA_VALID_MASK;
}

/**
 * @brief Read the OSD channel 0 parameter register (IPU_OSD_CH0_PARA 0x11C).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @return OSD_CH0_PARA register value.
 */
static inline uint32_t ll_ipu_get_osd_ch0_parameter(const ipu_regs_t *ipux)
{
    return ipux->osd_ch0_para;
}

/**
 * @brief Set the OSD channel 0 mask ARGB/AYUV value (IPU_OSD_CH0_BAK_ARGB 0x130).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param argb_value ARGB value for RGB background formats, AYUV for NV formats.
 */
static inline void ll_ipu_set_osd_ch0_mask_color(ipu_regs_t *ipux, uint32_t argb_value)
{
    ipux->osd_ch0_bak_argb = argb_value;
}


/**
 * @brief Write the raw OSD background parameter register (IPU_OSD_CH_BK_PARA 0x12C).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param parameter OSD_CH_BK_PARA value.
 */
static inline void ll_ipu_set_osd_background_parameter(ipu_regs_t *ipux,
                                                       uint32_t parameter)
{
    ipux->osd_ch_bk_para = parameter & IPU_OSD_CH_BK_PARA_VALID_MASK;
}

/**
 * @brief Read the OSD background parameter register (IPU_OSD_CH_BK_PARA 0x12C).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @return OSD_CH_BK_PARA register value.
 */
static inline uint32_t ll_ipu_get_osd_background_parameter(const ipu_regs_t *ipux)
{
    return ipux->osd_ch_bk_para;
}

/**
 * @brief Set the OSD background mask AYUV value (IPU_OSD_CH_B_BAK_ARGB 0x140).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param ayuv_value AYUV mask value.
 * @note OSD_CH_B_BAK_ARGB uses AYUV data order when CH_BK_MASK_EN is set.
 */
static inline void ll_ipu_set_osd_background_mask_color(ipu_regs_t *ipux,
                                                       uint32_t ayuv_value)
{
    ipux->osd_ch_b_bak_argb = ayuv_value;
}


/**
 * @brief Set the OSD channel 0 padding ARGB/AYUV value (IPU_OSD_LAY_PADDING_ARGB 0x1B0).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param argb_value ARGB value for RGB background formats, AYUV for YUV formats.
 */
static inline void ll_ipu_set_osd_padding_color(ipu_regs_t *ipux, uint32_t argb_value)
{
    ipux->osd_lay_padding_argb = argb_value;
}


/**
 * @brief Configure all channel 0 CSC coefficients and offsets (IPU_CH0_CSC_C0..C4_COEF/OFSET 0x148-0x15C).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param coefficients CSC coefficient set; must not be NULL.
 * @note OSD mode uses these registers for channel 0 RGB/YUV conversion. CSC
 *       mode shares the same hardware block for background image conversion.
 */
static inline void ll_ipu_set_csc_coefficients(ipu_regs_t *ipux,
                                               const ll_ipu_csc_coefficients_t *coefficients)
{
    uint32_t value;

    value = im_field_write_32(0U, IPU_CH0_CSC_C0_C01_MASK, IPU_CH0_CSC_C0_C01_SHIFT,
                              (uint32_t)coefficients->c01);
    value = im_field_write_32(value, IPU_CH0_CSC_C0_C00_MASK, IPU_CH0_CSC_C0_C00_SHIFT,
                              (uint32_t)coefficients->c00);
    ipux->ch0_csc_c0_coef = value;

    value = im_field_write_32(0U, IPU_CH0_CSC_C1_C10_MASK, IPU_CH0_CSC_C1_C10_SHIFT,
                              (uint32_t)coefficients->c10);
    value = im_field_write_32(value, IPU_CH0_CSC_C1_C02_MASK, IPU_CH0_CSC_C1_C02_SHIFT,
                              (uint32_t)coefficients->c02);
    ipux->ch0_csc_c1_coef = value;

    value = im_field_write_32(0U, IPU_CH0_CSC_C2_C12_MASK, IPU_CH0_CSC_C2_C12_SHIFT,
                              (uint32_t)coefficients->c12);
    value = im_field_write_32(value, IPU_CH0_CSC_C2_C11_MASK, IPU_CH0_CSC_C2_C11_SHIFT,
                              (uint32_t)coefficients->c11);
    ipux->ch0_csc_c2_coef = value;

    value = im_field_write_32(0U, IPU_CH0_CSC_C3_C21_MASK, IPU_CH0_CSC_C3_C21_SHIFT,
                              (uint32_t)coefficients->c21);
    value = im_field_write_32(value, IPU_CH0_CSC_C3_C20_MASK, IPU_CH0_CSC_C3_C20_SHIFT,
                              (uint32_t)coefficients->c20);
    ipux->ch0_csc_c3_coef = value;

    ipux->ch0_csc_c4_coef = im_field_write_32(0U, IPU_CH0_CSC_C4_C22_MASK,
                                              IPU_CH0_CSC_C4_C22_SHIFT,
                                              (uint32_t)coefficients->c22);

    value = im_field_write_32(0U, IPU_CH0_CSC_OFFSET_CHROMA_MASK,
                              IPU_CH0_CSC_OFFSET_CHROMA_SHIFT,
                              (uint32_t)coefficients->chroma_offset);
    value = im_field_write_32(value, IPU_CH0_CSC_OFFSET_LUMA_MASK,
                              IPU_CH0_CSC_OFFSET_LUMA_SHIFT,
                              (uint32_t)coefficients->luma_offset);
    ipux->ch0_csc_offset_para = value;
}


/**
 * @brief Configure read arbiter mode and channel priorities (IPU_RD_ARB_CTL 0x1A8).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param mode Arbiter mode, see IPU_READ_ARBITER_MODE_*.
 * @param ch0_priority Channel 0 priority, see IPU_READ_ARBITER_PRIORITY_*.
 * @param ch1_priority Channel 1 priority, see IPU_READ_ARBITER_PRIORITY_*.
 * @note In fixed-priority mode the two priority values must be unique.
 */
static inline void ll_ipu_set_read_arbiter(ipu_regs_t *ipux,
                                           uint32_t mode,
                                           uint32_t ch0_priority,
                                           uint32_t ch1_priority)
{
    uint32_t value = 0U;

    value = im_field_write_32(value, IPU_RD_ARB_CTL_CH1_PRIO_MASK,
                              IPU_RD_ARB_CTL_CH1_PRIO_SHIFT, ch1_priority);
    value = im_field_write_32(value, IPU_RD_ARB_CTL_CH0_PRIO_MASK,
                              IPU_RD_ARB_CTL_CH0_PRIO_SHIFT, ch0_priority);
    value = im_field_write_32(value, IPU_RD_ARB_CTL_ARB_MODE_MASK,
                              IPU_RD_ARB_CTL_ARB_MODE_SHIFT, mode);
    ipux->rd_arb_ctl = value;
}


/**
 * @brief Read the cycle count for the most recent frame (IPU_CYC_NUM_ONE_FRA 0x1AC).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @return Cycle count for processing one frame.
 */
static inline uint32_t ll_ipu_get_frame_cycle_count(const ipu_regs_t *ipux)
{
    return ipux->cyc_num_one_fra;
}


/**
 * @brief Read the selected debug signal snapshot (IPU_DEBUG_INFO_SIGNALS 0x1B4).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @return DEBUG_INFO_SIGNALS register value.
 */
static inline uint32_t ll_ipu_get_debug_info(const ipu_regs_t *ipux)
{
    return ipux->debug_info_signals;
}


/**
 * @brief Write continuous-mode buffer ready state bits (IPU_BUFF_STATE 0x1D0).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param buffer_state Combination of IPU_BUFF_STATE_*_STATE_MASK bits.
 * @note Software owns this register in continuous frame mode.
 */
static inline void ll_ipu_set_buffer_state(ipu_regs_t *ipux, uint32_t buffer_state)
{
    ipux->buffer_state = buffer_state & IPU_BUFF_STATE_READY_MASK;
}

/**
 * @brief Mark selected continuous-mode buffers ready (IPU_BUFF_STATE 0x1D0).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param buffer_mask Combination of IPU_BUFF_STATE_*_STATE_MASK bits.
 */
static inline void ll_ipu_enable_buffer_state(ipu_regs_t *ipux, uint32_t buffer_mask)
{
    ipux->buffer_state = (ipux->buffer_state | buffer_mask) &
                         IPU_BUFF_STATE_READY_MASK;
}

/**
 * @brief Mark selected continuous-mode buffers not ready (IPU_BUFF_STATE 0x1D0).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param buffer_mask Combination of IPU_BUFF_STATE_*_STATE_MASK bits.
 */
static inline void ll_ipu_disable_buffer_state(ipu_regs_t *ipux, uint32_t buffer_mask)
{
    ipux->buffer_state &= ~(buffer_mask & IPU_BUFF_STATE_READY_MASK);
}

/**
 * @brief Read continuous-mode buffer ready state bits (IPU_BUFF_STATE 0x1D0).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @return BUFF_STATE ready bits.
 */
static inline uint32_t ll_ipu_get_buffer_state(const ipu_regs_t *ipux)
{
    return ipux->buffer_state & IPU_BUFF_STATE_READY_MASK;
}


/**
 * @brief Write the raw 2-bit mode value selected when a data bit is 1 (IPU_2BIT_BIT_1 0x1F4).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param value 2BIT_BIT_1 register value.
 */
static inline void ll_ipu_write_2bit_one_value(ipu_regs_t *ipux, uint32_t value)
{
    ipux->two_bit_bit_1 = value & (IPU_2BIT_ALPHA_MASK | IPU_2BIT_COLOR_MASK);
}

/**
 * @brief Read the 2-bit mode value selected when a data bit is 1 (IPU_2BIT_BIT_1 0x1F4).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @return 2BIT_BIT_1 register value.
 */
static inline uint32_t ll_ipu_get_2bit_one_value(const ipu_regs_t *ipux)
{
    return ipux->two_bit_bit_1;
}


/**
 * @brief Write the raw 2-bit mode value selected when a data bit is 0 (IPU_2BIT_BIT_0 0x1F8).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param value 2BIT_BIT_0 register value.
 */
static inline void ll_ipu_write_2bit_zero_value(ipu_regs_t *ipux, uint32_t value)
{
    ipux->two_bit_bit_0 = value & (IPU_2BIT_ALPHA_MASK | IPU_2BIT_COLOR_MASK);
}

/**
 * @brief Read the 2-bit mode value selected when a data bit is 0 (IPU_2BIT_BIT_0 0x1F8).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @return 2BIT_BIT_0 register value.
 */
static inline uint32_t ll_ipu_get_2bit_zero_value(const ipu_regs_t *ipux)
{
    return ipux->two_bit_bit_0;
}


/**
 * @brief Write the raw 2-bit mask register (IPU_2BIT_MASK 0x1FC).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @param mask 2BIT_MASK register value.
 */
static inline void ll_ipu_write_2bit_mask(ipu_regs_t *ipux, uint32_t mask)
{
    ipux->two_bit_mask = mask & IPU_2BIT_MASK_MASK;
}

/**
 * @brief Read the 2-bit mask register (IPU_2BIT_MASK 0x1FC).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @return 2BIT_MASK register value.
 */
static inline uint32_t ll_ipu_get_2bit_mask(const ipu_regs_t *ipux)
{
    return ipux->two_bit_mask & IPU_2BIT_MASK_MASK;
}

/**
 * @brief Check whether 2-bit masking is enabled (IPU_2BIT_MASK 0x1FC).
 * @param ipux Valid IPU register block pointer; must not be NULL.
 * @return true when 2BIT_MASK.MASK_EN is set, otherwise false.
 */
static inline bool ll_ipu_is_2bit_mask_enabled(const ipu_regs_t *ipux)
{
    return (ipux->two_bit_mask & IPU_2BIT_MASK_MASK) != 0U;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_IPU_H */
