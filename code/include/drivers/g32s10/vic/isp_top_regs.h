/**
 * @file isp_top_regs.h
 * @brief G32S10 TOP base addresses, register layout, and helpers.
 */
#ifndef G32S10_ISP_TOP_REGS_H
#define G32S10_ISP_TOP_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief TOP register base offset inside ISP. */
#define ISP_TOP_BASE_OFFSET 0x0000U

/**
 * @brief G32S10 TOP register layout.
 * @note TOP owns the first-stage Tiziano pipeline controls: reset, bypass,
 *       shadow commit, input format, frame size, AE statistic routing, and
 *       pipeline stop handling.
 */
struct isp_top_regs {
    __I uint32_t version;           /**< 0x0000 Hardware version identifier. */
    uint32_t reserved_0[7];         /**< 0x0004-0x001C Reserved. */
    __IO uint32_t con;              /**< 0x0020 Shadow write target selection. */
    __IO uint32_t rst;              /**< 0x0024 Function-register reset trigger. */
    uint32_t reserved_1[6];         /**< 0x0028-0x003C Reserved. */
    __IO uint32_t bypass;           /**< 0x0040 Pipeline module bypass control. */
    __IO uint32_t bypass1;          /**< 0x0044 Test-pattern bypass control. */
    __IO uint32_t reg_con;          /**< 0x0048 Shadow-register write selection bitmap. */
    uint32_t reserved_2[5];         /**< 0x004C-0x005C Reserved. */
    __IO uint32_t static_en;        /**< 0x0060 AE statistic and histogram path enable. */
    __IO uint32_t static_stop;      /**< 0x0064 AE statistic and histogram stop request. */
    __IO uint32_t static_rst;       /**< 0x0068 AE statistic and histogram reset trigger. */
    __IO uint32_t static_pos;       /**< 0x006C AE statistic pipeline tap selection. */
    uint32_t reserved_3[4];         /**< 0x0070-0x007C Reserved. */
    __IO uint32_t frm_size;         /**< 0x0080 Packed input frame height and width. */
    uint32_t reserved_4[1];         /**< 0x0084 Reserved. */
    __IO uint32_t bayer_type;       /**< 0x0088 Packed input data type and Bayer order. */
    uint32_t reserved_5[1];         /**< 0x008C Reserved. */
    __IO uint32_t line_space_0;     /**< 0x0090 IPC and normal output line spacing. */
    uint32_t reserved_6[27];        /**< 0x0094-0x00FC Reserved. */
    __IO uint32_t stop_con;         /**< 0x0100 Tiziano pipeline stop/reset request. */
    __I uint32_t stop_state;        /**< 0x0104 Tiziano pipeline stop/reset state. */
    uint32_t reserved_7[134];       /**< 0x0108-0x031C Reserved. */
    __IO uint32_t shd_test_ctrl;    /**< 0x0320 Shadow-register commit trigger. */
    uint32_t reserved_8[3];         /**< 0x0324-0x032C Reserved. */
    __IO uint32_t overflow_stop_en; /**< 0x0330 Overflow-triggered stop enable control. */
};

/** @brief TOP register block type. */
typedef struct isp_top_regs isp_top_regs_t;

/**
 * @brief CON (0x0020) shadow write target selection masks.
 * @note SHD_SEL selects whether register writes update the active register
 *       bank or the shadow register bank.
 */
#define ISP_TOP_SHD_SEL_SHIFT          12U
#define ISP_TOP_SHD_SEL_MASK           ((uint32_t)(0x1UL << ISP_TOP_SHD_SEL_SHIFT))

/**
 * @brief RST (0x0024) function-register reset trigger masks.
 * @note FUN_RST is a write-one trigger used to reset TOP function
 *       registers to their hardware-defined state.
 */
#define ISP_TOP_FUN_RST_SHIFT           2U
#define ISP_TOP_FUN_RST_MASK            ((uint32_t)(0x1UL << ISP_TOP_FUN_RST_SHIFT))

/**
 * @brief BYPASS (0x0040) DMSC bypass masks.
 * @note ISP_DMSC_BYPASS removes the DMSC stage from the TOP-controlled pipeline.
 */
#define ISP_TOP_DMSC_BYPASS_SHIFT       9U
#define ISP_TOP_DMSC_BYPASS_MASK        ((uint32_t)(0x1UL << ISP_TOP_DMSC_BYPASS_SHIFT))

/**
 * @brief BYPASS1 (0x0044) test-pattern bypass masks.
 * @note BYPASS1 controls whether raw, RGB, or YUV test-pattern data replaces
 *       the live pipeline data at each stage. A cleared bit enables the
 *       corresponding color-bar pattern.
 */
#define ISP_TOP_TPRAW_BYPASS_SHIFT      0U
#define ISP_TOP_TPRAW_BYPASS_MASK       ((uint32_t)(0x1UL << ISP_TOP_TPRAW_BYPASS_SHIFT))
#define ISP_TOP_TPRGB_BYPASS_SHIFT      1U
#define ISP_TOP_TPRGB_BYPASS_MASK       ((uint32_t)(0x1UL << ISP_TOP_TPRGB_BYPASS_SHIFT))
#define ISP_TOP_TPYUV_BYPASS_SHIFT      2U
#define ISP_TOP_TPYUV_BYPASS_MASK       ((uint32_t)(0x1UL << ISP_TOP_TPYUV_BYPASS_SHIFT))

/**
 * @brief REG_CON (0x0048) DMSC shadow write-selection masks.
 * @note REG_CON bit 9 selects whether DMSC writes update the shadow path.
 */
#define ISP_TOP_DMSC_WRITE_SEL_SHIFT    9U
#define ISP_TOP_DMSC_WRITE_SEL_MASK     ((uint32_t)(0x1UL << ISP_TOP_DMSC_WRITE_SEL_SHIFT))

/**
 * @brief STATIC_EN (0x0060) AE statistic path enable masks.
 * @note ISP_AE_STATIC_EN gates AE statistic collection; ISP_AE_HIST_EN gates AE
 *       histogram collection.
 */
#define ISP_TOP_AE_STATIC_EN_SHIFT      0U
#define ISP_TOP_AE_STATIC_EN_MASK       ((uint32_t)(0x1UL << ISP_TOP_AE_STATIC_EN_SHIFT))
#define ISP_TOP_AE_HIST_EN_SHIFT        1U
#define ISP_TOP_AE_HIST_EN_MASK         ((uint32_t)(0x1UL << ISP_TOP_AE_HIST_EN_SHIFT))

/**
 * @brief STATIC_STOP (0x0064) AE statistic path stop-request masks.
 * @note Setting a bit requests the corresponding AE statistic or histogram
 *       path to stop.
 */
#define ISP_TOP_AE_STATIC_STOP_SHIFT    0U
#define ISP_TOP_AE_STATIC_STOP_MASK     ((uint32_t)(0x1UL << ISP_TOP_AE_STATIC_STOP_SHIFT))
#define ISP_TOP_AE_HIST_STOP_SHIFT      1U
#define ISP_TOP_AE_HIST_STOP_MASK       ((uint32_t)(0x1UL << ISP_TOP_AE_HIST_STOP_SHIFT))

/**
 * @brief STATIC_RST (0x0068) AE statistic reset trigger masks.
 * @note ISP_AE_STATIC_RSTN triggers reset handling for AE statistic and histogram
 *       counters.
 */
#define ISP_TOP_AE_STATIC_RSTN_SHIFT    0U
#define ISP_TOP_AE_STATIC_RSTN_MASK     ((uint32_t)(0x1UL << ISP_TOP_AE_STATIC_RSTN_SHIFT))

/**
 * @brief STATIC_POS (0x006C) AE statistic tap-selection masks.
 * @note ISP_AE_POS_SEL selects the pipeline position sampled by the AE statistic
 *       engine.
 */
#define ISP_TOP_AE_POS_SEL_SHIFT        0U
#define ISP_TOP_AE_POS_SEL_MASK         ((uint32_t)(0x7UL << ISP_TOP_AE_POS_SEL_SHIFT))

/**
 * @brief FRM_SIZE (0x0080) packed frame-size masks.
 * @note HEIGHT occupies bits 15:0 and WIDTH occupies bits 31:16.
 */
#define ISP_TOP_HEIGHT_SHIFT            0U
#define ISP_TOP_HEIGHT_MASK             ((uint32_t)(0xFFFFUL << ISP_TOP_HEIGHT_SHIFT))
#define ISP_TOP_WIDTH_SHIFT             16U
#define ISP_TOP_WIDTH_MASK              ((uint32_t)(0xFFFFUL << ISP_TOP_WIDTH_SHIFT))

/**
 * @brief BAYER_TYPE (0x0088) input format masks.
 * @note BAYER_TYPE selects the Bayer color order; DATA_TYPE selects the input
 *       sample encoding.
 */
#define ISP_TOP_BAYER_TYPE_SHIFT        0U
#define ISP_TOP_BAYER_TYPE_MASK         ((uint32_t)(0x1FUL << ISP_TOP_BAYER_TYPE_SHIFT))
#define ISP_TOP_DATA_TYPE_SHIFT         8U
#define ISP_TOP_DATA_TYPE_MASK          ((uint32_t)(0x3UL << ISP_TOP_DATA_TYPE_SHIFT))

/**
 * @brief LINE_SPACE_0 (0x0090) packed line-spacing masks.
 * @note ISP_IPC_LINE_SPACE controls the IPC output spacing; NML_LINE_SPACE
 *       controls the normal output spacing.
 */
#define ISP_TOP_IPC_LINE_SPACE_SHIFT    0U
#define ISP_TOP_IPC_LINE_SPACE_MASK     ((uint32_t)(0xFFFFUL << ISP_TOP_IPC_LINE_SPACE_SHIFT))
#define ISP_TOP_NML_LINE_SPACE_SHIFT    16U
#define ISP_TOP_NML_LINE_SPACE_MASK     ((uint32_t)(0xFFFFUL << ISP_TOP_NML_LINE_SPACE_SHIFT))

/**
 * @brief STOP_CON (0x0100) Tiziano stop/reset request masks.
 * @note TIZIANO_STOP requests the TOP-controlled Tiziano pipeline to stop and
 *       enter reset handling.
 */
#define ISP_TOP_TIZIANO_STOP_SHIFT      0U
#define ISP_TOP_TIZIANO_STOP_MASK       ((uint32_t)(0x1UL << ISP_TOP_TIZIANO_STOP_SHIFT))

/**
 * @brief SHD_TEST_CTRL (0x0320) shadow commit trigger masks.
 * @note SHD_TRIGE triggers shadow-register values to take effect.
 */
#define ISP_TOP_SHD_TRIGE_SHIFT         0U
#define ISP_TOP_SHD_TRIGE_MASK          ((uint32_t)(0x1UL << ISP_TOP_SHD_TRIGE_SHIFT))

/**
 * @brief OVERFLOW_STOP_EN (0x0330) overflow stop-enable masks.
 * @note OVERFLOW_STOP_EN controls whether TOP requests a pipeline stop after an
 *       overflow event.
 */
#define ISP_TOP_OVERFLOW_STOP_EN_SHIFT  0U
#define ISP_TOP_OVERFLOW_STOP_EN_MASK   ((uint32_t)(0x1UL << ISP_TOP_OVERFLOW_STOP_EN_SHIFT))

#ifdef __cplusplus
}
#endif

#endif /* G32S10_ISP_TOP_REGS_H */
