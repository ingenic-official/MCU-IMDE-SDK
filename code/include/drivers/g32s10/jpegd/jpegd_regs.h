/**
 * @file jpegd_regs.h
 * @brief G32S10 JPEG decoder register layout and bit helpers.
 */
#ifndef G32S10_JPEGD_REGS_H
#define G32S10_JPEGD_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 JPEG decoder register layout.
 */
struct jpegd_regs {
    __IO uint32_t trig;                         /**< 0x000 Trigger and software reset control. */
    __IO uint32_t ctrl;                         /**< 0x004 Decode mode and table select control. */
    __IO uint32_t nmcu;                         /**< 0x008 Frame MCU count minus one. */
    __IO uint32_t frm_info;                     /**< 0x00C Aligned frame width and height. */
    __IO uint32_t line_strd;                    /**< 0x010 Output line stride. */
    __IO uint32_t rawy_addr;                    /**< 0x014 Output Y-plane base address. */
    __IO uint32_t rawc_addr;                    /**< 0x018 Output UV-plane base address. */
    __IO uint32_t bs_addr;                      /**< 0x01C Input bitstream base address. */
    __IO uint32_t timeout_thrd;                 /**< 0x020 Timeout threshold. */
    __IO uint32_t format_ctrl;                  /**< 0x024 Output pixel format select. */
    __IO uint32_t code_pix_total;               /**< 0x028 Decoded aligned pixel-byte total. */
    __IO uint32_t markers;                      /**< 0x02C Restart-marker control. */
    __IO uint32_t post_ready_key0;              /**< 0x030 Post-ready debug key 0. */
    __IO uint32_t post_ready_key1;              /**< 0x034 Post-ready debug key 1. */
    __I  uint32_t version_num;                  /**< 0x038 RTL version number. */
    __IO uint32_t intr_enable;                  /**< 0x03C Interrupt enable. */
    __I  uint32_t intr_stat;                    /**< 0x040 Interrupt status. */
    __O  uint32_t intr_clr;                     /**< 0x044 Interrupt clear. */
    uint32_t reserved_0[46];                    /**< 0x048-0x0FC Reserved. */
    __I  uint32_t glb_stat;                     /**< 0x100 Global decode status. */
    __I  uint32_t glb_fsm;                      /**< 0x104 Global FSM status. */
    __I  uint32_t debug_key_info;               /**< 0x108 Key decode signals. */
    __IO uint32_t debug_bs_idx;                 /**< 0x10C Bitstream debug index. */
    __I  uint32_t debug_bs0_lf;                 /**< 0x110 Indexed bitstream low word. */
    __I  uint32_t debug_bs0_hf;                 /**< 0x114 Indexed bitstream high word. */
    __IO uint32_t debug_raw_idx;                /**< 0x118 Raw-output debug index. */
    __I  uint32_t debug_raw_lf;                 /**< 0x11C Indexed raw-output low word. */
    __I  uint32_t debug_raw_hf;                 /**< 0x120 Indexed raw-output high word. */
    __I  uint32_t debug_etc_stat;               /**< 0x124 ETC debug status. */
    __I  uint32_t debug_rt_work_cycle;          /**< 0x128 Frame-reset work-cycle counter. */
    __I  uint32_t debug_fe_work_cycle;          /**< 0x12C Sequence-reset work-cycle counter. */
    __I  uint32_t debug_rt_coredis_cycle;       /**< 0x130 Frame-reset core-idle-cycle counter. */
    __I  uint32_t debug_fe_coredis_cycle;       /**< 0x134 Seq-reset core-idle-cycle counter. */
    __I  uint32_t debug_rt_ddr_cnt;             /**< 0x138 Frame-reset DDR read counters. */
    __I  uint32_t debug_fe_ddr_cnt;             /**< 0x13C Sequence-reset DDR read counters. */
    __I  uint32_t debug_fsm_rst_cnt;            /**< 0x140 Reset FSM counters. */
    __I  uint32_t debug_exi_stat0;              /**< 0x144 EXI debug status 0. */
    __I  uint32_t debug_exi_stat1;              /**< 0x148 EXI debug status 1. */
    __I  uint32_t debug_rst_key_info;           /**< 0x14C Reset-time key debug info. */
    __I  uint32_t debug_bus_stop_info;          /**< 0x150 Bus-stop debug info. */
    __I  uint32_t debug_etc_out_cnt;            /**< 0x154 ETC output count. */
    __I  uint32_t debug_exi_rawi_cnt;           /**< 0x158 EXI raw-input count. */
    __I  uint32_t debug_exi_rawo_cnt;           /**< 0x15C EXI raw-output count. */
    __I  uint32_t debug_etc_cnt;                /**< 0x160 ETC bus counters. */
    __I  uint32_t debug_exi0_cnt;               /**< 0x164 EXI write-address counters. */
    __I  uint32_t debug_exi1_cnt;               /**< 0x168 EXI write-response counters. */
    __I  uint32_t debug_exi2_cnt;               /**< 0x16C EXI write-length counter. */
    uint32_t reserved_1[100];                   /**< 0x170-0x2FC Reserved. */
    __IO uint32_t qt_tab_y[16];                 /**< 0x300-0x33C Quantization tables. */
    __IO uint32_t qt_tab_u[16];                 /**< 0x340-0x37C Quantization tables. */
    __IO uint32_t qt_tab_v[16];                 /**< 0x380-0x3BC Quantization tables. */
    uint32_t reserved_2[16];                    /**< 0x3C0-0x3FC Reserved. */
    __IO uint32_t huffmin[16];                  /**< 0x400-0x43C Huffman minimum tables. */
    uint32_t reserved_3[48];                    /**< 0x440-0x4FC Reserved. */
    __IO uint32_t huffbase[64];                 /**< 0x500-0x5FC Huffman base tables. */
    __IO uint32_t huffsymb[336];                /**< 0x600-0xB3C Huffman symbol tables. */
};

/** @brief JPEGD register block type. */
typedef struct jpegd_regs jpegd_regs_t;

/** @brief JPEGD register instance. */
#define JPEGD                                   ((jpegd_regs_t *)(uintptr_t)JPEGD_IOBASE)

/** @name TRIG(0x000) bit helpers
 *  @{ */
#define JPEGD_RESET_END_SHIFT                   (31U)
#define JPEGD_RESET_END_MASK                    ((uint32_t)1U << JPEGD_RESET_END_SHIFT)
#define JPEGD_SW_SEQ_RST_REGS_SHIFT             (8U)
#define JPEGD_SW_SEQ_RST_REGS_MASK              ((uint32_t)1U << JPEGD_SW_SEQ_RST_REGS_SHIFT)
#define JPEGD_SW_RESET_CYCLE_SHIFT              (4U)
#define JPEGD_SW_RESET_CYCLE_MASK               ((uint32_t)0xFU << JPEGD_SW_RESET_CYCLE_SHIFT)
#define JPEGD_SW_FSM_RESET_SHIFT                (3U)
#define JPEGD_SW_FSM_RESET_MASK                 ((uint32_t)1U << JPEGD_SW_FSM_RESET_SHIFT)
#define JPEGD_SW_SEQ_RESET_SHIFT                (2U)
#define JPEGD_SW_SEQ_RESET_MASK                 ((uint32_t)1U << JPEGD_SW_SEQ_RESET_SHIFT)
#define JPEGD_SW_FRM_RESET_SHIFT                (1U)
#define JPEGD_SW_FRM_RESET_MASK                 ((uint32_t)1U << JPEGD_SW_FRM_RESET_SHIFT)
#define JPEGD_START_SHIFT                       (0U)
#define JPEGD_START_MASK                        ((uint32_t)1U << JPEGD_START_SHIFT)
/** @} */

/** @name CTRL(0x004) bit helpers
 *  @{ */
#define JPEGD_CROSS_4K_DIS_SHIFT                (13U)
#define JPEGD_CROSS_4K_DIS_MASK                 ((uint32_t)1U << JPEGD_CROSS_4K_DIS_SHIFT)
#define JPEGD_TIME_OUT_EN_SHIFT                 (12U)
#define JPEGD_TIME_OUT_EN_MASK                  ((uint32_t)1U << JPEGD_TIME_OUT_EN_SHIFT)
#define JPEGD_QT_V_SHIFT                        (10U)
#define JPEGD_QT_V_MASK                         ((uint32_t)0x3U << JPEGD_QT_V_SHIFT)
#define JPEGD_HA_V_SHIFT                        (9U)
#define JPEGD_HA_V_MASK                         ((uint32_t)1U << JPEGD_HA_V_SHIFT)
#define JPEGD_HD_V_SHIFT                        (8U)
#define JPEGD_HD_V_MASK                         ((uint32_t)1U << JPEGD_HD_V_SHIFT)
#define JPEGD_QT_U_SHIFT                        (6U)
#define JPEGD_QT_U_MASK                         ((uint32_t)0x3U << JPEGD_QT_U_SHIFT)
#define JPEGD_HA_U_SHIFT                        (5U)
#define JPEGD_HA_U_MASK                         ((uint32_t)1U << JPEGD_HA_U_SHIFT)
#define JPEGD_HD_U_SHIFT                        (4U)
#define JPEGD_HD_U_MASK                         ((uint32_t)1U << JPEGD_HD_U_SHIFT)
#define JPEGD_QT_Y_SHIFT                        (2U)
#define JPEGD_QT_Y_MASK                         ((uint32_t)0x3U << JPEGD_QT_Y_SHIFT)
#define JPEGD_HA_Y_SHIFT                        (1U)
#define JPEGD_HA_Y_MASK                         ((uint32_t)1U << JPEGD_HA_Y_SHIFT)
#define JPEGD_HD_Y_SHIFT                        (0U)
#define JPEGD_HD_Y_MASK                         ((uint32_t)1U << JPEGD_HD_Y_SHIFT)
/** @} */

/** @name NMCU(0x008) bit helpers
 *  @{ */
#define JPEGD_FRM_MCU_NUMBER_SHIFT              (0U)
#define JPEGD_FRM_MCU_NUMBER_MASK               ((uint32_t)0x3FFFFFFU << JPEGD_FRM_MCU_NUMBER_SHIFT)
/** @} */

/** @name FRM_INFO(0x00C) bit helpers
 *  @{ */
#define JPEGD_FRM_HEIGHT_SHIFT                  (16U)
#define JPEGD_FRM_HEIGHT_MASK                   ((uint32_t)0xFFFFU << JPEGD_FRM_HEIGHT_SHIFT)
#define JPEGD_FRM_WIDTH_SHIFT                   (0U)
#define JPEGD_FRM_WIDTH_MASK                    ((uint32_t)0xFFFFU << JPEGD_FRM_WIDTH_SHIFT)
/** @} */

/** @name LINE_STRD(0x010) bit helpers
 *  @{ */
#define JPEGD_LINE_STRD_SHIFT                   (0U)
#define JPEGD_LINE_STRD_MASK                    ((uint32_t)0xFFFFU << JPEGD_LINE_STRD_SHIFT)
/** @} */

/** @name FORMAT_CTRL(0x024) bit helpers
 *  @{ */
#define JPEGD_FORMAT_SEL_SHIFT                  (0U)
#define JPEGD_FORMAT_SEL_MASK                   ((uint32_t)0x3U << JPEGD_FORMAT_SEL_SHIFT)
/** @} */

/** @name MARKERS(0x02C) bit helpers
 *  @{ */
#define JPEGD_MARKERS_ENABLE_SHIFT              (0U)
#define JPEGD_MARKERS_ENABLE_MASK               ((uint32_t)1U << JPEGD_MARKERS_ENABLE_SHIFT)
#define JPEGD_MARKERS_NUMBER_SHIFT              (16U)
#define JPEGD_MARKERS_NUMBER_MASK               ((uint32_t)0xFFFFU << JPEGD_MARKERS_NUMBER_SHIFT)
/** @} */

/** @name POST_RDY_KEY(0x030-0x034) magic values
 *  @{ */
#define JPEGD_POST_READY_KEY0_VALUE             ((uint32_t)0x01234567U)
#define JPEGD_POST_READY_KEY1_VALUE             ((uint32_t)0x76543210U)
/** @} */

/** @name INTR_ENABLE/INTR_STAT/INTR_CLR(0x03C-0x044) bit helpers
 *  @{ */
#define JPEGD_TIMEOUT_INTR_SHIFT                (1U)
#define JPEGD_TIMEOUT_INTR_MASK                 ((uint32_t)1U << JPEGD_TIMEOUT_INTR_SHIFT)
#define JPEGD_FRAME_END_INTR_SHIFT              (0U)
#define JPEGD_FRAME_END_INTR_MASK               ((uint32_t)1U << JPEGD_FRAME_END_INTR_SHIFT)
#define JPEGD_INTR_ALL_MASK                     (JPEGD_TIMEOUT_INTR_MASK | JPEGD_FRAME_END_INTR_MASK)
/** @} */

/** @name GLB_STAT(0x100) bit helpers
 *  @{ */
#define JPEGD_FRM_END_SHIFT                     (31U)
#define JPEGD_FRM_END_MASK                      ((uint32_t)1U << JPEGD_FRM_END_SHIFT)
#define JPEGD_RAW_LEN_SHIFT                     (0U)
#define JPEGD_RAW_LEN_MASK                      ((uint32_t)0xFFFFFFU << JPEGD_RAW_LEN_SHIFT)
/** @} */

/** @name GLB_FSM(0x104) bit helpers
 *  @{ */
#define JPEGD_RESET_FSM_DONE_SHIFT              (16U)
#define JPEGD_RESET_FSM_DONE_MASK               ((uint32_t)1U << JPEGD_RESET_FSM_DONE_SHIFT)
#define JPEGD_SLV_FSM1_SHIFT                    (12U)
#define JPEGD_SLV_FSM1_MASK                     ((uint32_t)0xFU << JPEGD_SLV_FSM1_SHIFT)
#define JPEGD_SLV_FSM0_SHIFT                    (8U)
#define JPEGD_SLV_FSM0_MASK                     ((uint32_t)0xFU << JPEGD_SLV_FSM0_SHIFT)
#define JPEGD_RESET_FSM_SHIFT                   (4U)
#define JPEGD_RESET_FSM_MASK                    ((uint32_t)0xFU << JPEGD_RESET_FSM_SHIFT)
#define JPEGD_CTRL_FSM_SHIFT                    (0U)
#define JPEGD_CTRL_FSM_MASK                     ((uint32_t)0xFU << JPEGD_CTRL_FSM_SHIFT)
/** @} */

/*
 * Debug registers at 0x108-0x16C are intentionally exposed only as raw
 * jpegd_regs_t fields. The normal driver configuration path does not program or
 * decode their subfields; enable JPEGD debug dump helpers when raw debug
 * register values are needed.
 */

#ifdef __cplusplus
}
#endif

#endif /* G32S10_JPEGD_REGS_H */
