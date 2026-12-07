/**
 * @file ll_mscaler.h
 * @brief Inline low-level helpers for the G32S10 MSCALER register block.
 */

#ifndef LL_MSCALER_H
#define LL_MSCALER_H

#include "mscaler_regs.h"
#include "im_mmio.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==========================================================================
 * SOFT_VERSION register (0x000)
 * ========================================================================== */

/**
 * @brief Read software version.
 * @return Raw SOFT_VERSION value.
 */
static inline uint32_t ll_mscaler_get_soft_version(void)
{
    return MSCALER->soft_version;
}

/* ==========================================================================
 * HARD_VERSION register (0x004)
 * ========================================================================== */

/**
 * @brief Read hardware version.
 * @return Raw HARD_VERSION value.
 */
static inline uint32_t ll_mscaler_get_hard_version(void)
{
    return MSCALER->hard_version;
}

/* ==========================================================================
 * CTRL register (0x010)
 * ========================================================================== */

/**
 * @brief Apply shadow register updates.
 *
 * SHD_CTRL is active high. CTRL value 0xFFFFFFFFU updates the shadowed
 * configuration.
 */
static inline void ll_mscaler_enable_shadow_ctrl(void)
{
    MSCALER->ctrl = 0xFFFFFFFFU;
}

/* ==========================================================================
 * TIZIANO_STOP register (0x014)
 * ========================================================================== */

/**
 * @brief Request Tiziano input stop.
 */
static inline void ll_mscaler_set_tiziano_stop(void)
{
    MSCALER->tiziano_stop |= MSCALER_TIZIANO_STOP_MASK;
}

/* ==========================================================================
 * ALL_REG_RST register (0x018)
 * ========================================================================== */

/**
 * @brief Assert all-register reset.
 */
static inline void ll_mscaler_set_all_reg_reset(void)
{
    MSCALER->all_reg_rst &= ~MSCALER_ALL_REG_RST_MASK;
}

/* ==========================================================================
 * CH_WORK_EN register (0x020)
 * ========================================================================== */

/**
 * @brief Enable MSCALER channel work.
 *
 * CH_WORK_EN value 1 enables MSCALER scaling.
 */
static inline void ll_mscaler_enable_channel_work(void)
{
    MSCALER->ch_work_en |= MSCALER_CH_WORK_EN_MASK;
}

/* ==========================================================================
 * COEF_FIX_EN register (0x034)
 * ========================================================================== */

/**
 * @brief Enable fixed resize coefficients.
 *
 * COEF_FIX_HRSZ_EN bit 0 and COEF_FIX_VRSZ_EN bit 4 are active high: value 1
 * enables fixed-point scaling in the horizontal and vertical directions.
 */
static inline void ll_mscaler_enable_coef_fix(void)
{
    MSCALER->coef_fix_en |= MSCALER_COEF_FIX_HRSZ_EN_MASK |
                            MSCALER_COEF_FIX_VRSZ_EN_MASK;
}

/* ==========================================================================
 * SRC_RSZ_SIZE register (0x040)
 * ========================================================================== */

/**
 * @brief Set source width.
 * @param width Source width.
 */
static inline void ll_mscaler_set_src_width(uint32_t width)
{
    im_mmio_field_write_32((uintptr_t)&MSCALER->src_rsz_size,
                           MSCALER_SRC_RSZ_SIZE_W_MASK,
                           MSCALER_SRC_RSZ_SIZE_W_SHIFT,
                           width);
}

/**
 * @brief Set source height.
 * @param height Source height.
 */
static inline void ll_mscaler_set_src_height(uint32_t height)
{
    im_mmio_field_write_32((uintptr_t)&MSCALER->src_rsz_size,
                           MSCALER_SRC_RSZ_SIZE_H_MASK,
                           MSCALER_SRC_RSZ_SIZE_H_SHIFT,
                           height);
}

/**
 * @brief Set source size.
 * @param width Source width.
 * @param height Source height.
 */
static inline void ll_mscaler_set_src_size(uint32_t width,
                                           uint32_t height)
{
    ll_mscaler_set_src_width(width);
    ll_mscaler_set_src_height(height);
}

/* ==========================================================================
 * RSZ_STEP_W register (0x048)
 * ========================================================================== */

/**
 * @brief Set horizontal resize step.
 * @param width Horizontal resize step value.
 *
 * width = (16384 * fcrop_width) / rsz_width, with no rounding.
 * Valid range: 0x00000-0x7FFFF.
 * Value 0x4000 means 1:1 horizontal scaling.
 */
static inline void ll_mscaler_set_resize_step_width(uint32_t width)
{
    im_mmio_field_write_32((uintptr_t)&MSCALER->rsz_step_w,
                           MSCALER_RSZ_STEP_W_MASK,
                           MSCALER_RSZ_STEP_W_SHIFT,
                           width);
}

/* ==========================================================================
 * RSZ_STEP_H register (0x04C)
 * ========================================================================== */

/**
 * @brief Set vertical resize step.
 * @param height Vertical resize step value.
 *
 * height = (16384 * fcrop_height) / rsz_height, with no rounding.
 * Valid range: 0x00000-0x7FFFF.
 * Value 0x4000 means 1:1 vertical scaling.
 */
static inline void ll_mscaler_set_resize_step_height(uint32_t height)
{
    im_mmio_field_write_32((uintptr_t)&MSCALER->rsz_step_h,
                           MSCALER_RSZ_STEP_H_MASK,
                           MSCALER_RSZ_STEP_H_SHIFT,
                           height);
}

/**
 * @brief Set horizontal and vertical resize steps.
 * @param width Horizontal resize step value.
 * @param height Vertical resize step value.
 */
static inline void ll_mscaler_set_resize_step(uint32_t width,
                                              uint32_t height)
{
    ll_mscaler_set_resize_step_width(width);
    ll_mscaler_set_resize_step_height(height);
}

/* ==========================================================================
 * RSZ_SIZE register (0x058)
 * ========================================================================== */

/**
 * @brief Set result width.
 * @param width Result width.
 */
static inline void ll_mscaler_set_result_width(uint32_t width)
{
    im_mmio_field_write_32((uintptr_t)&MSCALER->rsz_size,
                           MSCALER_RES_SIZE_W_MASK,
                           MSCALER_RES_SIZE_W_SHIFT,
                           width);
}

/**
 * @brief Set result height.
 * @param height Result height.
 */
static inline void ll_mscaler_set_result_height(uint32_t height)
{
    im_mmio_field_write_32((uintptr_t)&MSCALER->rsz_size,
                           MSCALER_RES_SIZE_H_MASK,
                           MSCALER_RES_SIZE_H_SHIFT,
                           height);
}

/**
 * @brief Set result size.
 * @param width Result width.
 * @param height Result height.
 */
static inline void ll_mscaler_set_result_size(uint32_t width,
                                              uint32_t height)
{
    ll_mscaler_set_result_width(width);
    ll_mscaler_set_result_height(height);
}

/* ==========================================================================
 * WORK_STAT register (0x060)
 * ========================================================================== */

/**
 * @brief Read work status.
 * @return Raw work status value.
 */
static inline uint32_t ll_mscaler_get_work_status(void)
{
    return im_mmio_field_read_32((uintptr_t)&MSCALER->work_stat,
                                 MSCALER_WORK_STAT_MASK,
                                 MSCALER_WORK_STAT_SHIFT);
}

/* ==========================================================================
 * OUT_FMT register (0x06C)
 * ========================================================================== */

/**
 * @brief Set output format.
 * @param out_fmt Output format: 0 only_y, 1 YUV420/NV12, 2 YUV422/YUYV.
 */
static inline void ll_mscaler_set_out_fmt(uint32_t out_fmt)
{
    im_mmio_field_write_32((uintptr_t)&MSCALER->out_fmt,
                           MSCALER_OUT_FMT_MASK,
                           MSCALER_OUT_FMT_SHIFT,
                           out_fmt);
}

/* ==========================================================================
 * DMAOUT_Y_WR_ADDR register (0x07C)
 * ========================================================================== */

/**
 * @brief Set DMA output Y-plane address.
 * @param dmaout_addr DMA output Y-plane address, 8-byte aligned.
 */
static inline void ll_mscaler_set_dmaout_y_addr(uint32_t dmaout_addr)
{
    MSCALER->dmaout_y_addr = dmaout_addr;
}

/* ==========================================================================
 * DMAOUT_Y_WR_STRIDE register (0x080)
 * ========================================================================== */

/**
 * @brief Set DMA output Y-plane stride.
 * @param dmaout_stride DMA output Y-plane stride, 8-byte aligned.
 */
static inline void ll_mscaler_set_dmaout_y_stride(uint32_t dmaout_stride)
{
    im_mmio_field_write_32((uintptr_t)&MSCALER->dmaout_y_stride,
                           MSCALER_DMAOUT_Y_WR_STRIDE_MASK,
                           MSCALER_DMAOUT_Y_WR_STRIDE_SHIFT,
                           dmaout_stride);
}

/* ==========================================================================
 * DMAOUT_UV_WR_ADDR register (0x08C)
 * ========================================================================== */

/**
 * @brief Set DMA output UV-plane address.
 * @param dmaout_addr DMA output UV-plane address, 8-byte aligned.
 */
static inline void ll_mscaler_set_dmaout_uv_addr(uint32_t dmaout_addr)
{
    MSCALER->dmaout_uv_addr = dmaout_addr;
}

/* ==========================================================================
 * DMAOUT_UV_WR_STRIDE register (0x090)
 * ========================================================================== */

/**
 * @brief Set DMA output UV-plane stride.
 * @param dmaout_stride DMA output UV-plane stride, 8-byte aligned.
 */
static inline void ll_mscaler_set_dmaout_uv_stride(uint32_t dmaout_stride)
{
    im_mmio_field_write_32((uintptr_t)&MSCALER->dmaout_uv_stride,
                           MSCALER_DMAOUT_UV_WR_STRIDE_MASK,
                           MSCALER_DMAOUT_UV_WR_STRIDE_SHIFT,
                           dmaout_stride);
}

/* ==========================================================================
 * CUB_W and CUB_WS registers (0x094-0x098)
 * ========================================================================== */

/**
 * @brief Set cubic interpolation parameters.
 * @param msca_scale_paras Cubic parameter array with 6 entries.
 */
static inline void ll_mscaler_set_algo_cub(const int32_t msca_scale_paras[])
{
    im_mmio_field_write_32((uintptr_t)&MSCALER->cub_w,
                           MSCALER_CUB_W_X1_MASK,
                           MSCALER_CUB_W_X1_SHIFT,
                           msca_scale_paras[0]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->cub_w,
                           MSCALER_CUB_W_X2_MASK,
                           MSCALER_CUB_W_X2_SHIFT,
                           msca_scale_paras[1]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->cub_ws,
                           MSCALER_CUB_W_Y1_MASK,
                           MSCALER_CUB_W_Y1_SHIFT,
                           msca_scale_paras[2]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->cub_ws,
                           MSCALER_CUB_W_Y2_MASK,
                           MSCALER_CUB_W_Y2_SHIFT,
                           msca_scale_paras[3]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->cub_ws,
                           MSCALER_CUB_WS_A_MASK,
                           MSCALER_CUB_WS_A_SHIFT,
                           msca_scale_paras[4]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->cub_ws,
                           MSCALER_CUB_WS_B_MASK,
                           MSCALER_CUB_WS_B_SHIFT,
                           msca_scale_paras[5]);
}

/* ==========================================================================
 * COEF_HCORE registers (0x09C-0x0BC)
 * ========================================================================== */

/**
 * @brief Set H-core filter coefficients.
 * @param msca_scale_ctl_h H-core control coefficients.
 * @param msca_lanczos_h H-core Lanczos coefficients.
 */
static inline void ll_mscaler_set_algo_coef_h(const int16_t msca_scale_ctl_h[],
                                              const int16_t msca_lanczos_h[])
{
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_hcore_0_1,
                           MSCALER_COEF_CORE_LOW_MASK,
                           MSCALER_COEF_CORE_LOW_SHIFT,
                           msca_scale_ctl_h[0]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_hcore_0_1,
                           MSCALER_COEF_CORE_HIGH_MASK,
                           MSCALER_COEF_CORE_HIGH_SHIFT,
                           msca_scale_ctl_h[1]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_hcore_2_3,
                           MSCALER_COEF_CORE_LOW_MASK,
                           MSCALER_COEF_CORE_LOW_SHIFT,
                           msca_scale_ctl_h[2]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_hcore_2_3,
                           MSCALER_COEF_CORE_HIGH_MASK,
                           MSCALER_COEF_CORE_HIGH_SHIFT,
                           msca_scale_ctl_h[3]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_hcore_4_5,
                           MSCALER_COEF_CORE_LOW_MASK,
                           MSCALER_COEF_CORE_LOW_SHIFT,
                           msca_lanczos_h[4]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_hcore_4_5,
                           MSCALER_COEF_CORE_HIGH_MASK,
                           MSCALER_COEF_CORE_HIGH_SHIFT,
                           msca_lanczos_h[5]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_hcore_6_7,
                           MSCALER_COEF_CORE_LOW_MASK,
                           MSCALER_COEF_CORE_LOW_SHIFT,
                           msca_lanczos_h[6]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_hcore_6_7,
                           MSCALER_COEF_CORE_HIGH_MASK,
                           MSCALER_COEF_CORE_HIGH_SHIFT,
                           msca_lanczos_h[7]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_hcore_8_9,
                           MSCALER_COEF_CORE_LOW_MASK,
                           MSCALER_COEF_CORE_LOW_SHIFT,
                           msca_lanczos_h[8]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_hcore_8_9,
                           MSCALER_COEF_CORE_HIGH_MASK,
                           MSCALER_COEF_CORE_HIGH_SHIFT,
                           msca_lanczos_h[9]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_hcore_10_11,
                           MSCALER_COEF_CORE_LOW_MASK,
                           MSCALER_COEF_CORE_LOW_SHIFT,
                           msca_lanczos_h[10]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_hcore_10_11,
                           MSCALER_COEF_CORE_HIGH_MASK,
                           MSCALER_COEF_CORE_HIGH_SHIFT,
                           msca_lanczos_h[11]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_hcore_12_13,
                           MSCALER_COEF_CORE_LOW_MASK,
                           MSCALER_COEF_CORE_LOW_SHIFT,
                           msca_lanczos_h[12]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_hcore_12_13,
                           MSCALER_COEF_CORE_HIGH_MASK,
                           MSCALER_COEF_CORE_HIGH_SHIFT,
                           msca_lanczos_h[13]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_hcore_14_15,
                           MSCALER_COEF_CORE_LOW_MASK,
                           MSCALER_COEF_CORE_LOW_SHIFT,
                           msca_lanczos_h[14]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_hcore_14_15,
                           MSCALER_COEF_CORE_HIGH_MASK,
                           MSCALER_COEF_CORE_HIGH_SHIFT,
                           msca_lanczos_h[15]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_hcore_16,
                           MSCALER_COEF_HCORE_16_MASK,
                           MSCALER_COEF_HCORE_16_SHIFT,
                           msca_lanczos_h[16]);
}

/* ==========================================================================
 * COEF_WCORE registers (0x0C0-0x0E0)
 * ========================================================================== */

/**
 * @brief Set W-core filter coefficients.
 * @param msca_scale_ctl_w W-core control coefficients.
 * @param msca_lanczos_w W-core Lanczos coefficients.
 */
static inline void ll_mscaler_set_algo_coef_w(const int16_t msca_scale_ctl_w[],
                                              const int16_t msca_lanczos_w[])
{
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_wcore_0_1,
                           MSCALER_COEF_CORE_LOW_MASK,
                           MSCALER_COEF_CORE_LOW_SHIFT,
                           msca_scale_ctl_w[0]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_wcore_0_1,
                           MSCALER_COEF_CORE_HIGH_MASK,
                           MSCALER_COEF_CORE_HIGH_SHIFT,
                           msca_scale_ctl_w[1]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_wcore_2_3,
                           MSCALER_COEF_CORE_LOW_MASK,
                           MSCALER_COEF_CORE_LOW_SHIFT,
                           msca_scale_ctl_w[2]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_wcore_2_3,
                           MSCALER_COEF_CORE_HIGH_MASK,
                           MSCALER_COEF_CORE_HIGH_SHIFT,
                           msca_scale_ctl_w[3]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_wcore_4_5,
                           MSCALER_COEF_CORE_LOW_MASK,
                           MSCALER_COEF_CORE_LOW_SHIFT,
                           msca_lanczos_w[4]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_wcore_4_5,
                           MSCALER_COEF_CORE_HIGH_MASK,
                           MSCALER_COEF_CORE_HIGH_SHIFT,
                           msca_lanczos_w[5]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_wcore_6_7,
                           MSCALER_COEF_CORE_LOW_MASK,
                           MSCALER_COEF_CORE_LOW_SHIFT,
                           msca_lanczos_w[6]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_wcore_6_7,
                           MSCALER_COEF_CORE_HIGH_MASK,
                           MSCALER_COEF_CORE_HIGH_SHIFT,
                           msca_lanczos_w[7]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_wcore_8_9,
                           MSCALER_COEF_CORE_LOW_MASK,
                           MSCALER_COEF_CORE_LOW_SHIFT,
                           msca_lanczos_w[8]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_wcore_8_9,
                           MSCALER_COEF_CORE_HIGH_MASK,
                           MSCALER_COEF_CORE_HIGH_SHIFT,
                           msca_lanczos_w[9]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_wcore_10_11,
                           MSCALER_COEF_CORE_LOW_MASK,
                           MSCALER_COEF_CORE_LOW_SHIFT,
                           msca_lanczos_w[10]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_wcore_10_11,
                           MSCALER_COEF_CORE_HIGH_MASK,
                           MSCALER_COEF_CORE_HIGH_SHIFT,
                           msca_lanczos_w[11]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_wcore_12_13,
                           MSCALER_COEF_CORE_LOW_MASK,
                           MSCALER_COEF_CORE_LOW_SHIFT,
                           msca_lanczos_w[12]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_wcore_12_13,
                           MSCALER_COEF_CORE_HIGH_MASK,
                           MSCALER_COEF_CORE_HIGH_SHIFT,
                           msca_lanczos_w[13]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_wcore_14_15,
                           MSCALER_COEF_CORE_LOW_MASK,
                           MSCALER_COEF_CORE_LOW_SHIFT,
                           msca_lanczos_w[14]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_wcore_14_15,
                           MSCALER_COEF_CORE_HIGH_MASK,
                           MSCALER_COEF_CORE_HIGH_SHIFT,
                           msca_lanczos_w[15]);
    im_mmio_field_write_32((uintptr_t)&MSCALER->coef_wcore_16,
                           MSCALER_COEF_WCORE_16_MASK,
                           MSCALER_COEF_WCORE_16_SHIFT,
                           msca_lanczos_w[16]);
}

/* ==========================================================================
 * RDMA_Y_ADDR register (0x0E8)
 * ========================================================================== */

/**
 * @brief Set RDMA Y-plane address.
 * @param rdma_addr RDMA Y-plane address, 8-byte aligned.
 */
static inline void ll_mscaler_set_rdma_y_addr(uint32_t rdma_addr)
{
    MSCALER->rdma_y_addr = rdma_addr;
}

/* ==========================================================================
 * RDMA_Y_STRIDE register (0x0EC)
 * ========================================================================== */

/**
 * @brief Set RDMA Y-plane stride.
 * @param rdma_stride RDMA Y-plane stride, 8-byte aligned.
 */
static inline void ll_mscaler_set_rdma_y_stride(uint32_t rdma_stride)
{
    im_mmio_field_write_32((uintptr_t)&MSCALER->rdma_y_stride,
                           MSCALER_RDMA_Y_STRIDE_MASK,
                           MSCALER_RDMA_Y_STRIDE_SHIFT,
                           rdma_stride);
}

/* ==========================================================================
 * RDMA_UV_ADDR register (0x0F0)
 * ========================================================================== */

/**
 * @brief Set RDMA UV-plane address.
 * @param rdma_addr RDMA UV-plane address, 8-byte aligned.
 */
static inline void ll_mscaler_set_rdma_uv_addr(uint32_t rdma_addr)
{
    MSCALER->rdma_uv_addr = rdma_addr;
}

/* ==========================================================================
 * RDMA_UV_STRIDE register (0x0F4)
 * ========================================================================== */

/**
 * @brief Set RDMA UV-plane stride.
 * @param rdma_stride RDMA UV-plane stride, 8-byte aligned.
 */
static inline void ll_mscaler_set_rdma_uv_stride(uint32_t rdma_stride)
{
    im_mmio_field_write_32((uintptr_t)&MSCALER->rdma_uv_stride,
                           MSCALER_RDMA_UV_STRIDE_MASK,
                           MSCALER_RDMA_UV_STRIDE_SHIFT,
                           rdma_stride);
}

/* ==========================================================================
 * Plane address and stride helpers (0x07C-0x0F4)
 * ========================================================================== */

/**
 * @brief Set Y-plane addresses.
 * @param rdma_addr RDMA Y-plane address.
 * @param dmaout_addr DMA output Y-plane address.
 */
static inline void ll_mscaler_set_y_addr(uint32_t rdma_addr,
                                         uint32_t dmaout_addr)
{
    ll_mscaler_set_rdma_y_addr(rdma_addr);
    ll_mscaler_set_dmaout_y_addr(dmaout_addr);
}

/**
 * @brief Set UV-plane addresses.
 * @param rdma_addr RDMA UV-plane address.
 * @param dmaout_addr DMA output UV-plane address.
 */
static inline void ll_mscaler_set_uv_addr(uint32_t rdma_addr,
                                          uint32_t dmaout_addr)
{
    ll_mscaler_set_rdma_uv_addr(rdma_addr);
    ll_mscaler_set_dmaout_uv_addr(dmaout_addr);
}

/**
 * @brief Set Y-plane strides.
 * @param rdma_stride RDMA Y-plane stride.
 * @param dmaout_stride DMA output Y-plane stride.
 */
static inline void ll_mscaler_set_y_stride(uint32_t rdma_stride,
                                           uint32_t dmaout_stride)
{
    ll_mscaler_set_rdma_y_stride(rdma_stride);
    ll_mscaler_set_dmaout_y_stride(dmaout_stride);
}

/**
 * @brief Set UV-plane strides.
 * @param rdma_stride RDMA UV-plane stride.
 * @param dmaout_stride DMA output UV-plane stride.
 */
static inline void ll_mscaler_set_uv_stride(uint32_t rdma_stride,
                                            uint32_t dmaout_stride)
{
    ll_mscaler_set_rdma_uv_stride(rdma_stride);
    ll_mscaler_set_dmaout_uv_stride(dmaout_stride);
}

/* ==========================================================================
 * OUT_BUFF_NUM register (0x100)
 * ========================================================================== */

/**
 * @brief Set output buffer line count.
 * @param out_buff_num Output buffer line count.
 *
 * When linked with JPEG, configure this to at least half the image height;
 * otherwise, configure it to the image height.
 */
static inline void ll_mscaler_set_out_buff_num(uint32_t out_buff_num)
{
    im_mmio_field_write_32((uintptr_t)&MSCALER->out_buff_num,
                           MSCALER_OUT_BUFF_NUM_MASK,
                           MSCALER_OUT_BUFF_NUM_SHIFT,
                           out_buff_num);
}

/* ==========================================================================
 * OUT_BLINE_NUM register (0x104)
 * ========================================================================== */

/**
 * @brief Set JPEG add-signal line threshold.
 * @param out_bline_num JPEG add-signal line threshold: 16 for NV12/YUV420,
 *                      8 for Y-only/YUYV(YUV422).
 */
static inline void ll_mscaler_set_out_bline_num(uint32_t out_bline_num)
{
    im_mmio_field_write_32((uintptr_t)&MSCALER->out_bline_num,
                           MSCALER_OUT_BLINE_NUM_MASK,
                           MSCALER_OUT_BLINE_NUM_SHIFT,
                           out_bline_num);
}

/**
 * @brief Set JPEG linkage counters.
 * @param out_buff_num Output buffer line count.
 * @param out_bline_num JPEG add-signal line threshold.
 */
static inline void ll_mscaler_set_linkage_jpeg(uint32_t out_buff_num,
                                               uint32_t out_bline_num)
{
    ll_mscaler_set_out_buff_num(out_buff_num);
    ll_mscaler_set_out_bline_num(out_bline_num);
}

/* ==========================================================================
 * RDMA_ENABLE register (0x10C)
 * ========================================================================== */

/**
 * @brief Enable RDMA input.
 *
 * RDMA_ENABLE value 1 enables input and starts the MSCALER module.
 */
static inline void ll_mscaler_enable_rdma(void)
{
    MSCALER->rdma_enable |= MSCALER_RDMA_ENABLE_MASK;
}

/* ==========================================================================
 * INT_COMMON_0 registers (0x220-0x22C)
 * ========================================================================== */

/**
 * @brief Enable one interrupt bit.
 * @param shift Interrupt bit index.
 */
static inline void ll_mscaler_enable_interrupt(uint32_t shift)
{
    MSCALER->int_common_0_en |= ((uint32_t)1U << shift);
}

/**
 * @brief Read interrupt status bits.
 * @return Raw interrupt status value.
 */
static inline uint32_t ll_mscaler_get_interrupt_info(void)
{
    return MSCALER->int_common_0_info;
}

/**
 * @brief Clear one interrupt bit.
 * @param shift Interrupt bit index.
 */
static inline void ll_mscaler_clear_interrupt(uint32_t shift)
{
    MSCALER->int_common_0_clr |= ((uint32_t)1U << shift);
}

/**
 * @brief Clear reported interrupt status bits.
 * @param status Interrupt status mask to clear.
 *
 * Only the frame-end bit is cleared.
 */
static inline void ll_mscaler_clear_interrupt_status(uint32_t status)
{
    MSCALER->int_common_0_clr |= status & MSCALER_FRAME_END_MASK;
}

/**
 * @brief Mask one interrupt bit.
 * @param shift Interrupt bit index.
 */
static inline void ll_mscaler_enable_interrupt_mask(uint32_t shift)
{
    MSCALER->int_common_0_mask |= ((uint32_t)1U << shift);
}

/** @brief Enable the frame-end interrupt bit. */
static inline void ll_mscaler_enable_frame_end_intp(void)
{
    MSCALER->int_common_0_en |= MSCALER_FRAME_END_MASK;
}

/** @brief Clear the frame-end interrupt bit. */
static inline void ll_mscaler_set_frame_end_clear(void)
{
    MSCALER->int_common_0_clr |= MSCALER_FRAME_END_MASK;
}

/** @brief Mask the frame-end interrupt bit. */
static inline void ll_mscaler_set_frame_end_mask(void)
{
    MSCALER->int_common_0_mask |= MSCALER_FRAME_END_MASK;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_MSCALER_H */
