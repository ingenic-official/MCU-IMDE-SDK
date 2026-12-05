/**
 * @file ll_isp_ipc.h
 * @brief Inline low-level helpers for the G32S10 IPC block.
 * @note LL APIs do not validate parameters. The caller must pass a valid
 *       isp_regs_t instance and values within the ranges documented in each
 *       parameter description.
 */
#ifndef LL_ISP_IPC_H
#define LL_ISP_IPC_H

#include "isp_regs.h"
#include "im_field.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Read the IPC software version register.
 * @param ispx ISP register block pointer.
 * @return IPC software version register value.
 */
static inline uint32_t ll_isp_ipc_read_soft_version(const isp_regs_t *ispx)
{
    return ispx->ipc.soft_version;
}

/**
 * @brief Read the IPC hardware version register.
 * @param ispx ISP register block pointer.
 * @return IPC hardware version register value.
 */
static inline uint32_t ll_isp_ipc_read_hard_version(const isp_regs_t *ispx)
{
    return ispx->ipc.hard_version;
}

/**
 * @brief Trigger IPC to receive one complete frame.
 * @param ispx ISP register block pointer.
 * @note Call this after all module parameters are configured. Setting
 *       TRIGE.TRIGGER lets IPC start receiving data from the frame header.
 */
static inline void ll_isp_ipc_trigger(isp_regs_t *ispx)
{
    ispx->ipc.trige |= LL_ISP_IPC_TRIGGER_MASK;
}

/**
 * @brief Check whether an IPC trigger request is still latched.
 * @param ispx ISP register block pointer.
 * @return true when TRIGE.TRIGGER is set, otherwise false.
 * @note Reading back 1 after configuration indicates that multiple trigger
 *       requests have occurred and software must handle the condition.
 */
static inline bool ll_isp_ipc_is_trigger_requested(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ipc.trige,
                            LL_ISP_IPC_TRIGGER_MASK,
                            LL_ISP_IPC_TRIGGER_SHIFT) != 0U;
}

/**
 * @brief Program the number of IPC output channels.
 * @param ispx ISP register block pointer.
 * @param number OUT_NUM field value, 0 through 31.
 * @note The specification notes that configuring 0 is the common single-path
 *       setting.
 */
static inline void ll_isp_ipc_set_output_number(isp_regs_t *ispx, uint32_t number)
{
    ispx->ipc.out_num = im_field_write_32(ispx->ipc.out_num,
                                          LL_ISP_IPC_OUT_NUM_MASK,
                                          LL_ISP_IPC_OUT_NUM_SHIFT,
                                          number);
}

/**
 * @brief Read the configured IPC output-channel count.
 * @param ispx ISP register block pointer.
 * @return OUT_NUM field value, 0 through 31.
 */
static inline uint32_t ll_isp_ipc_get_output_number(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ipc.out_num,
                            LL_ISP_IPC_OUT_NUM_MASK,
                            LL_ISP_IPC_OUT_NUM_SHIFT);
}

/**
 * @brief Program the raw IPC output-channel mapping bitmap.
 * @param ispx ISP register block pointer.
 * @param map Raw OUT_MAP register value.
 * @note The specification notes that configuring 0 is the common single-path
 *       setting.
 */
static inline void ll_isp_ipc_set_output_map(isp_regs_t *ispx, uint32_t map)
{
    ispx->ipc.out_map = map;
}

/**
 * @brief Read the raw IPC output-channel mapping bitmap.
 * @param ispx ISP register block pointer.
 * @return Raw OUT_MAP register value.
 */
static inline uint32_t ll_isp_ipc_get_output_map(const isp_regs_t *ispx)
{
    return ispx->ipc.out_map;
}

/**
 * @brief Enable automatic restart after IPC overflow.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_ipc_enable_overflow_restart(isp_regs_t *ispx)
{
    ispx->ipc.restart |= LL_ISP_IPC_OVERFLOW_RESTART_MASK;
}

/**
 * @brief Disable automatic restart after IPC overflow.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_ipc_disable_overflow_restart(isp_regs_t *ispx)
{
    ispx->ipc.restart &= ~LL_ISP_IPC_OVERFLOW_RESTART_MASK;
}

/**
 * @brief Check whether automatic restart after IPC overflow is enabled.
 * @param ispx ISP register block pointer.
 * @return true when RESTART.OVERFLOW_RESTART is set, otherwise false.
 */
static inline bool ll_isp_ipc_is_overflow_restart_enabled(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ipc.restart,
                            LL_ISP_IPC_OVERFLOW_RESTART_MASK,
                            LL_ISP_IPC_OVERFLOW_RESTART_SHIFT) != 0U;
}

/**
 * @brief Enable automatic restart after IPC size error.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_ipc_enable_size_error_restart(isp_regs_t *ispx)
{
    ispx->ipc.restart |= LL_ISP_IPC_SIZE_ERR_RESTART_MASK;
}

/**
 * @brief Disable automatic restart after IPC size error.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_ipc_disable_size_error_restart(isp_regs_t *ispx)
{
    ispx->ipc.restart &= ~LL_ISP_IPC_SIZE_ERR_RESTART_MASK;
}

/**
 * @brief Check whether automatic restart after IPC size error is enabled.
 * @param ispx ISP register block pointer.
 * @return true when RESTART.SIZE_ERR_RESTART is set, otherwise false.
 */
static inline bool ll_isp_ipc_is_size_error_restart_enabled(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ipc.restart,
                            LL_ISP_IPC_SIZE_ERR_RESTART_MASK,
                            LL_ISP_IPC_SIZE_ERR_RESTART_SHIFT) != 0U;
}

/**
 * @brief Program the IPC trigger mode.
 * @param ispx ISP register block pointer.
 * @param mode TRIGGER_MODE value: 0 for normal trigger behavior, 1 to stop
 *        automatically after receiving one frame.
 */
static inline void ll_isp_ipc_set_trigger_mode(isp_regs_t *ispx, uint8_t mode)
{
    ispx->ipc.trige_sel = im_field_write_32(ispx->ipc.trige_sel,
                                            LL_ISP_IPC_TRIGGER_MODE_MASK,
                                            LL_ISP_IPC_TRIGGER_MODE_SHIFT,
                                            mode);
}

/**
 * @brief Read the IPC trigger mode.
 * @param ispx ISP register block pointer.
 * @return TRIGGER_MODE value: 0 for normal trigger behavior, 1 to stop
 *         automatically after receiving one frame.
 */
static inline uint32_t ll_isp_ipc_get_trigger_mode(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ipc.trige_sel,
                            LL_ISP_IPC_TRIGGER_MODE_MASK,
                            LL_ISP_IPC_TRIGGER_MODE_SHIFT);
}

/**
 * @brief Configure channel 0 virtual channel 0 startup after TRIGE.
 * @param ispx ISP register block pointer.
 * @param select CH0_TRIGGER_SEL value: 0 does not start IPC; other values
 *        start IPC immediately after configuring TRIGE.
 */
static inline void ll_isp_ipc_set_channel0_trigger_select(isp_regs_t *ispx, uint8_t select)
{
    ispx->ipc.trige_sel = im_field_write_32(ispx->ipc.trige_sel,
                                            LL_ISP_IPC_CH0_TRIGGER_SEL_MASK,
                                            LL_ISP_IPC_CH0_TRIGGER_SEL_SHIFT,
                                            select);
}

/**
 * @brief Read the channel-0 virtual-channel-0 trigger selection.
 * @param ispx ISP register block pointer.
 * @return CH0_TRIGGER_SEL field value, 0 through 7.
 */
static inline uint32_t ll_isp_ipc_get_channel0_trigger_select(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ipc.trige_sel,
                            LL_ISP_IPC_CH0_TRIGGER_SEL_MASK,
                            LL_ISP_IPC_CH0_TRIGGER_SEL_SHIFT);
}

/**
 * @brief Program the Y output offset field.
 * @param ispx ISP register block pointer.
 * @param offset Raw Y_OFFSET field value, 0 through 0x1FF.
 * @note Hardware adds this field to output Y data and clips the result to
 *       0..255.
 */
static inline void ll_isp_ipc_set_y_offset(isp_regs_t *ispx, uint32_t offset)
{
    ispx->ipc.offset = im_field_write_32(ispx->ipc.offset,
                                         LL_ISP_IPC_Y_OFFSET_MASK,
                                         LL_ISP_IPC_Y_OFFSET_SHIFT,
                                         offset);
}

/**
 * @brief Read the Y output offset field.
 * @param ispx ISP register block pointer.
 * @return Raw Y_OFFSET field value, 0 through 0x1FF.
 */
static inline uint32_t ll_isp_ipc_get_y_offset(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ipc.offset,
                            LL_ISP_IPC_Y_OFFSET_MASK,
                            LL_ISP_IPC_Y_OFFSET_SHIFT);
}

/**
 * @brief Program the UV output offset field.
 * @param ispx ISP register block pointer.
 * @param offset Raw UV_OFFSET field value, 0 through 0x1FF.
 * @note Hardware adds this field to output UV data and clips the result to
 *       0..255.
 */
static inline void ll_isp_ipc_set_uv_offset(isp_regs_t *ispx, uint32_t offset)
{
    ispx->ipc.offset = im_field_write_32(ispx->ipc.offset,
                                         LL_ISP_IPC_UV_OFFSET_MASK,
                                         LL_ISP_IPC_UV_OFFSET_SHIFT,
                                         offset);
}

/**
 * @brief Read the UV output offset field.
 * @param ispx ISP register block pointer.
 * @return Raw UV_OFFSET field value, 0 through 0x1FF.
 */
static inline uint32_t ll_isp_ipc_get_uv_offset(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ipc.offset,
                            LL_ISP_IPC_UV_OFFSET_MASK,
                            LL_ISP_IPC_UV_OFFSET_SHIFT);
}

#ifdef __cplusplus
}
#endif

#endif /* LL_ISP_IPC_H */
