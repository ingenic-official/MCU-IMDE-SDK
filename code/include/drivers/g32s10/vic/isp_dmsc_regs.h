/**
 * @file isp_dmsc_regs.h
 * @brief G32S10 DMSC base addresses, register layout, and helpers.
 */
#ifndef G32S10_ISP_DMSC_REGS_H
#define G32S10_ISP_DMSC_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief DMSC register base offset */
#define ISP_DMSC_BASE_OFFSET 0x4000U

/**
 * @brief G32S10 DMSC register layout.
 * @note DMSC converts Bayer RAW input to RGB and then applies RGB-to-YUV
 *       matrix, offset, and clip controls before passing data to the next
 *       pipeline stage. DEBUG registers expose FIFO occupancy and output
 *       timing state for bring-up.
 */
struct isp_dmsc_regs {
    __I uint32_t soft_version; /**< 0x4000 Software version identifier. */
    __I uint32_t hard_version; /**< 0x4004 Hardware version identifier. */
    uint32_t reserved_0[14];   /**< 0x4008-0x403C Reserved. */
    __IO uint32_t out_opt;     /**< 0x4040 Demosaic interpolation output option. */
    uint32_t reserved_2[2];    /**< 0x4044-0x4048 Reserved. */
    __IO uint32_t in_mode;     /**< 0x404C Input format, UV resolution mode, and R offset. */
    __IO uint32_t sub;         /**< 0x4050 G and B offset compensation. */
    __IO uint32_t par_0;       /**< 0x4054 RGB-to-Y matrix row. */
    __IO uint32_t par_1;       /**< 0x4058 RGB-to-U matrix row. */
    __IO uint32_t par_2;       /**< 0x405C RGB-to-V matrix row. */
    __IO uint32_t offset;      /**< 0x4060 Y and UV output offset compensation. */
    __IO uint32_t clip_minmax; /**< 0x4064 Y and UV output clipping range. */
    __I uint32_t debug_0;      /**< 0x4068 Output FIFO data and free count. */
    __I uint32_t debug_1;      /**< 0x406C Output state, FIFO flags, and input back-pressure. */
    uint32_t reserved_3[20];   /**< 0x4070-0x40BC Reserved. */
};

/** @brief DMSC register block type. */
typedef struct isp_dmsc_regs isp_dmsc_regs_t;

/**
 * @brief OUT_OPT (0x4040) demosaic output option masks.
 * @note OUT_OPT selects the interpolation/output strategy used by the RAW to
 *       RGB conversion stage.
 * @note 1 selects 2x2-window interpolation for R/G/B output; other values
 *       select 3x3-window interpolation for R/G/B output.
 */
#define LL_ISP_DMSC_OUT_OPT_SHIFT          0U
#define LL_ISP_DMSC_OUT_OPT_MASK           ((uint32_t)(0x3UL << LL_ISP_DMSC_OUT_OPT_SHIFT))

/**
 * @brief IN_MODE (0x404C) input mode, UV resolution, and R-offset masks.
 * @note INPUT_MODE selects the Bayer input interpretation. RESMODE_UV selects
 *       UV handling before the matrix path. R_OFFSET compensates the red
 *       channel before color conversion.
 */
#define LL_ISP_DMSC_INPUT_MODE_SHIFT       0U
#define LL_ISP_DMSC_INPUT_MODE_MASK        ((uint32_t)(1UL << LL_ISP_DMSC_INPUT_MODE_SHIFT))
#define LL_ISP_DMSC_RESMODE_UV_SHIFT       4U
#define LL_ISP_DMSC_RESMODE_UV_MASK        ((uint32_t)(0x7UL << LL_ISP_DMSC_RESMODE_UV_SHIFT))
#define LL_ISP_DMSC_R_OFFSET_SHIFT         16U
#define LL_ISP_DMSC_R_OFFSET_MASK          ((uint32_t)(0x1FFUL << LL_ISP_DMSC_R_OFFSET_SHIFT))

/**
 * @brief SUB (0x4050) G/B channel offset masks.
 * @note G_OFFSET and B_OFFSET compensate green and blue channels before the
 *       RGB-to-YUV matrix.
 */
#define LL_ISP_DMSC_G_OFFSET_SHIFT         0U
#define LL_ISP_DMSC_G_OFFSET_MASK          ((uint32_t)(0x1FFUL << LL_ISP_DMSC_G_OFFSET_SHIFT))
#define LL_ISP_DMSC_B_OFFSET_SHIFT         12U
#define LL_ISP_DMSC_B_OFFSET_MASK          ((uint32_t)(0x1FFUL << LL_ISP_DMSC_B_OFFSET_SHIFT))

/**
 * @brief PAR_0 (0x4054) RGB-to-Y matrix row masks.
 * @note MATRIX_00..02 are the packed coefficients for the Y output row.
 */
#define LL_ISP_DMSC_MATRIX_00_SHIFT        0U
#define LL_ISP_DMSC_MATRIX_00_MASK         ((uint32_t)(0x1FFUL << LL_ISP_DMSC_MATRIX_00_SHIFT))
#define LL_ISP_DMSC_MATRIX_01_SHIFT        10U
#define LL_ISP_DMSC_MATRIX_01_MASK         ((uint32_t)(0x3FFUL << LL_ISP_DMSC_MATRIX_01_SHIFT))
#define LL_ISP_DMSC_MATRIX_02_SHIFT        20U
#define LL_ISP_DMSC_MATRIX_02_MASK         ((uint32_t)(0xFFUL << LL_ISP_DMSC_MATRIX_02_SHIFT))

/**
 * @brief PAR_1 (0x4058) RGB-to-U matrix row masks.
 * @note MATRIX_10..12 are the packed coefficients for the U output row.
 */
#define LL_ISP_DMSC_MATRIX_10_SHIFT        0U
#define LL_ISP_DMSC_MATRIX_10_MASK         ((uint32_t)(0x1FFUL << LL_ISP_DMSC_MATRIX_10_SHIFT))
#define LL_ISP_DMSC_MATRIX_11_SHIFT        10U
#define LL_ISP_DMSC_MATRIX_11_MASK         ((uint32_t)(0x1FFUL << LL_ISP_DMSC_MATRIX_11_SHIFT))
#define LL_ISP_DMSC_MATRIX_12_SHIFT        20U
#define LL_ISP_DMSC_MATRIX_12_MASK         ((uint32_t)(0x3FFUL << LL_ISP_DMSC_MATRIX_12_SHIFT))

/**
 * @brief PAR_2 (0x405C) RGB-to-V matrix row masks.
 * @note MATRIX_20..22 are the packed coefficients for the V output row.
 */
#define LL_ISP_DMSC_MATRIX_20_SHIFT        0U
#define LL_ISP_DMSC_MATRIX_20_MASK         ((uint32_t)(0x3FFUL << LL_ISP_DMSC_MATRIX_20_SHIFT))
#define LL_ISP_DMSC_MATRIX_21_SHIFT        10U
#define LL_ISP_DMSC_MATRIX_21_MASK         ((uint32_t)(0x1FFUL << LL_ISP_DMSC_MATRIX_21_SHIFT))
#define LL_ISP_DMSC_MATRIX_22_SHIFT        20U
#define LL_ISP_DMSC_MATRIX_22_MASK         ((uint32_t)(0x1FFUL << LL_ISP_DMSC_MATRIX_22_SHIFT))

/**
 * @brief OFFSET (0x4060) output offset compensation masks.
 * @note Y_OFFSET and UV_OFFSET add post-matrix offsets before clipping.
 */
#define LL_ISP_DMSC_Y_OFFSET_SHIFT         0U
#define LL_ISP_DMSC_Y_OFFSET_MASK          ((uint32_t)(0xFFUL << LL_ISP_DMSC_Y_OFFSET_SHIFT))
#define LL_ISP_DMSC_UV_OFFSET_SHIFT        8U
#define LL_ISP_DMSC_UV_OFFSET_MASK         ((uint32_t)(0xFFUL << LL_ISP_DMSC_UV_OFFSET_SHIFT))

/**
 * @brief CLIP_MINMAX (0x4064) output clipping range masks.
 * @note Y and UV each have independent min/max clamp values after offset
 *       compensation.
 */
#define LL_ISP_DMSC_Y_CLIP_MIN_SHIFT       0U
#define LL_ISP_DMSC_Y_CLIP_MIN_MASK        ((uint32_t)(0xFFUL << LL_ISP_DMSC_Y_CLIP_MIN_SHIFT))
#define LL_ISP_DMSC_Y_CLIP_MAX_SHIFT       8U
#define LL_ISP_DMSC_Y_CLIP_MAX_MASK        ((uint32_t)(0xFFUL << LL_ISP_DMSC_Y_CLIP_MAX_SHIFT))
#define LL_ISP_DMSC_UV_CLIP_MIN_SHIFT      16U
#define LL_ISP_DMSC_UV_CLIP_MIN_MASK       ((uint32_t)(0xFFUL << LL_ISP_DMSC_UV_CLIP_MIN_SHIFT))
#define LL_ISP_DMSC_UV_CLIP_MAX_SHIFT      24U
#define LL_ISP_DMSC_UV_CLIP_MAX_MASK       ((uint32_t)(0xFFUL << LL_ISP_DMSC_UV_CLIP_MAX_SHIFT))

/**
 * @brief DEBUG_0 (0x4068) output FIFO occupancy masks.
 * @note DEBUG_0 reports stored-data count and free-entry count for the output
 *       FIFO.
 */
#define LL_ISP_DMSC_FIFO_DATA_NUM_SHIFT    0U
#define LL_ISP_DMSC_FIFO_DATA_NUM_MASK     ((uint32_t)(0x3UL << LL_ISP_DMSC_FIFO_DATA_NUM_SHIFT))
#define LL_ISP_DMSC_FIFO_FREE_NUM_SHIFT    16U
#define LL_ISP_DMSC_FIFO_FREE_NUM_MASK     ((uint32_t)(0x3UL << LL_ISP_DMSC_FIFO_FREE_NUM_SHIFT))

/**
 * @brief DEBUG_1 (0x406C) output state and FIFO flag masks.
 * @note DEBUG_1 reports the output state machine, FIFO error/full/empty flags,
 *       and the input back-pressure signal.
 */
#define LL_ISP_DMSC_TRANS_STATE_SHIFT      0U
#define LL_ISP_DMSC_TRANS_STATE_MASK       ((uint32_t)(0x3FUL << LL_ISP_DMSC_TRANS_STATE_SHIFT))
#define LL_ISP_DMSC_FIFO_UNDERFLOW_SHIFT   8U
#define LL_ISP_DMSC_FIFO_UNDERFLOW_MASK    ((uint32_t)(1UL << LL_ISP_DMSC_FIFO_UNDERFLOW_SHIFT))
#define LL_ISP_DMSC_FIFO_OVERFLOW_SHIFT    12U
#define LL_ISP_DMSC_FIFO_OVERFLOW_MASK     ((uint32_t)(1UL << LL_ISP_DMSC_FIFO_OVERFLOW_SHIFT))
#define LL_ISP_DMSC_FIFO_EMPTY_SHIFT       16U
#define LL_ISP_DMSC_FIFO_EMPTY_MASK        ((uint32_t)(1UL << LL_ISP_DMSC_FIFO_EMPTY_SHIFT))
#define LL_ISP_DMSC_FIFO_FULL_SHIFT        20U
#define LL_ISP_DMSC_FIFO_FULL_MASK         ((uint32_t)(1UL << LL_ISP_DMSC_FIFO_FULL_SHIFT))
#define LL_ISP_DMSC_I_BP_SHIFT             24U
#define LL_ISP_DMSC_I_BP_MASK              ((uint32_t)(1UL << LL_ISP_DMSC_I_BP_SHIFT))

#ifdef __cplusplus
}
#endif

#endif /* G32S10_ISP_DMSC_REGS_H */
