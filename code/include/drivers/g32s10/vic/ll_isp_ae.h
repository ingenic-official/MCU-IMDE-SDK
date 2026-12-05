/**
 * @file ll_isp_ae.h
 * @brief Inline low-level helpers for the G32S10 AE block.
 * @note LL APIs do not validate parameters. The caller must pass a valid
 *       isp_regs_t instance and register-encoded values within field range.
 */
#ifndef LL_ISP_AE_H
#define LL_ISP_AE_H

#include "isp_regs.h"
#include "im_field.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Read AE software version register.
 * @param ispx ISP register block pointer.
 * @return AE software version register value.
 */
static inline uint32_t ll_isp_ae_read_soft_version(const isp_regs_t *ispx)
{
    return ispx->ae.soft_version;
}

/**
 * @brief Read AE hardware version register.
 * @param ispx ISP register block pointer.
 * @return AE hardware version register value.
 */
static inline uint32_t ll_isp_ae_read_hard_version(const isp_regs_t *ispx)
{
    return ispx->ae.hard_version;
}

/**
 * @brief Enable AE shadow-register update handling.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_ae_enable_shadow(isp_regs_t *ispx)
{
    ispx->ae.shd_ctrl |= LL_ISP_AE_SHD_CTRL_MASK;
}

/**
 * @brief Disable AE shadow-register update handling.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_ae_disable_shadow(isp_regs_t *ispx)
{
    ispx->ae.shd_ctrl &= ~LL_ISP_AE_SHD_CTRL_MASK;
}

/**
 * @brief Check whether AE shadow-register update handling is enabled.
 * @param ispx ISP register block pointer.
 * @return true when SHD_CTRL is set, otherwise false.
 */
static inline bool ll_isp_ae_is_shadow_enabled(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.shd_ctrl,
                            LL_ISP_AE_SHD_CTRL_MASK,
                            LL_ISP_AE_SHD_CTRL_SHIFT) != 0U;
}

/**
 * @brief Program AE horizontal zone start position.
 * @param ispx ISP register block pointer.
 * @param h_start ZONE_H_START field value, 0 through 0xFFF.
 */
static inline void ll_isp_ae_set_zone_h_start(isp_regs_t *ispx, uint32_t h_start)
{
    ispx->ae.zone_num_start = im_field_write_32(ispx->ae.zone_num_start,
                                                LL_ISP_AE_ZONE_H_START_MASK,
                                                LL_ISP_AE_ZONE_H_START_SHIFT,
                                                h_start);
}

/**
 * @brief Get AE horizontal zone start position.
 * @param ispx ISP register block pointer.
 * @return ZONE_H_START field value, 0 through 0xFFF.
 */
static inline uint32_t ll_isp_ae_get_zone_h_start(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.zone_num_start,
                            LL_ISP_AE_ZONE_H_START_MASK,
                            LL_ISP_AE_ZONE_H_START_SHIFT);
}

/**
 * @brief Program AE vertical zone start position.
 * @param ispx ISP register block pointer.
 * @param v_start ZONE_V_START field value, 0 through 0xFFF.
 */
static inline void ll_isp_ae_set_zone_v_start(isp_regs_t *ispx, uint32_t v_start)
{
    ispx->ae.zone_num_start = im_field_write_32(ispx->ae.zone_num_start,
                                                LL_ISP_AE_ZONE_V_START_MASK,
                                                LL_ISP_AE_ZONE_V_START_SHIFT,
                                                v_start);
}

/**
 * @brief Get AE vertical zone start position.
 * @param ispx ISP register block pointer.
 * @return ZONE_V_START field value, 0 through 0xFFF.
 */
static inline uint32_t ll_isp_ae_get_zone_v_start(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.zone_num_start,
                            LL_ISP_AE_ZONE_V_START_MASK,
                            LL_ISP_AE_ZONE_V_START_SHIFT);
}

/**
 * @brief Program AE horizontal zone count.
 * @param ispx ISP register block pointer.
 * @param h_number ZONE_H_NUM field value, 0 through 15.
 */
static inline void ll_isp_ae_set_zone_h_number(isp_regs_t *ispx, uint8_t h_number)
{
    ispx->ae.zone_num_start = im_field_write_32(ispx->ae.zone_num_start,
                                                LL_ISP_AE_ZONE_H_NUM_MASK,
                                                LL_ISP_AE_ZONE_H_NUM_SHIFT,
                                                h_number);
}

/**
 * @brief Get AE horizontal zone count.
 * @param ispx ISP register block pointer.
 * @return ZONE_H_NUM field value, 0 through 15.
 */
static inline uint32_t ll_isp_ae_get_zone_h_number(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.zone_num_start,
                            LL_ISP_AE_ZONE_H_NUM_MASK,
                            LL_ISP_AE_ZONE_H_NUM_SHIFT);
}

/**
 * @brief Program AE vertical zone count.
 * @param ispx ISP register block pointer.
 * @param v_number ZONE_V_NUM field value, 0 through 15.
 */
static inline void ll_isp_ae_set_zone_v_number(isp_regs_t *ispx, uint8_t v_number)
{
    ispx->ae.zone_num_start = im_field_write_32(ispx->ae.zone_num_start,
                                                LL_ISP_AE_ZONE_V_NUM_MASK,
                                                LL_ISP_AE_ZONE_V_NUM_SHIFT,
                                                v_number);
}

/**
 * @brief Get AE vertical zone count.
 * @param ispx ISP register block pointer.
 * @return ZONE_V_NUM field value, 0 through 15.
 */
static inline uint32_t ll_isp_ae_get_zone_v_number(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.zone_num_start,
                            LL_ISP_AE_ZONE_V_NUM_MASK,
                            LL_ISP_AE_ZONE_V_NUM_SHIFT);
}

/**
 * @brief Program horizontal zone-size entry 1.
 * @param ispx ISP register block pointer.
 * @param size Horizontal zone-size entry 1, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_horizontal_zone_size_1(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.hor_zone_size_14 = im_field_write_32(ispx->ae.hor_zone_size_14,
                                                  LL_ISP_AE_ZONE_SIZE_1_MASK,
                                                  LL_ISP_AE_ZONE_SIZE_1_SHIFT,
                                                  size);
}

/**
 * @brief Get horizontal zone-size entry 1.
 * @param ispx ISP register block pointer.
 * @return Horizontal zone-size entry 1, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_horizontal_zone_size_1(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.hor_zone_size_14,
                            LL_ISP_AE_ZONE_SIZE_1_MASK,
                            LL_ISP_AE_ZONE_SIZE_1_SHIFT);
}

/**
 * @brief Program horizontal zone-size entry 2.
 * @param ispx ISP register block pointer.
 * @param size Horizontal zone-size entry 2, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_horizontal_zone_size_2(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.hor_zone_size_14 = im_field_write_32(ispx->ae.hor_zone_size_14,
                                                  LL_ISP_AE_ZONE_SIZE_2_MASK,
                                                  LL_ISP_AE_ZONE_SIZE_2_SHIFT,
                                                  size);
}

/**
 * @brief Get horizontal zone-size entry 2.
 * @param ispx ISP register block pointer.
 * @return Horizontal zone-size entry 2, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_horizontal_zone_size_2(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.hor_zone_size_14,
                            LL_ISP_AE_ZONE_SIZE_2_MASK,
                            LL_ISP_AE_ZONE_SIZE_2_SHIFT);
}

/**
 * @brief Program horizontal zone-size entry 3.
 * @param ispx ISP register block pointer.
 * @param size Horizontal zone-size entry 3, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_horizontal_zone_size_3(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.hor_zone_size_14 = im_field_write_32(ispx->ae.hor_zone_size_14,
                                                  LL_ISP_AE_ZONE_SIZE_3_MASK,
                                                  LL_ISP_AE_ZONE_SIZE_3_SHIFT,
                                                  size);
}

/**
 * @brief Get horizontal zone-size entry 3.
 * @param ispx ISP register block pointer.
 * @return Horizontal zone-size entry 3, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_horizontal_zone_size_3(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.hor_zone_size_14,
                            LL_ISP_AE_ZONE_SIZE_3_MASK,
                            LL_ISP_AE_ZONE_SIZE_3_SHIFT);
}

/**
 * @brief Program horizontal zone-size entry 4.
 * @param ispx ISP register block pointer.
 * @param size Horizontal zone-size entry 4, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_horizontal_zone_size_4(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.hor_zone_size_14 = im_field_write_32(ispx->ae.hor_zone_size_14,
                                                  LL_ISP_AE_ZONE_SIZE_4_MASK,
                                                  LL_ISP_AE_ZONE_SIZE_4_SHIFT,
                                                  size);
}

/**
 * @brief Get horizontal zone-size entry 4.
 * @param ispx ISP register block pointer.
 * @return Horizontal zone-size entry 4, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_horizontal_zone_size_4(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.hor_zone_size_14,
                            LL_ISP_AE_ZONE_SIZE_4_MASK,
                            LL_ISP_AE_ZONE_SIZE_4_SHIFT);
}

/**
 * @brief Program horizontal zone-size entry 5.
 * @param ispx ISP register block pointer.
 * @param size Horizontal zone-size entry 5, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_horizontal_zone_size_5(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.hor_zone_size_58 = im_field_write_32(ispx->ae.hor_zone_size_58,
                                                  LL_ISP_AE_ZONE_SIZE_1_MASK,
                                                  LL_ISP_AE_ZONE_SIZE_1_SHIFT,
                                                  size);
}

/**
 * @brief Get horizontal zone-size entry 5.
 * @param ispx ISP register block pointer.
 * @return Horizontal zone-size entry 5, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_horizontal_zone_size_5(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.hor_zone_size_58,
                            LL_ISP_AE_ZONE_SIZE_1_MASK,
                            LL_ISP_AE_ZONE_SIZE_1_SHIFT);
}

/**
 * @brief Program horizontal zone-size entry 6.
 * @param ispx ISP register block pointer.
 * @param size Horizontal zone-size entry 6, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_horizontal_zone_size_6(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.hor_zone_size_58 = im_field_write_32(ispx->ae.hor_zone_size_58,
                                                  LL_ISP_AE_ZONE_SIZE_2_MASK,
                                                  LL_ISP_AE_ZONE_SIZE_2_SHIFT,
                                                  size);
}

/**
 * @brief Get horizontal zone-size entry 6.
 * @param ispx ISP register block pointer.
 * @return Horizontal zone-size entry 6, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_horizontal_zone_size_6(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.hor_zone_size_58,
                            LL_ISP_AE_ZONE_SIZE_2_MASK,
                            LL_ISP_AE_ZONE_SIZE_2_SHIFT);
}

/**
 * @brief Program horizontal zone-size entry 7.
 * @param ispx ISP register block pointer.
 * @param size Horizontal zone-size entry 7, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_horizontal_zone_size_7(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.hor_zone_size_58 = im_field_write_32(ispx->ae.hor_zone_size_58,
                                                  LL_ISP_AE_ZONE_SIZE_3_MASK,
                                                  LL_ISP_AE_ZONE_SIZE_3_SHIFT,
                                                  size);
}

/**
 * @brief Get horizontal zone-size entry 7.
 * @param ispx ISP register block pointer.
 * @return Horizontal zone-size entry 7, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_horizontal_zone_size_7(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.hor_zone_size_58,
                            LL_ISP_AE_ZONE_SIZE_3_MASK,
                            LL_ISP_AE_ZONE_SIZE_3_SHIFT);
}

/**
 * @brief Program horizontal zone-size entry 8.
 * @param ispx ISP register block pointer.
 * @param size Horizontal zone-size entry 8, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_horizontal_zone_size_8(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.hor_zone_size_58 = im_field_write_32(ispx->ae.hor_zone_size_58,
                                                  LL_ISP_AE_ZONE_SIZE_4_MASK,
                                                  LL_ISP_AE_ZONE_SIZE_4_SHIFT,
                                                  size);
}

/**
 * @brief Get horizontal zone-size entry 8.
 * @param ispx ISP register block pointer.
 * @return Horizontal zone-size entry 8, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_horizontal_zone_size_8(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.hor_zone_size_58,
                            LL_ISP_AE_ZONE_SIZE_4_MASK,
                            LL_ISP_AE_ZONE_SIZE_4_SHIFT);
}

/**
 * @brief Program horizontal zone-size entry 9.
 * @param ispx ISP register block pointer.
 * @param size Horizontal zone-size entry 9, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_horizontal_zone_size_9(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.hor_zone_size_912 = im_field_write_32(ispx->ae.hor_zone_size_912,
                                                   LL_ISP_AE_ZONE_SIZE_1_MASK,
                                                   LL_ISP_AE_ZONE_SIZE_1_SHIFT,
                                                   size);
}

/**
 * @brief Get horizontal zone-size entry 9.
 * @param ispx ISP register block pointer.
 * @return Horizontal zone-size entry 9, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_horizontal_zone_size_9(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.hor_zone_size_912,
                            LL_ISP_AE_ZONE_SIZE_1_MASK,
                            LL_ISP_AE_ZONE_SIZE_1_SHIFT);
}

/**
 * @brief Program horizontal zone-size entry 10.
 * @param ispx ISP register block pointer.
 * @param size Horizontal zone-size entry 10, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_horizontal_zone_size_10(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.hor_zone_size_912 = im_field_write_32(ispx->ae.hor_zone_size_912,
                                                   LL_ISP_AE_ZONE_SIZE_2_MASK,
                                                   LL_ISP_AE_ZONE_SIZE_2_SHIFT,
                                                   size);
}

/**
 * @brief Get horizontal zone-size entry 10.
 * @param ispx ISP register block pointer.
 * @return Horizontal zone-size entry 10, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_horizontal_zone_size_10(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.hor_zone_size_912,
                            LL_ISP_AE_ZONE_SIZE_2_MASK,
                            LL_ISP_AE_ZONE_SIZE_2_SHIFT);
}

/**
 * @brief Program horizontal zone-size entry 11.
 * @param ispx ISP register block pointer.
 * @param size Horizontal zone-size entry 11, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_horizontal_zone_size_11(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.hor_zone_size_912 = im_field_write_32(ispx->ae.hor_zone_size_912,
                                                   LL_ISP_AE_ZONE_SIZE_3_MASK,
                                                   LL_ISP_AE_ZONE_SIZE_3_SHIFT,
                                                   size);
}

/**
 * @brief Get horizontal zone-size entry 11.
 * @param ispx ISP register block pointer.
 * @return Horizontal zone-size entry 11, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_horizontal_zone_size_11(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.hor_zone_size_912,
                            LL_ISP_AE_ZONE_SIZE_3_MASK,
                            LL_ISP_AE_ZONE_SIZE_3_SHIFT);
}

/**
 * @brief Program horizontal zone-size entry 12.
 * @param ispx ISP register block pointer.
 * @param size Horizontal zone-size entry 12, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_horizontal_zone_size_12(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.hor_zone_size_912 = im_field_write_32(ispx->ae.hor_zone_size_912,
                                                   LL_ISP_AE_ZONE_SIZE_4_MASK,
                                                   LL_ISP_AE_ZONE_SIZE_4_SHIFT,
                                                   size);
}

/**
 * @brief Get horizontal zone-size entry 12.
 * @param ispx ISP register block pointer.
 * @return Horizontal zone-size entry 12, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_horizontal_zone_size_12(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.hor_zone_size_912,
                            LL_ISP_AE_ZONE_SIZE_4_MASK,
                            LL_ISP_AE_ZONE_SIZE_4_SHIFT);
}

/**
 * @brief Program horizontal zone-size entry 13.
 * @param ispx ISP register block pointer.
 * @param size Horizontal zone-size entry 13, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_horizontal_zone_size_13(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.hor_zone_size_1315 = im_field_write_32(ispx->ae.hor_zone_size_1315,
                                                    LL_ISP_AE_ZONE_SIZE_1_MASK,
                                                    LL_ISP_AE_ZONE_SIZE_1_SHIFT,
                                                    size);
}

/**
 * @brief Get horizontal zone-size entry 13.
 * @param ispx ISP register block pointer.
 * @return Horizontal zone-size entry 13, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_horizontal_zone_size_13(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.hor_zone_size_1315,
                            LL_ISP_AE_ZONE_SIZE_1_MASK,
                            LL_ISP_AE_ZONE_SIZE_1_SHIFT);
}

/**
 * @brief Program horizontal zone-size entry 14.
 * @param ispx ISP register block pointer.
 * @param size Horizontal zone-size entry 14, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_horizontal_zone_size_14(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.hor_zone_size_1315 = im_field_write_32(ispx->ae.hor_zone_size_1315,
                                                    LL_ISP_AE_ZONE_SIZE_2_MASK,
                                                    LL_ISP_AE_ZONE_SIZE_2_SHIFT,
                                                    size);
}

/**
 * @brief Get horizontal zone-size entry 14.
 * @param ispx ISP register block pointer.
 * @return Horizontal zone-size entry 14, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_horizontal_zone_size_14(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.hor_zone_size_1315,
                            LL_ISP_AE_ZONE_SIZE_2_MASK,
                            LL_ISP_AE_ZONE_SIZE_2_SHIFT);
}

/**
 * @brief Program horizontal zone-size entry 15.
 * @param ispx ISP register block pointer.
 * @param size Horizontal zone-size entry 15, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_horizontal_zone_size_15(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.hor_zone_size_1315 = im_field_write_32(ispx->ae.hor_zone_size_1315,
                                                    LL_ISP_AE_ZONE_SIZE_3_MASK,
                                                    LL_ISP_AE_ZONE_SIZE_3_SHIFT,
                                                    size);
}

/**
 * @brief Get horizontal zone-size entry 15.
 * @param ispx ISP register block pointer.
 * @return Horizontal zone-size entry 15, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_horizontal_zone_size_15(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.hor_zone_size_1315,
                            LL_ISP_AE_ZONE_SIZE_3_MASK,
                            LL_ISP_AE_ZONE_SIZE_3_SHIFT);
}

/**
 * @brief Program vertical zone-size entry 1.
 * @param ispx ISP register block pointer.
 * @param size Vertical zone-size entry 1, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_vertical_zone_size_1(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.ver_zone_size_14 = im_field_write_32(ispx->ae.ver_zone_size_14,
                                                  LL_ISP_AE_ZONE_SIZE_1_MASK,
                                                  LL_ISP_AE_ZONE_SIZE_1_SHIFT,
                                                  size);
}

/**
 * @brief Get vertical zone-size entry 1.
 * @param ispx ISP register block pointer.
 * @return Vertical zone-size entry 1, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_vertical_zone_size_1(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.ver_zone_size_14,
                            LL_ISP_AE_ZONE_SIZE_1_MASK,
                            LL_ISP_AE_ZONE_SIZE_1_SHIFT);
}

/**
 * @brief Program vertical zone-size entry 2.
 * @param ispx ISP register block pointer.
 * @param size Vertical zone-size entry 2, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_vertical_zone_size_2(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.ver_zone_size_14 = im_field_write_32(ispx->ae.ver_zone_size_14,
                                                  LL_ISP_AE_ZONE_SIZE_2_MASK,
                                                  LL_ISP_AE_ZONE_SIZE_2_SHIFT,
                                                  size);
}

/**
 * @brief Get vertical zone-size entry 2.
 * @param ispx ISP register block pointer.
 * @return Vertical zone-size entry 2, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_vertical_zone_size_2(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.ver_zone_size_14,
                            LL_ISP_AE_ZONE_SIZE_2_MASK,
                            LL_ISP_AE_ZONE_SIZE_2_SHIFT);
}

/**
 * @brief Program vertical zone-size entry 3.
 * @param ispx ISP register block pointer.
 * @param size Vertical zone-size entry 3, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_vertical_zone_size_3(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.ver_zone_size_14 = im_field_write_32(ispx->ae.ver_zone_size_14,
                                                  LL_ISP_AE_ZONE_SIZE_3_MASK,
                                                  LL_ISP_AE_ZONE_SIZE_3_SHIFT,
                                                  size);
}

/**
 * @brief Get vertical zone-size entry 3.
 * @param ispx ISP register block pointer.
 * @return Vertical zone-size entry 3, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_vertical_zone_size_3(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.ver_zone_size_14,
                            LL_ISP_AE_ZONE_SIZE_3_MASK,
                            LL_ISP_AE_ZONE_SIZE_3_SHIFT);
}

/**
 * @brief Program vertical zone-size entry 4.
 * @param ispx ISP register block pointer.
 * @param size Vertical zone-size entry 4, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_vertical_zone_size_4(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.ver_zone_size_14 = im_field_write_32(ispx->ae.ver_zone_size_14,
                                                  LL_ISP_AE_ZONE_SIZE_4_MASK,
                                                  LL_ISP_AE_ZONE_SIZE_4_SHIFT,
                                                  size);
}

/**
 * @brief Get vertical zone-size entry 4.
 * @param ispx ISP register block pointer.
 * @return Vertical zone-size entry 4, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_vertical_zone_size_4(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.ver_zone_size_14,
                            LL_ISP_AE_ZONE_SIZE_4_MASK,
                            LL_ISP_AE_ZONE_SIZE_4_SHIFT);
}

/**
 * @brief Program vertical zone-size entry 5.
 * @param ispx ISP register block pointer.
 * @param size Vertical zone-size entry 5, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_vertical_zone_size_5(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.ver_zone_size_58 = im_field_write_32(ispx->ae.ver_zone_size_58,
                                                  LL_ISP_AE_ZONE_SIZE_1_MASK,
                                                  LL_ISP_AE_ZONE_SIZE_1_SHIFT,
                                                  size);
}

/**
 * @brief Get vertical zone-size entry 5.
 * @param ispx ISP register block pointer.
 * @return Vertical zone-size entry 5, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_vertical_zone_size_5(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.ver_zone_size_58,
                            LL_ISP_AE_ZONE_SIZE_1_MASK,
                            LL_ISP_AE_ZONE_SIZE_1_SHIFT);
}

/**
 * @brief Program vertical zone-size entry 6.
 * @param ispx ISP register block pointer.
 * @param size Vertical zone-size entry 6, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_vertical_zone_size_6(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.ver_zone_size_58 = im_field_write_32(ispx->ae.ver_zone_size_58,
                                                  LL_ISP_AE_ZONE_SIZE_2_MASK,
                                                  LL_ISP_AE_ZONE_SIZE_2_SHIFT,
                                                  size);
}

/**
 * @brief Get vertical zone-size entry 6.
 * @param ispx ISP register block pointer.
 * @return Vertical zone-size entry 6, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_vertical_zone_size_6(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.ver_zone_size_58,
                            LL_ISP_AE_ZONE_SIZE_2_MASK,
                            LL_ISP_AE_ZONE_SIZE_2_SHIFT);
}

/**
 * @brief Program vertical zone-size entry 7.
 * @param ispx ISP register block pointer.
 * @param size Vertical zone-size entry 7, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_vertical_zone_size_7(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.ver_zone_size_58 = im_field_write_32(ispx->ae.ver_zone_size_58,
                                                  LL_ISP_AE_ZONE_SIZE_3_MASK,
                                                  LL_ISP_AE_ZONE_SIZE_3_SHIFT,
                                                  size);
}

/**
 * @brief Get vertical zone-size entry 7.
 * @param ispx ISP register block pointer.
 * @return Vertical zone-size entry 7, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_vertical_zone_size_7(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.ver_zone_size_58,
                            LL_ISP_AE_ZONE_SIZE_3_MASK,
                            LL_ISP_AE_ZONE_SIZE_3_SHIFT);
}

/**
 * @brief Program vertical zone-size entry 8.
 * @param ispx ISP register block pointer.
 * @param size Vertical zone-size entry 8, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_vertical_zone_size_8(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.ver_zone_size_58 = im_field_write_32(ispx->ae.ver_zone_size_58,
                                                  LL_ISP_AE_ZONE_SIZE_4_MASK,
                                                  LL_ISP_AE_ZONE_SIZE_4_SHIFT,
                                                  size);
}

/**
 * @brief Get vertical zone-size entry 8.
 * @param ispx ISP register block pointer.
 * @return Vertical zone-size entry 8, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_vertical_zone_size_8(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.ver_zone_size_58,
                            LL_ISP_AE_ZONE_SIZE_4_MASK,
                            LL_ISP_AE_ZONE_SIZE_4_SHIFT);
}

/**
 * @brief Program vertical zone-size entry 9.
 * @param ispx ISP register block pointer.
 * @param size Vertical zone-size entry 9, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_vertical_zone_size_9(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.ver_zone_size_912 = im_field_write_32(ispx->ae.ver_zone_size_912,
                                                   LL_ISP_AE_ZONE_SIZE_1_MASK,
                                                   LL_ISP_AE_ZONE_SIZE_1_SHIFT,
                                                   size);
}

/**
 * @brief Get vertical zone-size entry 9.
 * @param ispx ISP register block pointer.
 * @return Vertical zone-size entry 9, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_vertical_zone_size_9(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.ver_zone_size_912,
                            LL_ISP_AE_ZONE_SIZE_1_MASK,
                            LL_ISP_AE_ZONE_SIZE_1_SHIFT);
}

/**
 * @brief Program vertical zone-size entry 10.
 * @param ispx ISP register block pointer.
 * @param size Vertical zone-size entry 10, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_vertical_zone_size_10(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.ver_zone_size_912 = im_field_write_32(ispx->ae.ver_zone_size_912,
                                                   LL_ISP_AE_ZONE_SIZE_2_MASK,
                                                   LL_ISP_AE_ZONE_SIZE_2_SHIFT,
                                                   size);
}

/**
 * @brief Get vertical zone-size entry 10.
 * @param ispx ISP register block pointer.
 * @return Vertical zone-size entry 10, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_vertical_zone_size_10(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.ver_zone_size_912,
                            LL_ISP_AE_ZONE_SIZE_2_MASK,
                            LL_ISP_AE_ZONE_SIZE_2_SHIFT);
}

/**
 * @brief Program vertical zone-size entry 11.
 * @param ispx ISP register block pointer.
 * @param size Vertical zone-size entry 11, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_vertical_zone_size_11(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.ver_zone_size_912 = im_field_write_32(ispx->ae.ver_zone_size_912,
                                                   LL_ISP_AE_ZONE_SIZE_3_MASK,
                                                   LL_ISP_AE_ZONE_SIZE_3_SHIFT,
                                                   size);
}

/**
 * @brief Get vertical zone-size entry 11.
 * @param ispx ISP register block pointer.
 * @return Vertical zone-size entry 11, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_vertical_zone_size_11(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.ver_zone_size_912,
                            LL_ISP_AE_ZONE_SIZE_3_MASK,
                            LL_ISP_AE_ZONE_SIZE_3_SHIFT);
}

/**
 * @brief Program vertical zone-size entry 12.
 * @param ispx ISP register block pointer.
 * @param size Vertical zone-size entry 12, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_vertical_zone_size_12(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.ver_zone_size_912 = im_field_write_32(ispx->ae.ver_zone_size_912,
                                                   LL_ISP_AE_ZONE_SIZE_4_MASK,
                                                   LL_ISP_AE_ZONE_SIZE_4_SHIFT,
                                                   size);
}

/**
 * @brief Get vertical zone-size entry 12.
 * @param ispx ISP register block pointer.
 * @return Vertical zone-size entry 12, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_vertical_zone_size_12(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.ver_zone_size_912,
                            LL_ISP_AE_ZONE_SIZE_4_MASK,
                            LL_ISP_AE_ZONE_SIZE_4_SHIFT);
}

/**
 * @brief Program vertical zone-size entry 13.
 * @param ispx ISP register block pointer.
 * @param size Vertical zone-size entry 13, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_vertical_zone_size_13(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.ver_zone_size_1315 = im_field_write_32(ispx->ae.ver_zone_size_1315,
                                                    LL_ISP_AE_ZONE_SIZE_1_MASK,
                                                    LL_ISP_AE_ZONE_SIZE_1_SHIFT,
                                                    size);
}

/**
 * @brief Get vertical zone-size entry 13.
 * @param ispx ISP register block pointer.
 * @return Vertical zone-size entry 13, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_vertical_zone_size_13(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.ver_zone_size_1315,
                            LL_ISP_AE_ZONE_SIZE_1_MASK,
                            LL_ISP_AE_ZONE_SIZE_1_SHIFT);
}

/**
 * @brief Program vertical zone-size entry 14.
 * @param ispx ISP register block pointer.
 * @param size Vertical zone-size entry 14, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_vertical_zone_size_14(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.ver_zone_size_1315 = im_field_write_32(ispx->ae.ver_zone_size_1315,
                                                    LL_ISP_AE_ZONE_SIZE_2_MASK,
                                                    LL_ISP_AE_ZONE_SIZE_2_SHIFT,
                                                    size);
}

/**
 * @brief Get vertical zone-size entry 14.
 * @param ispx ISP register block pointer.
 * @return Vertical zone-size entry 14, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_vertical_zone_size_14(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.ver_zone_size_1315,
                            LL_ISP_AE_ZONE_SIZE_2_MASK,
                            LL_ISP_AE_ZONE_SIZE_2_SHIFT);
}

/**
 * @brief Program vertical zone-size entry 15.
 * @param ispx ISP register block pointer.
 * @param size Vertical zone-size entry 15, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_vertical_zone_size_15(isp_regs_t *ispx, uint8_t size)
{
    ispx->ae.ver_zone_size_1315 = im_field_write_32(ispx->ae.ver_zone_size_1315,
                                                    LL_ISP_AE_ZONE_SIZE_3_MASK,
                                                    LL_ISP_AE_ZONE_SIZE_3_SHIFT,
                                                    size);
}

/**
 * @brief Get vertical zone-size entry 15.
 * @param ispx ISP register block pointer.
 * @return Vertical zone-size entry 15, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_vertical_zone_size_15(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.ver_zone_size_1315,
                            LL_ISP_AE_ZONE_SIZE_3_MASK,
                            LL_ISP_AE_ZONE_SIZE_3_SHIFT);
}

/**
 * @brief Program AE dark-area luminance threshold.
 * @param ispx ISP register block pointer.
 * @param threshold DARK_TH field value, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_dark_threshold(isp_regs_t *ispx, uint8_t threshold)
{
    ispx->ae.lum_th_freq = im_field_write_32(ispx->ae.lum_th_freq,
                                             LL_ISP_AE_DARK_TH_MASK,
                                             LL_ISP_AE_DARK_TH_SHIFT,
                                             threshold);
}

/**
 * @brief Get AE dark-area luminance threshold.
 * @param ispx ISP register block pointer.
 * @return DARK_TH field value, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_dark_threshold(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.lum_th_freq,
                            LL_ISP_AE_DARK_TH_MASK,
                            LL_ISP_AE_DARK_TH_SHIFT);
}

/**
 * @brief Program AE saturated-area luminance threshold.
 * @param ispx ISP register block pointer.
 * @param threshold SAT_TH field value, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_saturation_threshold(isp_regs_t *ispx, uint8_t threshold)
{
    ispx->ae.lum_th_freq = im_field_write_32(ispx->ae.lum_th_freq,
                                             LL_ISP_AE_SAT_TH_MASK,
                                             LL_ISP_AE_SAT_TH_SHIFT,
                                             threshold);
}

/**
 * @brief Get AE saturated-area luminance threshold.
 * @param ispx ISP register block pointer.
 * @return SAT_TH field value, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_saturation_threshold(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.lum_th_freq, LL_ISP_AE_SAT_TH_MASK, LL_ISP_AE_SAT_TH_SHIFT);
}

/**
 * @brief Program histogram statistic frequency field.
 * @param ispx ISP register block pointer.
 * @param frequency HIST_FREQ field value, 0 through 15.
 */
static inline void ll_isp_ae_set_histogram_frequency(isp_regs_t *ispx, uint8_t frequency)
{
    ispx->ae.lum_th_freq = im_field_write_32(ispx->ae.lum_th_freq,
                                             LL_ISP_AE_HIST_FREQ_MASK,
                                             LL_ISP_AE_HIST_FREQ_SHIFT,
                                             frequency);
}

/**
 * @brief Get histogram statistic frequency field.
 * @param ispx ISP register block pointer.
 * @return HIST_FREQ field value, 0 through 15.
 */
static inline uint32_t ll_isp_ae_get_histogram_frequency(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.lum_th_freq,
                            LL_ISP_AE_HIST_FREQ_MASK,
                            LL_ISP_AE_HIST_FREQ_SHIFT);
}

/**
 * @brief Program AE statistic frequency field.
 * @param ispx ISP register block pointer.
 * @param frequency STAT_FREQ field value, 0 through 15.
 */
static inline void ll_isp_ae_set_statistics_frequency(isp_regs_t *ispx, uint8_t frequency)
{
    ispx->ae.lum_th_freq = im_field_write_32(ispx->ae.lum_th_freq,
                                             LL_ISP_AE_STAT_FREQ_MASK,
                                             LL_ISP_AE_STAT_FREQ_SHIFT,
                                             frequency);
}

/**
 * @brief Get AE statistic frequency field.
 * @param ispx ISP register block pointer.
 * @return STAT_FREQ field value, 0 through 15.
 */
static inline uint32_t ll_isp_ae_get_statistics_frequency(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.lum_th_freq,
                            LL_ISP_AE_STAT_FREQ_MASK,
                            LL_ISP_AE_STAT_FREQ_SHIFT);
}

/**
 * @brief Enable histogram read mode.
 * @param ispx ISP register block pointer.
 * @note Set HIST_READ_MODE to 1.
 * @note The specification marks this mode as uncommon and usually recommends 0.
 */
static inline void ll_isp_ae_enable_histogram_read_mode(isp_regs_t *ispx)
{
    ispx->ae.lum_th_freq |= LL_ISP_AE_HIST_READ_MODE_MASK;
}

/**
 * @brief Disable histogram read mode.
 * @param ispx ISP register block pointer.
 * @note Clear HIST_READ_MODE to 0.
 */
static inline void ll_isp_ae_disable_histogram_read_mode(isp_regs_t *ispx)
{
    ispx->ae.lum_th_freq &= ~LL_ISP_AE_HIST_READ_MODE_MASK;
}

/**
 * @brief Check whether histogram read mode is enabled.
 * @param ispx ISP register block pointer.
 * @return true when HIST_READ_MODE is set, otherwise false.
 */
static inline bool ll_isp_ae_is_histogram_read_mode_enabled(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.lum_th_freq,
                            LL_ISP_AE_HIST_READ_MODE_MASK,
                            LL_ISP_AE_HIST_READ_MODE_SHIFT) != 0U;
}

/**
 * @brief Enable histogram trigger mode.
 * @param ispx ISP register block pointer.
 * @note Set HIST_TRIGGER_MODE to 1.
 * @note This bit is only meaningful when HIST_READ_MODE is 1. The
 *       specification usually recommends 0.
 */
static inline void ll_isp_ae_enable_histogram_trigger_mode(isp_regs_t *ispx)
{
    ispx->ae.lum_th_freq |= LL_ISP_AE_HIST_TRIGGER_MODE_MASK;
}

/**
 * @brief Disable histogram trigger mode.
 * @param ispx ISP register block pointer.
 * @note Clear HIST_TRIGGER_MODE to 0.
 */
static inline void ll_isp_ae_disable_histogram_trigger_mode(isp_regs_t *ispx)
{
    ispx->ae.lum_th_freq &= ~LL_ISP_AE_HIST_TRIGGER_MODE_MASK;
}

/**
 * @brief Check whether histogram trigger mode is enabled.
 * @param ispx ISP register block pointer.
 * @return true when HIST_TRIGGER_MODE is set, otherwise false.
 */
static inline bool ll_isp_ae_is_histogram_trigger_mode_enabled(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.lum_th_freq,
                            LL_ISP_AE_HIST_TRIGGER_MODE_MASK,
                            LL_ISP_AE_HIST_TRIGGER_MODE_SHIFT) != 0U;
}

/**
 * @brief Write one AE statistic DMA buffer base address register.
 * @param ispx ISP register block pointer.
 * @param index DMA base index, 0 through 3.
 * @param address Raw buffer base address value.
 * @note The specification recommends at least two buffers and 64-bit aligned
 *       base addresses.
 */
static inline void ll_isp_ae_set_statistics_dma_base(isp_regs_t *ispx, uint32_t index,
                                                     uint32_t address)
{
    ispx->ae.ae_dma_base[index] = address;
}

/**
 * @brief Read one AE statistic DMA buffer base address register.
 * @param ispx ISP register block pointer.
 * @param index DMA base index, 0 through 3.
 * @return Raw buffer base address value.
 */
static inline uint32_t ll_isp_ae_get_statistics_dma_base(const isp_regs_t *ispx,
                                                         uint32_t index)
{
    return ispx->ae.ae_dma_base[index];
}

/**
 * @brief Write one histogram DMA buffer base address register.
 * @param ispx ISP register block pointer.
 * @param index DMA base index, 0 through 3.
 * @param address Raw buffer base address value.
 * @note The specification recommends at least two buffers and 64-bit aligned
 *       base addresses.
 */
static inline void ll_isp_ae_set_histogram_dma_base(isp_regs_t *ispx, uint32_t index,
                                                    uint32_t address)
{
    ispx->ae.hist_dma_base[index] = address;
}

/**
 * @brief Read one histogram DMA buffer base address register.
 * @param ispx ISP register block pointer.
 * @param index DMA base index, 0 through 3.
 * @return Raw buffer base address value.
 */
static inline uint32_t ll_isp_ae_get_histogram_dma_base(const isp_regs_t *ispx,
                                                        uint32_t index)
{
    return ispx->ae.hist_dma_base[index];
}

/**
 * @brief Program AE DMA buffer count field.
 * @param ispx ISP register block pointer.
 * @param number DMA_NUM value: 0 for 1 buffer, 1 for 2 buffers, 2 for 3
 *        buffers, 3 for 4 buffers.
 */
static inline void ll_isp_ae_set_statistics_dma_number(isp_regs_t *ispx, uint8_t number)
{
    ispx->ae.dma_base_num = im_field_write_32(ispx->ae.dma_base_num,
                                              LL_ISP_AE_DMA_NUM_MASK,
                                              LL_ISP_AE_DMA_NUM_SHIFT,
                                              number);
}

/**
 * @brief Get AE DMA buffer count field.
 * @param ispx ISP register block pointer.
 * @return DMA_NUM value: 0 for 1 buffer, 1 for 2 buffers, 2 for 3 buffers,
 *         3 for 4 buffers.
 */
static inline uint32_t ll_isp_ae_get_statistics_dma_number(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.dma_base_num,
                            LL_ISP_AE_DMA_NUM_MASK,
                            LL_ISP_AE_DMA_NUM_SHIFT);
}

/**
 * @brief Program histogram DMA buffer count field.
 * @param ispx ISP register block pointer.
 * @param number HIST_DMA_NUM value: 0 for 1 buffer, 1 for 2 buffers, 2 for 3
 *        buffers, 3 for 4 buffers.
 */
static inline void ll_isp_ae_set_histogram_dma_number(isp_regs_t *ispx, uint8_t number)
{
    ispx->ae.dma_base_num = im_field_write_32(ispx->ae.dma_base_num,
                                              LL_ISP_AE_HIST_DMA_NUM_MASK,
                                              LL_ISP_AE_HIST_DMA_NUM_SHIFT,
                                              number);
}

/**
 * @brief Get histogram DMA buffer count field.
 * @param ispx ISP register block pointer.
 * @return HIST_DMA_NUM value: 0 for 1 buffer, 1 for 2 buffers, 2 for 3
 *         buffers, 3 for 4 buffers.
 */
static inline uint32_t ll_isp_ae_get_histogram_dma_number(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.dma_base_num,
                            LL_ISP_AE_HIST_DMA_NUM_MASK,
                            LL_ISP_AE_HIST_DMA_NUM_SHIFT);
}

/**
 * @brief Enable AE DMA monitor logic.
 * @param ispx ISP register block pointer.
 * @note Set MNT_EN to 1.
 */
static inline void ll_isp_ae_enable_statistics_dma_monitor(isp_regs_t *ispx)
{
    ispx->ae.dma_base_num |= LL_ISP_AE_MNT_EN_MASK;
}

/**
 * @brief Disable AE DMA monitor logic.
 * @param ispx ISP register block pointer.
 * @note Clear MNT_EN to 0.
 */
static inline void ll_isp_ae_disable_statistics_dma_monitor(isp_regs_t *ispx)
{
    ispx->ae.dma_base_num &= ~LL_ISP_AE_MNT_EN_MASK;
}

/**
 * @brief Check whether AE DMA monitor logic is enabled.
 * @param ispx ISP register block pointer.
 * @return true when MNT_EN is set, otherwise false.
 */
static inline bool ll_isp_ae_is_statistics_dma_monitor_enabled(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.dma_base_num,
                            LL_ISP_AE_MNT_EN_MASK,
                            LL_ISP_AE_MNT_EN_SHIFT) != 0U;
}

/**
 * @brief Enable histogram DMA monitor logic.
 * @param ispx ISP register block pointer.
 * @note Set HIST_MNT_EN to 1.
 */
static inline void ll_isp_ae_enable_histogram_dma_monitor(isp_regs_t *ispx)
{
    ispx->ae.dma_base_num |= LL_ISP_AE_HIST_MNT_EN_MASK;
}

/**
 * @brief Disable histogram DMA monitor logic.
 * @param ispx ISP register block pointer.
 * @note Clear HIST_MNT_EN to 0.
 */
static inline void ll_isp_ae_disable_histogram_dma_monitor(isp_regs_t *ispx)
{
    ispx->ae.dma_base_num &= ~LL_ISP_AE_HIST_MNT_EN_MASK;
}

/**
 * @brief Check whether histogram DMA monitor logic is enabled.
 * @param ispx ISP register block pointer.
 * @return true when HIST_MNT_EN is set, otherwise false.
 */
static inline bool ll_isp_ae_is_histogram_dma_monitor_enabled(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.dma_base_num,
                            LL_ISP_AE_HIST_MNT_EN_MASK,
                            LL_ISP_AE_HIST_MNT_EN_SHIFT) != 0U;
}

/**
 * @brief Enable interrupt-improve frame dropping mode.
 * @param ispx ISP register block pointer.
 * @note When enabled, hardware drops new incoming frame data until the current
 *       frame interrupt is completed. When disabled, hardware drops the
 *       current frame statistics and starts the new frame.
 */
static inline void ll_isp_ae_enable_interrupt_improve_drop(isp_regs_t *ispx)
{
    ispx->ae.dma_base_num |= LL_ISP_AE_INT_IMPRV_EN_MASK;
}

/**
 * @brief Disable interrupt-improve frame dropping mode.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_ae_disable_interrupt_improve_drop(isp_regs_t *ispx)
{
    ispx->ae.dma_base_num &= ~LL_ISP_AE_INT_IMPRV_EN_MASK;
}

/**
 * @brief Check whether interrupt-improve frame dropping mode is enabled.
 * @param ispx ISP register block pointer.
 * @return true when INT_IMPRV_EN is set, otherwise false.
 */
static inline bool ll_isp_ae_is_interrupt_improve_drop_enabled(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.dma_base_num,
                            LL_ISP_AE_INT_IMPRV_EN_MASK,
                            LL_ISP_AE_INT_IMPRV_EN_SHIFT) != 0U;
}

/**
 * @brief Program AE DMA external priority field.
 * @param ispx ISP register block pointer.
 * @param priority EXT_PRIO field value, 0 through 3.
 */
static inline void ll_isp_ae_set_statistics_dma_priority(isp_regs_t *ispx, uint8_t priority)
{
    ispx->ae.dma_base_num = im_field_write_32(ispx->ae.dma_base_num,
                                              LL_ISP_AE_EXT_PRIO_MASK,
                                              LL_ISP_AE_EXT_PRIO_SHIFT,
                                              priority);
}

/**
 * @brief Get AE DMA external priority field.
 * @param ispx ISP register block pointer.
 * @return EXT_PRIO field value, 0 through 3.
 */
static inline uint32_t ll_isp_ae_get_statistics_dma_priority(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.dma_base_num,
                            LL_ISP_AE_EXT_PRIO_MASK,
                            LL_ISP_AE_EXT_PRIO_SHIFT);
}

/**
 * @brief Program histogram DMA external priority field.
 * @param ispx ISP register block pointer.
 * @param priority HIST_EXT_PRIO field value, 0 through 3.
 */
static inline void ll_isp_ae_set_histogram_dma_priority(isp_regs_t *ispx, uint8_t priority)
{
    ispx->ae.dma_base_num = im_field_write_32(ispx->ae.dma_base_num,
                                              LL_ISP_AE_HIST_EXT_PRIO_MASK,
                                              LL_ISP_AE_HIST_EXT_PRIO_SHIFT,
                                              priority);
}

/**
 * @brief Get histogram DMA external priority field.
 * @param ispx ISP register block pointer.
 * @return HIST_EXT_PRIO field value, 0 through 3.
 */
static inline uint32_t ll_isp_ae_get_histogram_dma_priority(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.dma_base_num,
                            LL_ISP_AE_HIST_EXT_PRIO_MASK,
                            LL_ISP_AE_HIST_EXT_PRIO_SHIFT);
}

/**
 * @brief Enable drop-frame back-pressure mode.
 * @param ispx ISP register block pointer.
 * @note When enabled, hardware blocks the pipeline until the current frame
 *       interrupt is completed. When disabled, hardware drops the current
 *       frame statistics and starts the new frame.
 */
static inline void ll_isp_ae_enable_drop_frame_backpressure(isp_regs_t *ispx)
{
    ispx->ae.dma_base_num |= LL_ISP_AE_DROP_FRM_EN_MASK;
}

/**
 * @brief Disable drop-frame back-pressure mode.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_ae_disable_drop_frame_backpressure(isp_regs_t *ispx)
{
    ispx->ae.dma_base_num &= ~LL_ISP_AE_DROP_FRM_EN_MASK;
}

/**
 * @brief Check whether drop-frame back-pressure mode is enabled.
 * @param ispx ISP register block pointer.
 * @return true when DROP_FRM_EN is set, otherwise false.
 */
static inline bool ll_isp_ae_is_drop_frame_backpressure_enabled(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.dma_base_num,
                            LL_ISP_AE_DROP_FRM_EN_MASK,
                            LL_ISP_AE_DROP_FRM_EN_SHIFT) != 0U;
}

/**
 * @brief Read raw DMA_INFO register.
 * @param ispx ISP register block pointer.
 * @return Raw DMA_INFO register value.
 */
static inline uint32_t ll_isp_ae_read_dma_info_raw(const isp_regs_t *ispx)
{
    return ispx->ae.dma_info;
}

/**
 * @brief Read histogram current valid DMA base index.
 * @param ispx ISP register block pointer.
 * @return HIST_CUR_BASE field value, 0 through 3.
 */
static inline uint32_t ll_isp_ae_read_histogram_current_base(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.dma_info,
                            LL_ISP_AE_HIST_CUR_BASE_MASK,
                            LL_ISP_AE_HIST_CUR_BASE_SHIFT);
}

/**
 * @brief Read AE statistic current valid DMA base index.
 * @param ispx ISP register block pointer.
 * @return CUR_BASE field value, 0 through 3.
 */
static inline uint32_t ll_isp_ae_read_statistics_current_base(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.dma_info,
                            LL_ISP_AE_CUR_BASE_MASK,
                            LL_ISP_AE_CUR_BASE_SHIFT);
}

/**
 * @brief Read AE internal frame counter.
 * @param ispx ISP register block pointer.
 * @return FRAME_NUM field value, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_read_frame_number(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.dma_info,
                            LL_ISP_AE_FRAME_NUM_MASK,
                            LL_ISP_AE_FRAME_NUM_SHIFT);
}

/**
 * @brief Read AE DMA stop acknowledge state.
 * @param ispx ISP register block pointer.
 * @return true when DMA_STOP_ACK is set, otherwise false.
 * @note DMA_STOP_ACK is 1 when AE DMA stop has been acknowledged.
 */
static inline bool ll_isp_ae_is_dma_stop_acknowledged(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.dma_info,
                            LL_ISP_AE_DMA_STOP_ACK_MASK,
                            LL_ISP_AE_DMA_STOP_ACK_SHIFT) != 0U;
}

/**
 * @brief Read AE statistic DMA write-size mismatch state.
 * @param ispx ISP register block pointer.
 * @return true when DMA_MISMATCH is set, otherwise false.
 */
static inline bool ll_isp_ae_is_statistics_dma_mismatched(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.dma_info,
                            LL_ISP_AE_DMA_MISMATCH_MASK,
                            LL_ISP_AE_DMA_MISMATCH_SHIFT) != 0U;
}

/**
 * @brief Read histogram DMA write-size mismatch state.
 * @param ispx ISP register block pointer.
 * @return true when HIST_DMA_MISMATCH is set, otherwise false.
 */
static inline bool ll_isp_ae_is_histogram_dma_mismatched(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.dma_info,
                            LL_ISP_AE_HIST_DMA_MISMATCH_MASK,
                            LL_ISP_AE_HIST_DMA_MISMATCH_SHIFT) != 0U;
}

/**
 * @brief Program specific-area horizontal start coordinate.
 * @param ispx ISP register block pointer.
 * @param start SPEC_ZONE_START field value, 0 through 0xFFF.
 */
static inline void ll_isp_ae_set_specific_horizontal_start(isp_regs_t *ispx,
                                                           uint32_t start)
{
    ispx->ae.spec_zone_hsize = im_field_write_32(ispx->ae.spec_zone_hsize,
                                                 LL_ISP_AE_SPEC_ZONE_START_MASK,
                                                 LL_ISP_AE_SPEC_ZONE_START_SHIFT,
                                                 start);
}

/**
 * @brief Get specific-area horizontal start coordinate.
 * @param ispx ISP register block pointer.
 * @return SPEC_ZONE_START field value, 0 through 0xFFF.
 */
static inline uint32_t ll_isp_ae_get_specific_horizontal_start(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.spec_zone_hsize,
                            LL_ISP_AE_SPEC_ZONE_START_MASK,
                            LL_ISP_AE_SPEC_ZONE_START_SHIFT);
}

/**
 * @brief Program specific-area horizontal end coordinate.
 * @param ispx ISP register block pointer.
 * @param end SPEC_ZONE_END field value, 0 through 0xFFF.
 */
static inline void ll_isp_ae_set_specific_horizontal_end(isp_regs_t *ispx, uint32_t end)
{
    ispx->ae.spec_zone_hsize = im_field_write_32(ispx->ae.spec_zone_hsize,
                                                 LL_ISP_AE_SPEC_ZONE_END_MASK,
                                                 LL_ISP_AE_SPEC_ZONE_END_SHIFT,
                                                 end);
}

/**
 * @brief Get specific-area horizontal end coordinate.
 * @param ispx ISP register block pointer.
 * @return SPEC_ZONE_END field value, 0 through 0xFFF.
 */
static inline uint32_t ll_isp_ae_get_specific_horizontal_end(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.spec_zone_hsize,
                            LL_ISP_AE_SPEC_ZONE_END_MASK,
                            LL_ISP_AE_SPEC_ZONE_END_SHIFT);
}

/**
 * @brief Program specific-area vertical start coordinate.
 * @param ispx ISP register block pointer.
 * @param start SPEC_ZONE_START field value, 0 through 0xFFF.
 */
static inline void ll_isp_ae_set_specific_vertical_start(isp_regs_t *ispx, uint32_t start)
{
    ispx->ae.spec_zone_vsize = im_field_write_32(ispx->ae.spec_zone_vsize,
                                                 LL_ISP_AE_SPEC_ZONE_START_MASK,
                                                 LL_ISP_AE_SPEC_ZONE_START_SHIFT,
                                                 start);
}

/**
 * @brief Get specific-area vertical start coordinate.
 * @param ispx ISP register block pointer.
 * @return SPEC_ZONE_START field value, 0 through 0xFFF.
 */
static inline uint32_t ll_isp_ae_get_specific_vertical_start(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.spec_zone_vsize,
                            LL_ISP_AE_SPEC_ZONE_START_MASK,
                            LL_ISP_AE_SPEC_ZONE_START_SHIFT);
}

/**
 * @brief Program specific-area vertical end coordinate.
 * @param ispx ISP register block pointer.
 * @param end SPEC_ZONE_END field value, 0 through 0xFFF.
 */
static inline void ll_isp_ae_set_specific_vertical_end(isp_regs_t *ispx, uint32_t end)
{
    ispx->ae.spec_zone_vsize = im_field_write_32(ispx->ae.spec_zone_vsize,
                                                 LL_ISP_AE_SPEC_ZONE_END_MASK,
                                                 LL_ISP_AE_SPEC_ZONE_END_SHIFT,
                                                 end);
}

/**
 * @brief Get specific-area vertical end coordinate.
 * @param ispx ISP register block pointer.
 * @return SPEC_ZONE_END field value, 0 through 0xFFF.
 */
static inline uint32_t ll_isp_ae_get_specific_vertical_end(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.spec_zone_vsize,
                            LL_ISP_AE_SPEC_ZONE_END_MASK,
                            LL_ISP_AE_SPEC_ZONE_END_SHIFT);
}

/**
 * @brief Program specific-area input frame number.
 * @param ispx ISP register block pointer.
 * @param frame_number SPEC_FRAME_NUM field value, 0 through 0xFF.
 */
static inline void ll_isp_ae_set_specific_frame_number_in(isp_regs_t *ispx,
                                                          uint8_t frame_number)
{
    ispx->ae.spec_frame_num_in = im_field_write_32(ispx->ae.spec_frame_num_in,
                                                   LL_ISP_AE_SPEC_FRAME_NUM_MASK,
                                                   LL_ISP_AE_SPEC_FRAME_NUM_SHIFT,
                                                   frame_number);
}

/**
 * @brief Get specific-area input frame number.
 * @param ispx ISP register block pointer.
 * @return SPEC_FRAME_NUM field value, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_get_specific_frame_number_in(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.spec_frame_num_in,
                            LL_ISP_AE_SPEC_FRAME_NUM_MASK,
                            LL_ISP_AE_SPEC_FRAME_NUM_SHIFT);
}

/**
 * @brief Read specific-area output frame number.
 * @param ispx ISP register block pointer.
 * @return SPEC_FRAME_NUM field value, 0 through 0xFF.
 */
static inline uint32_t ll_isp_ae_read_specific_frame_number_out(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.spec_frame_num_out,
                            LL_ISP_AE_SPEC_FRAME_NUM_MASK,
                            LL_ISP_AE_SPEC_FRAME_NUM_SHIFT);
}

/**
 * @brief Read specific-area dark-pixel sum.
 * @param ispx ISP register block pointer.
 * @return SPEC_SUM value, 0 through 0x0FFFFFFF.
 */
static inline uint32_t ll_isp_ae_read_specific_dark_sum(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.spec_sum_dark,
                            LL_ISP_AE_SPEC_SUM_MASK,
                            LL_ISP_AE_SPEC_SUM_SHIFT);
}

/**
 * @brief Read specific-area middle-pixel sum.
 * @param ispx ISP register block pointer.
 * @return SPEC_SUM value, 0 through 0x0FFFFFFF.
 */
static inline uint32_t ll_isp_ae_read_specific_mid_sum(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.spec_sum_mid,
                            LL_ISP_AE_SPEC_SUM_MASK,
                            LL_ISP_AE_SPEC_SUM_SHIFT);
}

/**
 * @brief Read specific-area saturated-pixel sum.
 * @param ispx ISP register block pointer.
 * @return SPEC_SUM value, 0 through 0x0FFFFFFF.
 */
static inline uint32_t ll_isp_ae_read_specific_saturation_sum(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.spec_sum_sat,
                            LL_ISP_AE_SPEC_SUM_MASK,
                            LL_ISP_AE_SPEC_SUM_SHIFT);
}

/**
 * @brief Read specific-area dark-pixel count.
 * @param ispx ISP register block pointer.
 * @return SPEC_CNT value, 0 through 0xFFFFF.
 */
static inline uint32_t ll_isp_ae_read_specific_dark_count(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.spec_cnt_dark,
                            LL_ISP_AE_SPEC_CNT_MASK,
                            LL_ISP_AE_SPEC_CNT_SHIFT);
}

/**
 * @brief Read specific-area saturated-pixel count.
 * @param ispx ISP register block pointer.
 * @return SPEC_CNT value, 0 through 0xFFFFF.
 */
static inline uint32_t ll_isp_ae_read_specific_saturation_count(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.spec_cnt_sat,
                            LL_ISP_AE_SPEC_CNT_MASK,
                            LL_ISP_AE_SPEC_CNT_SHIFT);
}

/**
 * @brief Enable RAM-busy back-pressure mode.
 * @param ispx ISP register block pointer.
 * @note When enabled, AE blocks the pipeline when the ping-pong RAM is full.
 *       When disabled, RAM refresh can cause frame or statistic loss.
 */
static inline void ll_isp_ae_enable_ram_busy_backpressure(isp_regs_t *ispx)
{
    ispx->ae.ram_busy_en |= LL_ISP_AE_RAM_BUSY_EN_MASK;
}

/**
 * @brief Disable RAM-busy back-pressure mode.
 * @param ispx ISP register block pointer.
 */
static inline void ll_isp_ae_disable_ram_busy_backpressure(isp_regs_t *ispx)
{
    ispx->ae.ram_busy_en &= ~LL_ISP_AE_RAM_BUSY_EN_MASK;
}

/**
 * @brief Check whether RAM-busy back-pressure mode is enabled.
 * @param ispx ISP register block pointer.
 * @return true when RAM_BUSY_EN is set, otherwise false.
 */
static inline bool ll_isp_ae_is_ram_busy_backpressure_enabled(const isp_regs_t *ispx)
{
    return im_field_read_32(ispx->ae.ram_busy_en,
                            LL_ISP_AE_RAM_BUSY_EN_MASK,
                            LL_ISP_AE_RAM_BUSY_EN_SHIFT) != 0U;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_ISP_AE_H */
