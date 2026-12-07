/**
 * @file jpege_regs.h
 * @brief G32S10 JPEGE base address, register layout, and bit helpers.
 */
#ifndef G32S10_JPEGE_REGS_H
#define G32S10_JPEGE_REGS_H

#include <stddef.h>

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 JPEGE register layout.
 */
struct jpege_regs {
    __IO uint32_t trig;                         /**< 0x000 Trigger, reset, and shadow control. */
    __IO uint32_t ctrl;                         /**< 0x004 Encoder mode and quantization control. */
    __IO uint32_t nmcu;                         /**< 0x008 Frame MCU count minus one. */
    __IO uint32_t frm_info;                     /**< 0x00C Source frame width and height. */
    __IO uint32_t line_strd;                    /**< 0x010 Source frame line stride. */
    __IO uint32_t rawy_addr;                    /**< 0x014 Source Y/RAWY plane start address. */
    __IO uint32_t rawc_addr;                    /**< 0x018 Source UV plane address for NV12/YUV420; unused for YUV422/Bayer. */
    __IO uint32_t format_ctrl;                  /**< 0x01C Format and AXI read control. */
    __IO uint32_t wrap;                         /**< 0x020 OCM wrap pixel block count. */
    __IO uint32_t marker;                       /**< 0x024 Restart marker control. */
    __IO uint32_t code_pix_total;               /**< 0x028 Encoded pixel total after alignment. */
    __IO uint32_t post_rdy_key0;                /**< 0x02C Post-ready debug key 0. */
    __IO uint32_t post_rdy_key1;                /**< 0x030 Post-ready debug key 1. */
    __IO uint32_t bs_addr;                      /**< 0x034 Bitstream output start address. */
    __IO uint32_t timeout_thrd;                 /**< 0x038 Frame timeout threshold. */
    uint32_t reserved_0[1];                     /**< 0x03C Reserved. */
    __I  uint32_t version_num;                  /**< 0x040 RTL version number. */
    uint32_t reserved_1[47];                    /**< 0x044-0x0FC Reserved. */
    __I  uint32_t glb_stat;                     /**< 0x100 Frame status and bitstream length. */
    __I  uint32_t glb_fsm;                      /**< 0x104 Global FSM debug state. */
    __I  uint32_t glb_fe_frm_cnt;               /**< 0x108 Front-end frame counter. */
    __IO uint32_t intr_enable;                  /**< 0x10C Interrupt enable bits. */
    __I  uint32_t intr_stat;                    /**< 0x110 Interrupt status bits. */
    __O  uint32_t intr_clr;                     /**< 0x114 Interrupt clear bits. */
    __I  uint32_t debug_rt_line_end_cnt;        /**< 0x118 Runtime line-end counters. */
    __I  uint32_t debug_fe_line_end_cnt;        /**< 0x11C Frame-end latched line-end counters. */
    __I  uint32_t debug_rbuf_stat;              /**< 0x120 Read-buffer status. */
    __I  uint32_t debug_bsb_stat;               /**< 0x124 Bitstream buffer status. */
    __I  uint32_t debug_key_info;               /**< 0x128 Core key signal status. */
    __IO uint32_t debug_bs_idx;                 /**< 0x12C Bitstream debug read index. */
    __I  uint32_t debug_bs0_lf;                 /**< 0x130 Bitstream debug data low word. */
    __I  uint32_t debug_bs0_hf;                 /**< 0x134 Bitstream debug data high word. */
    uint32_t reserved_2[2];                     /**< 0x138-0x13C Reserved. */
    __IO uint32_t debug_etc_addr;               /**< 0x140 ETC debug read address. */
    __IO uint32_t debug_etc_info;               /**< 0x144 ETC debug read control. */
    __I  uint32_t debug_etc_rdata0;             /**< 0x148 ETC debug read data 0. */
    __I  uint32_t debug_etc_rdata1;             /**< 0x14C ETC debug read data 1. */
    __I  uint32_t debug_etc_stat;               /**< 0x150 ETC debug status. */
    __I  uint32_t debug_wrap_idx;               /**< 0x154 OCM wrap index status. */
    __I  uint32_t debug_frm_y_addr;             /**< 0x158 Current frame Y address. */
    __I  uint32_t debug_frm_c_addr;             /**< 0x15C Current frame UV address. */
    __I  uint32_t debug_rt_arrdy_unresp_cnt;    /**< 0x160 Runtime AR-ready no-response counter. */
    __I  uint32_t debug_fe_arrdy_unresp_cnt;    /**< 0x164 FE AR-ready no-response counter. */
    __I  uint32_t debug_rt_rvld_unresp_cnt;     /**< 0x168 Runtime R-valid no-response counter. */
    __I  uint32_t debug_fe_rvld_unresp_cnt;     /**< 0x16C Frame-end R-valid no-response counter. */
    __I  uint32_t debug_rt_isp_work_cycle;      /**< 0x170 Runtime ISP work-cycle counter. */
    __I  uint32_t debug_fe_isp_work_cycle;      /**< 0x174 Frame-end ISP work-cycle counter. */
    __I  uint32_t debug_rt_wait_isp_cycle;      /**< 0x178 Runtime ISP wait-cycle counter. */
    __I  uint32_t debug_fe_wait_isp_cycle;      /**< 0x17C Frame-end ISP wait-cycle counter. */
    __I  uint32_t debug_rt_buf_full_cnt;        /**< 0x180 Runtime buffer-full counter. */
    __I  uint32_t debug_fe_buf_full_cnt;        /**< 0x184 Frame-end buffer-full counter. */
    __I  uint32_t debug_rt_awrdy_unresp_cnt;    /**< 0x188 Runtime AW-ready no-response counter. */
    __I  uint32_t debug_fe_awrdy_unresp_cnt;    /**< 0x18C FE AW-ready no-response counter. */
    __I  uint32_t debug_rt_work_cycle;          /**< 0x190 Runtime work-cycle counter. */
    __I  uint32_t debug_fe_work_cycle;          /**< 0x194 Frame-end work-cycle counter. */
    __I  uint32_t debug_rt_coredis_cycle;       /**< 0x198 Runtime core-disable cycle counter. */
    __I  uint32_t debug_fe_coredis_cycle;       /**< 0x19C Frame-end core-disable cycle counter. */
    __I  uint32_t debug_rt_ddr_cnt;             /**< 0x1A0 Runtime DDR transaction counter. */
    __I  uint32_t debug_fe_ddr_cnt;             /**< 0x1A4 Frame-end DDR transaction counter. */
    __I  uint32_t debug_ddr_rlst_cnt;           /**< 0x1A8 DDR read-last counter. */
    __I  uint32_t debug_rt_rbuf_out_cnt;        /**< 0x1AC Runtime read-buffer output counter. */
    __I  uint32_t debug_fe_rbuf_out_cnt;        /**< 0x1B0 Frame-end read-buffer output counter. */
    __I  uint32_t debug_fsm_rst_cnt;            /**< 0x1B4 FSM reset counter. */
    __I  uint32_t debug_exi_stat;               /**< 0x1B8 EXI debug status. */
    __I  uint32_t debug_rt_overflow_info;       /**< 0x1BC Runtime overflow debug information. */
    __I  uint32_t debug_fe_overflow_info;       /**< 0x1C0 Frame-end overflow debug information. */
    __I  uint32_t debug_frm_start_cnt;          /**< 0x1C4 Frame-start counter. */
    __I  uint32_t debug_intc_cnt;               /**< 0x1C8 Interrupt counter. */
    __I  uint32_t debug_rt_intc_info;           /**< 0x1CC Runtime interrupt debug information. */
    __I  uint32_t debug_fe_intc_info;           /**< 0x1D0 Frame-end interrupt debug information. */
    __I  uint32_t debug_rt_bs_len;              /**< 0x1D4 Runtime BSB input bitstream length. */
    __I  uint32_t debug_rt_bs_tail;             /**< 0x1D8 Runtime BSB output bitstream tail. */
    __I  uint32_t debug_rst_key_info;           /**< 0x1DC Reset-latched key signal information. */
    __I  uint32_t debug_bus_stop_info;          /**< 0x1E0 Bus-stop debug information. */
    uint32_t reserved_3[71];                    /**< 0x1E4-0x2FC Reserved. */
    __IO uint32_t qt_base_tab[32];              /**< 0x300-0x37C Hardware QP base table. */
    uint32_t reserved_4[32];                    /**< 0x380-0x3FC Reserved. */
    __IO uint32_t qt_tab[384];                  /**< 0x400-0x9FC Software quantization table. */
};

/** @brief JPEGE register block type. */
typedef struct jpege_regs jpege_regs_t;

/** @brief JPEGE register instance. */
#define JPEGE                                   ((jpege_regs_t *)(uintptr_t)JPEGE_IOBASE)

/** @name TRIG(0x000) bit helpers
 *  @{ */
#define JPEGE_FRM_END_CYCLES_SHIFT              (16U)
#define JPEGE_FRM_END_CYCLES_MASK               ((uint32_t)0xFFFFU << JPEGE_FRM_END_CYCLES_SHIFT)
#define JPEGE_SW_SEQ_RST_REGS_SHIFT             (12U)
#define JPEGE_SW_SEQ_RST_REGS_MASK              ((uint32_t)1U << JPEGE_SW_SEQ_RST_REGS_SHIFT)
#define JPEGE_SW_RESET_CYCLE_SHIFT              (8U)
#define JPEGE_SW_RESET_CYCLE_MASK               ((uint32_t)0xFU << JPEGE_SW_RESET_CYCLE_SHIFT)
#define JPEGE_SHADOW_NEXT_START_EN_SHIFT        (7U)
#define JPEGE_SHADOW_NEXT_START_EN_MASK         ((uint32_t)1U << JPEGE_SHADOW_NEXT_START_EN_SHIFT)
#define JPEGE_SHADOW_NEXT_END_EN_SHIFT          (6U)
#define JPEGE_SHADOW_NEXT_END_EN_MASK           ((uint32_t)1U << JPEGE_SHADOW_NEXT_END_EN_SHIFT)
#define JPEGE_SHADOW_CUR_EN_SHIFT               (5U)
#define JPEGE_SHADOW_CUR_EN_MASK                ((uint32_t)1U << JPEGE_SHADOW_CUR_EN_SHIFT)
#define JPEGE_SHADOW_FLAG_SHIFT                 (4U)
#define JPEGE_SHADOW_FLAG_MASK                  ((uint32_t)1U << JPEGE_SHADOW_FLAG_SHIFT)
#define JPEGE_SW_FSM_RESET_SHIFT                (3U)
#define JPEGE_SW_FSM_RESET_MASK                 ((uint32_t)1U << JPEGE_SW_FSM_RESET_SHIFT)
#define JPEGE_SW_SEQ_RESET_SHIFT                (2U)
#define JPEGE_SW_SEQ_RESET_MASK                 ((uint32_t)1U << JPEGE_SW_SEQ_RESET_SHIFT)
#define JPEGE_SW_FRM_RESET_SHIFT                (1U)
#define JPEGE_SW_FRM_RESET_MASK                 ((uint32_t)1U << JPEGE_SW_FRM_RESET_SHIFT)
#define JPEGE_START_SHIFT                       (0U)
#define JPEGE_START_MASK                        ((uint32_t)1U << JPEGE_START_SHIFT)
/** @} */

/** @name CTRL(0x004) bit helpers
 *  @{ */
#define JPEGE_AUTO_MODE_SHIFT                   (31U)
#define JPEGE_AUTO_MODE_MASK                    ((uint32_t)1U << JPEGE_AUTO_MODE_SHIFT)
#define JPEGE_AUTO_RESET_SHIFT                  (30U)
#define JPEGE_AUTO_RESET_MASK                   ((uint32_t)1U << JPEGE_AUTO_RESET_SHIFT)
#define JPEGE_TABLE_MODE_SHIFT                  (29U)
#define JPEGE_TABLE_MODE_MASK                   ((uint32_t)1U << JPEGE_TABLE_MODE_SHIFT)
#define JPEGE_QP_SHIFT                          (22U)
#define JPEGE_QP_MASK                           ((uint32_t)0x7FU << JPEGE_QP_SHIFT)
#define JPEGE_QK_TAB_SEL_SHIFT                  (20U)
#define JPEGE_QK_TAB_SEL_MASK                   ((uint32_t)0x3U << JPEGE_QK_TAB_SEL_SHIFT)
#define JPEGE_TIME_OUT_EN_SHIFT                 (18U)
#define JPEGE_TIME_OUT_EN_MASK                  ((uint32_t)1U << JPEGE_TIME_OUT_EN_SHIFT)
#define JPEGE_AWLEN_SHIFT                       (16U)
#define JPEGE_AWLEN_MASK                        ((uint32_t)0x3U << JPEGE_AWLEN_SHIFT)
#define JPEGE_SAME_FRM_SEL_SHIFT                (15U)
#define JPEGE_SAME_FRM_SEL_MASK                 ((uint32_t)1U << JPEGE_SAME_FRM_SEL_SHIFT)
#define JPEGE_ISP_EN_SHIFT                      (14U)
#define JPEGE_ISP_EN_MASK                       ((uint32_t)1U << JPEGE_ISP_EN_SHIFT)
#define JPEGE_CROSS_4K_DIS_SHIFT                (13U)
#define JPEGE_CROSS_4K_DIS_MASK                 ((uint32_t)1U << JPEGE_CROSS_4K_DIS_SHIFT)
#define JPEGE_QT_V_SHIFT                        (10U)
#define JPEGE_QT_V_MASK                         ((uint32_t)0x3U << JPEGE_QT_V_SHIFT)
#define JPEGE_QT_U_SHIFT                        (6U)
#define JPEGE_QT_U_MASK                         ((uint32_t)0x3U << JPEGE_QT_U_SHIFT)
#define JPEGE_QT_Y_SHIFT                        (2U)
#define JPEGE_QT_Y_MASK                         ((uint32_t)0x3U << JPEGE_QT_Y_SHIFT)
/** @} */

/** @name MCU_NUMBER(0x008) bit helpers
 *  @{ */
#define JPEGE_FRM_MCU_NUMBER_SHIFT              (0U)
#define JPEGE_FRM_MCU_NUMBER_MASK               ((uint32_t)0x3FFFFFFU << JPEGE_FRM_MCU_NUMBER_SHIFT)
/** @} */

/** @name FRM_INFO(0x00C) bit helpers
 *  @{ */
#define JPEGE_FRM_HEIGHT_SHIFT                  (16U)
#define JPEGE_FRM_HEIGHT_MASK                   ((uint32_t)0xFFFFU << JPEGE_FRM_HEIGHT_SHIFT)
#define JPEGE_FRM_WIDTH_SHIFT                   (0U)
#define JPEGE_FRM_WIDTH_MASK                    ((uint32_t)0xFFFFU << JPEGE_FRM_WIDTH_SHIFT)
/** @} */

/** @name LINE_STRD(0x010) bit helpers
 *  @{ */
#define JPEGE_LINE_STRD_SHIFT                   (0U)
#define JPEGE_LINE_STRD_MASK                    ((uint32_t)0xFFFFU << JPEGE_LINE_STRD_SHIFT)
/** @} */

/** @name FORMAT_CTRL(0x01C) bit helpers
 *  @{ */
#define JPEGE_FORMAT_SEL_SHIFT                  (0U)
#define JPEGE_FORMAT_SEL_MASK                   ((uint32_t)0x3U << JPEGE_FORMAT_SEL_SHIFT)
#define JPEGE_BAYER_FORMAT_SHIFT                (2U)
#define JPEGE_BAYER_FORMAT_MASK                 ((uint32_t)0x3U << JPEGE_BAYER_FORMAT_SHIFT)
#define JPEGE_AR_OUTSTANDING_SHIFT              (4U)
#define JPEGE_AR_OUTSTANDING_MASK               ((uint32_t)0xFU << JPEGE_AR_OUTSTANDING_SHIFT)
/** @} */

/** @name WRAP(0x020) bit helpers
 *  @{ */
#define JPEGE_WRAP_SHIFT                        (0U)
#define JPEGE_WRAP_MASK                         ((uint32_t)0xFFU << JPEGE_WRAP_SHIFT)
/** @} */

/** @name MARKERS(0x024) bit helpers
 *  @{ */
#define JPEGE_MARKERS_ENABLE_SHIFT              (0U)
#define JPEGE_MARKERS_ENABLE_MASK               ((uint32_t)1U << JPEGE_MARKERS_ENABLE_SHIFT)
#define JPEGE_MARKERS_NUMBER_SHIFT              (16U)
#define JPEGE_MARKERS_NUMBER_MASK               ((uint32_t)0xFFFFU << JPEGE_MARKERS_NUMBER_SHIFT)
/** @} */

/** @name GLB_STAT(0x100) bit helpers
 *  @{ */
#define JPEGE_FRM_END_SHIFT                     (31U)
#define JPEGE_FRM_END_MASK                      ((uint32_t)1U << JPEGE_FRM_END_SHIFT)
#define JPEGE_QP_IN_CUR_FRAME_SHIFT             (24U)
#define JPEGE_QP_IN_CUR_FRAME_MASK              ((uint32_t)0x7FU << JPEGE_QP_IN_CUR_FRAME_SHIFT)
#define JPEGE_BS_LEN_SHIFT                      (0U)
#define JPEGE_BS_LEN_MASK                       ((uint32_t)0xFFFFFFU << JPEGE_BS_LEN_SHIFT)
/** @} */

/** @name GLB_FSM(0x104) bit helpers
 *  @{ */
#define JPEGE_RESET_FSM_DONE_SHIFT              (28U)
#define JPEGE_RESET_FSM_DONE_MASK               ((uint32_t)1U << JPEGE_RESET_FSM_DONE_SHIFT)
#define JPEGE_DHT_FSM_SHIFT                     (24U)
#define JPEGE_DHT_FSM_MASK                      ((uint32_t)0xFU << JPEGE_DHT_FSM_SHIFT)
#define JPEGE_DQT_FSM_SHIFT                     (20U)
#define JPEGE_DQT_FSM_MASK                      ((uint32_t)0xFU << JPEGE_DQT_FSM_SHIFT)
#define JPEGE_HEADER_FSM_SHIFT                  (16U)
#define JPEGE_HEADER_FSM_MASK                   ((uint32_t)0xFU << JPEGE_HEADER_FSM_SHIFT)
#define JPEGE_SLV_FSM1_SHIFT                    (12U)
#define JPEGE_SLV_FSM1_MASK                     ((uint32_t)0xFU << JPEGE_SLV_FSM1_SHIFT)
#define JPEGE_SLV_FSM0_SHIFT                    (8U)
#define JPEGE_SLV_FSM0_MASK                     ((uint32_t)0xFU << JPEGE_SLV_FSM0_SHIFT)
#define JPEGE_RESET_FSM_SHIFT                   (4U)
#define JPEGE_RESET_FSM_MASK                    ((uint32_t)0xFU << JPEGE_RESET_FSM_SHIFT)
#define JPEGE_CTRL_FSM_SHIFT                    (0U)
#define JPEGE_CTRL_FSM_MASK                     ((uint32_t)0xFU << JPEGE_CTRL_FSM_SHIFT)
/** @} */

/** @name GLB_FE_FRM_CNT(0x108) bit helpers
 *  @{ */
#define JPEGE_ISP_FE_FRM_CNT_SHIFT              (16U)
#define JPEGE_ISP_FE_FRM_CNT_MASK               ((uint32_t)0xFFFFU << JPEGE_ISP_FE_FRM_CNT_SHIFT)
#define JPEGE_FE_FRM_CNT_SHIFT                  (0U)
#define JPEGE_FE_FRM_CNT_MASK                   ((uint32_t)0xFFFFU << JPEGE_FE_FRM_CNT_SHIFT)
/** @} */

/** @name INTR_ENABLE(0x10C)/INTR_STAT(0x110)/INTR_CLR(0x114) bit helpers
 *  @{ */
#define JPEGE_TIMEOUT_INTERRUPT_SHIFT           (3U)
#define JPEGE_TIMEOUT_INTERRUPT_MASK            ((uint32_t)1U << JPEGE_TIMEOUT_INTERRUPT_SHIFT)
#define JPEGE_FRAME_START_ABNORMAL_SHIFT        (2U)
#define JPEGE_FRAME_START_ABNORMAL_MASK         ((uint32_t)1U << JPEGE_FRAME_START_ABNORMAL_SHIFT)
#define JPEGE_OVERFLOW_SHIFT                    (1U)
#define JPEGE_OVERFLOW_MASK                     ((uint32_t)1U << JPEGE_OVERFLOW_SHIFT)
#define JPEGE_FRAME_END_SHIFT                   (0U)
#define JPEGE_FRAME_END_MASK                    ((uint32_t)1U << JPEGE_FRAME_END_SHIFT)
#define JPEGE_ALL_INTR_MASK                     (JPEGE_TIMEOUT_INTERRUPT_MASK | \
                                                 JPEGE_FRAME_START_ABNORMAL_MASK | \
                                                 JPEGE_OVERFLOW_MASK | \
                                                 JPEGE_FRAME_END_MASK)
/** @} */

/** @name DEBUG_RT_LINE_END_CNT / DEBUG_FE_LINE_END_CNT(0x118-0x11C) bit helpers
 *  @{ */
#define JPEGE_FRM_LINE_END_CNT_SHIFT            (8U)
#define JPEGE_FRM_LINE_END_CNT_MASK             ((uint32_t)0xFFU << JPEGE_FRM_LINE_END_CNT_SHIFT)
#define JPEGE_READ_FRM_LINE_END_CNT_SHIFT       (0U)
#define JPEGE_READ_FRM_LINE_END_CNT_MASK        ((uint32_t)0xFFU << JPEGE_READ_FRM_LINE_END_CNT_SHIFT)
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* G32S10_JPEGE_REGS_H */
