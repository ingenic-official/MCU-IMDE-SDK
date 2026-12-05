/**
 * @file ll_isp_dmsc.h
 * @brief Inline low-level helpers for the G32S10 DMSC block.
 * @note LL APIs do not validate parameters. The caller must pass a valid
 *       isp_regs_t instance and register-encoded values within field range.
 */
#ifndef LL_ISP_DMSC_H
#define LL_ISP_DMSC_H

#include "isp_regs.h"
#include "im_field.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Read DMSC software version register.
 * @param ispx ISP register block pointer.
 * @return DMSC software version register value.
 */
static inline uint32_t ll_isp_dmsc_read_soft_version(const isp_regs_t *ispx)
{
    return ispx->dmsc.soft_version;
}

/**
 * @brief Read DMSC hardware version register.
 * @param ispx ISP register block pointer.
 * @return DMSC hardware version register value.
 */
static inline uint32_t ll_isp_dmsc_read_hard_version(const isp_regs_t *ispx)
{
    return ispx->dmsc.hard_version;
}

/**
 * @brief Program DMSC output interpolation option.
 * @param ispx ISP register block pointer.
 * @param option OUT_OPT value, 0 through 3: 1 selects 2x2 RGB interpolation,
 *        while 0 and other non-1 values select 3x3 interpolation.
 */
static inline void ll_isp_dmsc_set_output_option(isp_regs_t *ispx, uint8_t option)
{
    ispx->dmsc.out_opt = im_field_write_32(ispx->dmsc.out_opt,
                                           LL_ISP_DMSC_OUT_OPT_MASK,
                                           LL_ISP_DMSC_OUT_OPT_SHIFT,
                                           option);
}

/**
 * @brief Get DMSC output interpolation option.
 * @param ispx ISP register block pointer.
 * @return OUT_OPT field value, 0 through 3: 1 selects 2x2 RGB interpolation,
 *         while 0 and other non-1 values select 3x3 interpolation.
 */
static inline uint32_t ll_isp_dmsc_get_output_option(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.out_opt,
                            LL_ISP_DMSC_OUT_OPT_MASK,
                            LL_ISP_DMSC_OUT_OPT_SHIFT);
}

/**
 * @brief Program DMSC input mode field.
 * @param ispx ISP register block pointer.
 * @param mode INPUT_MODE field value, 0 or 1.
 * @note The DMSC block only supports RAW10 input globally.
 */
static inline void ll_isp_dmsc_set_input_mode(isp_regs_t *ispx, uint8_t mode)
{
    ispx->dmsc.in_mode = im_field_write_32(ispx->dmsc.in_mode,
                                           LL_ISP_DMSC_INPUT_MODE_MASK,
                                           LL_ISP_DMSC_INPUT_MODE_SHIFT,
                                           mode);
}

/**
 * @brief Get DMSC input mode field.
 * @param ispx ISP register block pointer.
 * @return INPUT_MODE field value, 0 or 1.
 * @note The DMSC block only supports RAW10 input globally.
 */
static inline uint32_t ll_isp_dmsc_get_input_mode(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.in_mode,
                            LL_ISP_DMSC_INPUT_MODE_MASK,
                            LL_ISP_DMSC_INPUT_MODE_SHIFT);
}

/**
 * @brief Program DMSC UV resolution mode field.
 * @param ispx ISP register block pointer.
 * @param mode RESMODE_UV field value, 0 through 7.
 */
static inline void ll_isp_dmsc_set_uv_resolution_mode(isp_regs_t *ispx, uint8_t mode)
{
    ispx->dmsc.in_mode = im_field_write_32(ispx->dmsc.in_mode,
                                           LL_ISP_DMSC_RESMODE_UV_MASK,
                                           LL_ISP_DMSC_RESMODE_UV_SHIFT,
                                           mode);
}

/**
 * @brief Get DMSC UV resolution mode field.
 * @param ispx ISP register block pointer.
 * @return RESMODE_UV field value, 0 through 7.
 */
static inline uint32_t ll_isp_dmsc_get_uv_resolution_mode(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.in_mode,
                            LL_ISP_DMSC_RESMODE_UV_MASK,
                            LL_ISP_DMSC_RESMODE_UV_SHIFT);
}

/**
 * @brief Program DMSC R-channel offset field.
 * @param ispx ISP register block pointer.
 * @param offset R_OFFSET field value, 0 through 0x1FF.
 */
static inline void ll_isp_dmsc_set_r_offset(isp_regs_t *ispx, uint32_t offset)
{
    ispx->dmsc.in_mode = im_field_write_32(ispx->dmsc.in_mode,
                                           LL_ISP_DMSC_R_OFFSET_MASK,
                                           LL_ISP_DMSC_R_OFFSET_SHIFT,
                                           offset);
}

/**
 * @brief Get DMSC R-channel offset field.
 * @param ispx ISP register block pointer.
 * @return R_OFFSET field value, 0 through 0x1FF.
 */
static inline uint32_t ll_isp_dmsc_get_r_offset(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.in_mode,
                            LL_ISP_DMSC_R_OFFSET_MASK,
                            LL_ISP_DMSC_R_OFFSET_SHIFT);
}

/**
 * @brief Program DMSC G-channel offset field.
 * @param ispx ISP register block pointer.
 * @param offset G_OFFSET field value, 0 through 0x1FF.
 */
static inline void ll_isp_dmsc_set_g_offset(isp_regs_t *ispx, uint32_t offset)
{
    ispx->dmsc.sub = im_field_write_32(ispx->dmsc.sub,
                                       LL_ISP_DMSC_G_OFFSET_MASK,
                                       LL_ISP_DMSC_G_OFFSET_SHIFT,
                                       offset);
}

/**
 * @brief Get DMSC G-channel offset field.
 * @param ispx ISP register block pointer.
 * @return G_OFFSET field value, 0 through 0x1FF.
 */
static inline uint32_t ll_isp_dmsc_get_g_offset(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.sub,
                            LL_ISP_DMSC_G_OFFSET_MASK,
                            LL_ISP_DMSC_G_OFFSET_SHIFT);
}

/**
 * @brief Program DMSC B-channel offset field.
 * @param ispx ISP register block pointer.
 * @param offset B_OFFSET field value, 0 through 0x1FF.
 */
static inline void ll_isp_dmsc_set_b_offset(isp_regs_t *ispx, uint32_t offset)
{
    ispx->dmsc.sub = im_field_write_32(ispx->dmsc.sub,
                                       LL_ISP_DMSC_B_OFFSET_MASK,
                                       LL_ISP_DMSC_B_OFFSET_SHIFT,
                                       offset);
}

/**
 * @brief Get DMSC B-channel offset field.
 * @param ispx ISP register block pointer.
 * @return B_OFFSET field value, 0 through 0x1FF.
 */
static inline uint32_t ll_isp_dmsc_get_b_offset(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.sub,
                            LL_ISP_DMSC_B_OFFSET_MASK,
                            LL_ISP_DMSC_B_OFFSET_SHIFT);
}

/**
 * @brief Program DMSC RGB-to-Y matrix MATRIX_00 field.
 * @param ispx ISP register block pointer.
 * @param m00 MATRIX_00 field value, 0 through 0x1FF.
 */
static inline void ll_isp_dmsc_set_matrix_00(isp_regs_t *ispx, uint32_t m00)
{
    ispx->dmsc.par_0 = im_field_write_32(ispx->dmsc.par_0,
                                         LL_ISP_DMSC_MATRIX_00_MASK,
                                         LL_ISP_DMSC_MATRIX_00_SHIFT,
                                         m00);
}

/**
 * @brief Get DMSC RGB-to-Y matrix MATRIX_00 field.
 * @param ispx ISP register block pointer.
 * @return MATRIX_00 field value, 0 through 0x1FF.
 */
static inline uint32_t ll_isp_dmsc_get_matrix_00(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.par_0,
                            LL_ISP_DMSC_MATRIX_00_MASK,
                            LL_ISP_DMSC_MATRIX_00_SHIFT);
}

/**
 * @brief Program DMSC RGB-to-Y matrix MATRIX_01 field.
 * @param ispx ISP register block pointer.
 * @param m01 MATRIX_01 field value, 0 through 0x3FF.
 */
static inline void ll_isp_dmsc_set_matrix_01(isp_regs_t *ispx, uint32_t m01)
{
    ispx->dmsc.par_0 = im_field_write_32(ispx->dmsc.par_0,
                                         LL_ISP_DMSC_MATRIX_01_MASK,
                                         LL_ISP_DMSC_MATRIX_01_SHIFT,
                                         m01);
}

/**
 * @brief Get DMSC RGB-to-Y matrix MATRIX_01 field.
 * @param ispx ISP register block pointer.
 * @return MATRIX_01 field value, 0 through 0x3FF.
 */
static inline uint32_t ll_isp_dmsc_get_matrix_01(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.par_0,
                            LL_ISP_DMSC_MATRIX_01_MASK,
                            LL_ISP_DMSC_MATRIX_01_SHIFT);
}

/**
 * @brief Program DMSC RGB-to-Y matrix MATRIX_02 field.
 * @param ispx ISP register block pointer.
 * @param m02 MATRIX_02 field value, 0 through 0xFF.
 */
static inline void ll_isp_dmsc_set_matrix_02(isp_regs_t *ispx, uint32_t m02)
{
    ispx->dmsc.par_0 = im_field_write_32(ispx->dmsc.par_0,
                                         LL_ISP_DMSC_MATRIX_02_MASK,
                                         LL_ISP_DMSC_MATRIX_02_SHIFT,
                                         m02);
}

/**
 * @brief Get DMSC RGB-to-Y matrix MATRIX_02 field.
 * @param ispx ISP register block pointer.
 * @return MATRIX_02 field value, 0 through 0xFF.
 */
static inline uint32_t ll_isp_dmsc_get_matrix_02(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.par_0,
                            LL_ISP_DMSC_MATRIX_02_MASK,
                            LL_ISP_DMSC_MATRIX_02_SHIFT);
}

/**
 * @brief Program DMSC RGB-to-U matrix MATRIX_10 field.
 * @param ispx ISP register block pointer.
 * @param m10 MATRIX_10 field value, 0 through 0x1FF.
 */
static inline void ll_isp_dmsc_set_matrix_10(isp_regs_t *ispx, uint32_t m10)
{
    ispx->dmsc.par_1 = im_field_write_32(ispx->dmsc.par_1,
                                         LL_ISP_DMSC_MATRIX_10_MASK,
                                         LL_ISP_DMSC_MATRIX_10_SHIFT,
                                         m10);
}

/**
 * @brief Get DMSC RGB-to-U matrix MATRIX_10 field.
 * @param ispx ISP register block pointer.
 * @return MATRIX_10 field value, 0 through 0x1FF.
 */
static inline uint32_t ll_isp_dmsc_get_matrix_10(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.par_1,
                            LL_ISP_DMSC_MATRIX_10_MASK,
                            LL_ISP_DMSC_MATRIX_10_SHIFT);
}

/**
 * @brief Program DMSC RGB-to-U matrix MATRIX_11 field.
 * @param ispx ISP register block pointer.
 * @param m11 MATRIX_11 field value, 0 through 0x1FF.
 */
static inline void ll_isp_dmsc_set_matrix_11(isp_regs_t *ispx, uint32_t m11)
{
    ispx->dmsc.par_1 = im_field_write_32(ispx->dmsc.par_1,
                                         LL_ISP_DMSC_MATRIX_11_MASK,
                                         LL_ISP_DMSC_MATRIX_11_SHIFT,
                                         m11);
}

/**
 * @brief Get DMSC RGB-to-U matrix MATRIX_11 field.
 * @param ispx ISP register block pointer.
 * @return MATRIX_11 field value, 0 through 0x1FF.
 */
static inline uint32_t ll_isp_dmsc_get_matrix_11(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.par_1,
                            LL_ISP_DMSC_MATRIX_11_MASK,
                            LL_ISP_DMSC_MATRIX_11_SHIFT);
}

/**
 * @brief Program DMSC RGB-to-U matrix MATRIX_12 field.
 * @param ispx ISP register block pointer.
 * @param m12 MATRIX_12 field value, 0 through 0x3FF.
 */
static inline void ll_isp_dmsc_set_matrix_12(isp_regs_t *ispx, uint32_t m12)
{
    ispx->dmsc.par_1 = im_field_write_32(ispx->dmsc.par_1,
                                         LL_ISP_DMSC_MATRIX_12_MASK,
                                         LL_ISP_DMSC_MATRIX_12_SHIFT,
                                         m12);
}

/**
 * @brief Get DMSC RGB-to-U matrix MATRIX_12 field.
 * @param ispx ISP register block pointer.
 * @return MATRIX_12 field value, 0 through 0x3FF.
 */
static inline uint32_t ll_isp_dmsc_get_matrix_12(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.par_1,
                            LL_ISP_DMSC_MATRIX_12_MASK,
                            LL_ISP_DMSC_MATRIX_12_SHIFT);
}

/**
 * @brief Program DMSC RGB-to-V matrix MATRIX_20 field.
 * @param ispx ISP register block pointer.
 * @param m20 MATRIX_20 field value, 0 through 0x3FF.
 */
static inline void ll_isp_dmsc_set_matrix_20(isp_regs_t *ispx, uint32_t m20)
{
    ispx->dmsc.par_2 = im_field_write_32(ispx->dmsc.par_2,
                                         LL_ISP_DMSC_MATRIX_20_MASK,
                                         LL_ISP_DMSC_MATRIX_20_SHIFT,
                                         m20);
}

/**
 * @brief Get DMSC RGB-to-V matrix MATRIX_20 field.
 * @param ispx ISP register block pointer.
 * @return MATRIX_20 field value, 0 through 0x3FF.
 */
static inline uint32_t ll_isp_dmsc_get_matrix_20(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.par_2,
                            LL_ISP_DMSC_MATRIX_20_MASK,
                            LL_ISP_DMSC_MATRIX_20_SHIFT);
}

/**
 * @brief Program DMSC RGB-to-V matrix MATRIX_21 field.
 * @param ispx ISP register block pointer.
 * @param m21 MATRIX_21 field value, 0 through 0x1FF.
 */
static inline void ll_isp_dmsc_set_matrix_21(isp_regs_t *ispx, uint32_t m21)
{
    ispx->dmsc.par_2 = im_field_write_32(ispx->dmsc.par_2,
                                         LL_ISP_DMSC_MATRIX_21_MASK,
                                         LL_ISP_DMSC_MATRIX_21_SHIFT,
                                         m21);
}

/**
 * @brief Get DMSC RGB-to-V matrix MATRIX_21 field.
 * @param ispx ISP register block pointer.
 * @return MATRIX_21 field value, 0 through 0x1FF.
 */
static inline uint32_t ll_isp_dmsc_get_matrix_21(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.par_2,
                            LL_ISP_DMSC_MATRIX_21_MASK,
                            LL_ISP_DMSC_MATRIX_21_SHIFT);
}

/**
 * @brief Program DMSC RGB-to-V matrix MATRIX_22 field.
 * @param ispx ISP register block pointer.
 * @param m22 MATRIX_22 field value, 0 through 0x1FF.
 */
static inline void ll_isp_dmsc_set_matrix_22(isp_regs_t *ispx, uint32_t m22)
{
    ispx->dmsc.par_2 = im_field_write_32(ispx->dmsc.par_2,
                                         LL_ISP_DMSC_MATRIX_22_MASK,
                                         LL_ISP_DMSC_MATRIX_22_SHIFT,
                                         m22);
}

/**
 * @brief Get DMSC RGB-to-V matrix MATRIX_22 field.
 * @param ispx ISP register block pointer.
 * @return MATRIX_22 field value, 0 through 0x1FF.
 */
static inline uint32_t ll_isp_dmsc_get_matrix_22(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.par_2,
                            LL_ISP_DMSC_MATRIX_22_MASK,
                            LL_ISP_DMSC_MATRIX_22_SHIFT);
}

/**
 * @brief Program DMSC Y offset field.
 * @param ispx ISP register block pointer.
 * @param offset Y_OFFSET field value, 0 through 0xFF.
 */
static inline void ll_isp_dmsc_set_y_offset(isp_regs_t *ispx, uint8_t offset)
{
    ispx->dmsc.offset = im_field_write_32(ispx->dmsc.offset,
                                          LL_ISP_DMSC_Y_OFFSET_MASK,
                                          LL_ISP_DMSC_Y_OFFSET_SHIFT,
                                          offset);
}

/**
 * @brief Get DMSC Y offset field.
 * @param ispx ISP register block pointer.
 * @return Y_OFFSET field value, 0 through 0xFF.
 */
static inline uint32_t ll_isp_dmsc_get_y_offset(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.offset,
                            LL_ISP_DMSC_Y_OFFSET_MASK,
                            LL_ISP_DMSC_Y_OFFSET_SHIFT);
}

/**
 * @brief Program DMSC UV offset field.
 * @param ispx ISP register block pointer.
 * @param offset UV_OFFSET field value, 0 through 0xFF.
 */
static inline void ll_isp_dmsc_set_uv_offset(isp_regs_t *ispx, uint8_t offset)
{
    ispx->dmsc.offset = im_field_write_32(ispx->dmsc.offset,
                                          LL_ISP_DMSC_UV_OFFSET_MASK,
                                          LL_ISP_DMSC_UV_OFFSET_SHIFT,
                                          offset);
}

/**
 * @brief Get DMSC UV offset field.
 * @param ispx ISP register block pointer.
 * @return UV_OFFSET field value, 0 through 0xFF.
 */
static inline uint32_t ll_isp_dmsc_get_uv_offset(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.offset,
                            LL_ISP_DMSC_UV_OFFSET_MASK,
                            LL_ISP_DMSC_UV_OFFSET_SHIFT);
}

/**
 * @brief Program DMSC Y clip minimum field.
 * @param ispx ISP register block pointer.
 * @param min_value Y_CLIP_MIN field value, 0 through 0xFF.
 */
static inline void ll_isp_dmsc_set_y_clip_min(isp_regs_t *ispx, uint8_t min_value)
{
    ispx->dmsc.clip_minmax = im_field_write_32(ispx->dmsc.clip_minmax,
                                               LL_ISP_DMSC_Y_CLIP_MIN_MASK,
                                               LL_ISP_DMSC_Y_CLIP_MIN_SHIFT,
                                               min_value);
}

/**
 * @brief Get DMSC Y clip minimum field.
 * @param ispx ISP register block pointer.
 * @return Y_CLIP_MIN field value, 0 through 0xFF.
 */
static inline uint32_t ll_isp_dmsc_get_y_clip_min(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.clip_minmax,
                            LL_ISP_DMSC_Y_CLIP_MIN_MASK,
                            LL_ISP_DMSC_Y_CLIP_MIN_SHIFT);
}

/**
 * @brief Program DMSC Y clip maximum field.
 * @param ispx ISP register block pointer.
 * @param max_value Y_CLIP_MAX field value, 0 through 0xFF.
 */
static inline void ll_isp_dmsc_set_y_clip_max(isp_regs_t *ispx, uint8_t max_value)
{
    ispx->dmsc.clip_minmax = im_field_write_32(ispx->dmsc.clip_minmax,
                                               LL_ISP_DMSC_Y_CLIP_MAX_MASK,
                                               LL_ISP_DMSC_Y_CLIP_MAX_SHIFT,
                                               max_value);
}

/**
 * @brief Get DMSC Y clip maximum field.
 * @param ispx ISP register block pointer.
 * @return Y_CLIP_MAX field value, 0 through 0xFF.
 */
static inline uint32_t ll_isp_dmsc_get_y_clip_max(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.clip_minmax,
                            LL_ISP_DMSC_Y_CLIP_MAX_MASK,
                            LL_ISP_DMSC_Y_CLIP_MAX_SHIFT);
}

/**
 * @brief Program DMSC UV clip minimum field.
 * @param ispx ISP register block pointer.
 * @param min_value UV_CLIP_MIN field value, 0 through 0xFF.
 */
static inline void ll_isp_dmsc_set_uv_clip_min(isp_regs_t *ispx, uint8_t min_value)
{
    ispx->dmsc.clip_minmax = im_field_write_32(ispx->dmsc.clip_minmax,
                                               LL_ISP_DMSC_UV_CLIP_MIN_MASK,
                                               LL_ISP_DMSC_UV_CLIP_MIN_SHIFT,
                                               min_value);
}

/**
 * @brief Get DMSC UV clip minimum field.
 * @param ispx ISP register block pointer.
 * @return UV_CLIP_MIN field value, 0 through 0xFF.
 */
static inline uint32_t ll_isp_dmsc_get_uv_clip_min(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.clip_minmax,
                            LL_ISP_DMSC_UV_CLIP_MIN_MASK,
                            LL_ISP_DMSC_UV_CLIP_MIN_SHIFT);
}

/**
 * @brief Program DMSC UV clip maximum field.
 * @param ispx ISP register block pointer.
 * @param max_value UV_CLIP_MAX field value, 0 through 0xFF.
 */
static inline void ll_isp_dmsc_set_uv_clip_max(isp_regs_t *ispx, uint8_t max_value)
{
    ispx->dmsc.clip_minmax = im_field_write_32(ispx->dmsc.clip_minmax,
                                               LL_ISP_DMSC_UV_CLIP_MAX_MASK,
                                               LL_ISP_DMSC_UV_CLIP_MAX_SHIFT,
                                               max_value);
}

/**
 * @brief Get DMSC UV clip maximum field.
 * @param ispx ISP register block pointer.
 * @return UV_CLIP_MAX field value, 0 through 0xFF.
 */
static inline uint32_t ll_isp_dmsc_get_uv_clip_max(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.clip_minmax,
                            LL_ISP_DMSC_UV_CLIP_MAX_MASK,
                            LL_ISP_DMSC_UV_CLIP_MAX_SHIFT);
}

/**
 * @brief Read raw DEBUG_0 register.
 * @param ispx ISP register block pointer.
 * @return Raw DEBUG_0 register value.
 */
static inline uint32_t ll_isp_dmsc_read_debug0_raw(const isp_regs_t *ispx)
{
    return ispx->dmsc.debug_0;
}

/**
 * @brief Read raw DEBUG_1 register.
 * @param ispx ISP register block pointer.
 * @return Raw DEBUG_1 register value.
 */
static inline uint32_t ll_isp_dmsc_read_debug1_raw(const isp_regs_t *ispx)
{
    return ispx->dmsc.debug_1;
}

/**
 * @brief Get DEBUG_0 output FIFO stored-data count.
 * @param ispx ISP register block pointer.
 * @return FIFO_DATA_NUM field value, 0 through 3.
 */
static inline uint32_t ll_isp_dmsc_get_fifo_data_count(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.debug_0,
                            LL_ISP_DMSC_FIFO_DATA_NUM_MASK,
                            LL_ISP_DMSC_FIFO_DATA_NUM_SHIFT);
}

/**
 * @brief Get DEBUG_0 output FIFO free-entry count.
 * @param ispx ISP register block pointer.
 * @return FIFO_FREE_NUM field value, 0 through 3.
 */
static inline uint32_t ll_isp_dmsc_get_fifo_free_count(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.debug_0,
                            LL_ISP_DMSC_FIFO_FREE_NUM_MASK,
                            LL_ISP_DMSC_FIFO_FREE_NUM_SHIFT);
}

/**
 * @brief Get DEBUG_1 output timing state-machine value.
 * @param ispx ISP register block pointer.
 * @return TRANS_STATE field value, 0 through 0x3F.
 */
static inline uint32_t ll_isp_dmsc_get_transfer_state(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->dmsc.debug_1,
                            LL_ISP_DMSC_TRANS_STATE_MASK,
                            LL_ISP_DMSC_TRANS_STATE_SHIFT);
}

/**
 * @brief Check whether DEBUG_1 reports output FIFO underflow.
 * @param ispx ISP register block pointer.
 * @return true when FIFO_UNDERFLOW is set, otherwise false.
 */
static inline bool ll_isp_dmsc_is_fifo_underflow(const isp_regs_t *ispx)
{
    return (ispx->dmsc.debug_1 & LL_ISP_DMSC_FIFO_UNDERFLOW_MASK) != 0U;
}

/**
 * @brief Check whether DEBUG_1 reports output FIFO overflow.
 * @param ispx ISP register block pointer.
 * @return true when FIFO_OVERFLOW is set, otherwise false.
 */
static inline bool ll_isp_dmsc_is_fifo_overflow(const isp_regs_t *ispx)
{
    return (ispx->dmsc.debug_1 & LL_ISP_DMSC_FIFO_OVERFLOW_MASK) != 0U;
}

/**
 * @brief Check whether DEBUG_1 reports output FIFO empty.
 * @param ispx ISP register block pointer.
 * @return true when FIFO_EMPTY is set, otherwise false.
 */
static inline bool ll_isp_dmsc_is_fifo_empty(const isp_regs_t *ispx)
{
    return (ispx->dmsc.debug_1 & LL_ISP_DMSC_FIFO_EMPTY_MASK) != 0U;
}

/**
 * @brief Check whether DEBUG_1 reports output FIFO full.
 * @param ispx ISP register block pointer.
 * @return true when FIFO_FULL is set, otherwise false.
 */
static inline bool ll_isp_dmsc_is_fifo_full(const isp_regs_t *ispx)
{
    return (ispx->dmsc.debug_1 & LL_ISP_DMSC_FIFO_FULL_MASK) != 0U;
}

/**
 * @brief Check whether DEBUG_1 reports input back-pressure.
 * @param ispx ISP register block pointer.
 * @return true when I_BP is set, otherwise false.
 */
static inline bool ll_isp_dmsc_is_input_backpressure(const isp_regs_t *ispx)
{
    return (ispx->dmsc.debug_1 & LL_ISP_DMSC_I_BP_MASK) != 0U;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_ISP_DMSC_H */
