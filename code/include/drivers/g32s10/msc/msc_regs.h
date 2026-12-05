/**
 * @file msc_regs.h
 * @brief G32S10 MSC register layout, base addresses, bit masks, and enums.
 */
#ifndef G32S10_MSC_REGS_H
#define G32S10_MSC_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 MSC register layout.
 */
struct msc_regs {
    __IO uint32_t sdmasa_r;                     /**< 0x000 SDMA system address register. */
    __IO uint16_t blocksize_r;                  /**< 0x004 Block size register. */
    __IO uint16_t blockcount_r;                 /**< 0x006 Block count register. */
    __IO uint32_t argument_r;                   /**< 0x008 Argument register. */
    __IO uint16_t xfer_mode_r;                  /**< 0x00C Transfer mode register. */
    __IO uint16_t cmd_r;                        /**< 0x00E Command register. */
    __I  uint32_t resp01_r;                     /**< 0x010 Response 0/1 register. */
    __I  uint32_t resp23_r;                     /**< 0x014 Response 2/3 register. */
    __I  uint32_t resp45_r;                     /**< 0x018 Response 4/5 register. */
    __I  uint32_t resp67_r;                     /**< 0x01C Response 6/7 register. */
    __IO uint32_t buf_data_r;                   /**< 0x020 Buffer data port register. */
    __I  uint32_t pstate_reg;                   /**< 0x024 Present state register. */
    __IO uint8_t  host_ctrl1_r;                 /**< 0x028 Host control 1 register. */
    __IO uint8_t  pwr_ctrl_r;                   /**< 0x029 Power control register. */
    __IO uint8_t  bgap_ctrl_r;                  /**< 0x02A Block gap control register. */
    __IO uint8_t  wup_ctrl_r;                   /**< 0x02B Wakeup control register. */
    __IO uint16_t clk_ctrl_r;                   /**< 0x02C Clock control register. */
    __IO uint8_t  tout_ctrl_r;                  /**< 0x02E Timeout control register. */
    __IO uint8_t  sw_rst_r;                     /**< 0x02F Software reset register. */
    __IO uint16_t normal_int_stat_r;            /**< 0x030 Normal interrupt status register. */
    __IO uint16_t error_int_stat_r;             /**< 0x032 Error interrupt status register. */
    __IO uint16_t normal_int_stat_en_r;         /**< 0x034 Normal interrupt status enable register. */
    __IO uint16_t error_int_stat_en_r;          /**< 0x036 Error interrupt status enable register. */
    __IO uint16_t normal_int_signal_en_r;       /**< 0x038 Normal interrupt signal enable register. */
    __IO uint16_t error_int_signal_en_r;        /**< 0x03A Error interrupt signal enable register. */
    __I  uint16_t auto_cmd_stat_r;              /**< 0x03C Auto CMD status register. */
    __IO uint16_t host_ctrl2_r;                 /**< 0x03E Host control 2 register. */
    __I  uint32_t capabilities1_r;              /**< 0x040 Capabilities 1 register. */
    __I  uint32_t capabilities2_r;              /**< 0x044 Capabilities 2 register. */
    __I  uint32_t curr_capabilities1_r;         /**< 0x048 Current capabilities 1 register. */
    __I  uint32_t curr_capabilities2_r;         /**< 0x04C Current capabilities 2 register. */
    __O  uint16_t force_auto_cmd_stat_r;        /**< 0x050 Force event register for auto CMD error status register. */
    __O  uint16_t force_error_int_stat_r;       /**< 0x052 Force event register for error interrupt status register. */
    __I  uint32_t adma_err_stat_r;              /**< 0x054 ADMA error status register. */
    __IO uint32_t adma_sa_low_r;                /**< 0x058 ADMA system address low register. */
    __IO uint32_t adma_sa_high_r;               /**< 0x05C ADMA system address high register. */
    __I  uint16_t preset_init_r;                /**< 0x060 Preset value register for initialization. */
    __I  uint16_t preset_ds_r;                  /**< 0x062 Preset value register for DS mode. */
    __I  uint16_t preset_hs_r;                  /**< 0x064 Preset value register for HS mode. */
    __I  uint16_t preset_sdr12_r;               /**< 0x066 Preset value register for SDR12 mode. */
    __I  uint16_t preset_sdr25_r;               /**< 0x068 Preset value register for SDR25 mode. */
    __I  uint16_t preset_sdr50_r;               /**< 0x06A Preset value register for SDR50 mode. */
    __I  uint16_t preset_sdr104_r;              /**< 0x06C Preset value register for SDR104/HS200 mode. */
    __I  uint16_t preset_ddr50_r;               /**< 0x06E Preset value register for DDR50 mode. */
    uint32_t reserved_0[1];                     /**< 0x070 Reserved. */
    __I  uint16_t preset_uhs2_r;                /**< 0x074 Preset value register for UHS-II/HS400 mode. */
    uint16_t reserved_1[1];                     /**< 0x076 Reserved. */
    __IO uint32_t adma_id_low_r;                /**< 0x078 ADMA3 integrated descriptor address low register. */
    __IO uint32_t adma_id_high_r;               /**< 0x07C ADMA3 integrated descriptor address high register. */
    uint32_t reserved_2[31];                    /**< 0x080-0x0F8 Reserved. */
    __I  uint16_t slot_intr_status_r;           /**< 0x0FC Slot interrupt status register. */
    __I  uint16_t host_cntrl_vers_r;            /**< 0x0FE Host controller version register. */
    uint32_t reserved_3[256];                   /**< 0x100-0x4FC Reserved. */
    __I  uint32_t mshc_ver_id_r;                /**< 0x500 MSHC version ID register. */
    __I  uint32_t mshc_ver_type_r;              /**< 0x504 MSHC version type register. */
    __IO uint32_t mshc_ctrl_r;                  /**< 0x508 MSHC control register. */
    uint32_t reserved_7[8];                     /**< 0x50C-0x528 Reserved. */
    __IO uint32_t emmc_ctrl_r;                  /**< 0x52C EMMC control register. */
    uint32_t reserved_8[4];                     /**< 0x530-0x53C Reserved. */
    __IO uint32_t at_ctrl_r;                    /**< 0x540 Tuning and auto-tuning control register. */
    __IO uint32_t at_stat_r;                    /**< 0x544 Tuning and auto-tuning status register. */
    uint32_t reserved_9[2];                     /**< 0x548-0x54C Reserved. */
    __IO uint32_t lp_ctrl_r;                    /**< 0x550 Low-power control register. */
};

/** @brief MSC register block type. */
typedef struct msc_regs msc_regs_t;

/** @name MSC registers memory map base address macros
 *  @{
 */
#define MSC0    ((msc_regs_t *)(uintptr_t)MSC0_IOBASE)
#define MSC1    ((msc_regs_t *)(uintptr_t)MSC1_IOBASE)
/** @} */

/**
 * @brief SDMA boundary selector for BLOCKSIZE_R.SDMA_BUF_BDARY.
 */
typedef enum {
    MSC_SDMA_BOUNDARY_4K   = 0, /**< 4 KiB SDMA buffer boundary. */
    MSC_SDMA_BOUNDARY_8K   = 1, /**< 8 KiB SDMA buffer boundary. */
    MSC_SDMA_BOUNDARY_16K  = 2, /**< 16 KiB SDMA buffer boundary. */
    MSC_SDMA_BOUNDARY_32K  = 3, /**< 32 KiB SDMA buffer boundary. */
    MSC_SDMA_BOUNDARY_64K  = 4, /**< 64 KiB SDMA buffer boundary. */
    MSC_SDMA_BOUNDARY_128K = 5, /**< 128 KiB SDMA buffer boundary. */
    MSC_SDMA_BOUNDARY_256K = 6, /**< 256 KiB SDMA buffer boundary. */
    MSC_SDMA_BOUNDARY_512K = 7, /**< 512 KiB SDMA buffer boundary. */
} msc_sdma_boundary_t;

/**
 * @brief Response type selector used by XFER_MODE_R.RESP_TYPE response error checking.
 */
typedef enum {
    MSC_RESPONSE_CHECK_R1 = 0, /**< Check R1 memory-card response error bits. */
    MSC_RESPONSE_CHECK_R5 = 1, /**< Check R5 SDIO response error bits. */
} msc_response_check_type_t;

/**
 * @brief Automatic command selector for XFER_MODE_R.AUTO_CMD_EN.
 */
typedef enum {
    MSC_AUTO_COMMAND_DISABLED    = 0, /**< Do not issue an automatic command. */
    MSC_AUTO_COMMAND_CMD12       = 1, /**< Issue automatic CMD12. */
    MSC_AUTO_COMMAND_CMD23       = 2, /**< Issue automatic CMD23. */
    MSC_AUTO_COMMAND_AUTO_SELECT = 3, /**< Let hardware select CMD12 or CMD23. */
} msc_auto_command_t;

/**
 * @brief Command type selector for CMD_R.CMD_TYPE.
 */
typedef enum {
    MSC_COMMAND_TYPE_NORMAL  = 0, /**< Normal command. */
    MSC_COMMAND_TYPE_SUSPEND = 1, /**< Suspend command. */
    MSC_COMMAND_TYPE_RESUME  = 2, /**< Resume command. */
    MSC_COMMAND_TYPE_ABORT   = 3, /**< Abort command. */
} msc_command_type_t;

/**
 * @brief Expected card response selector for CMD_R.RESP_TYPE_SEL.
 */
typedef enum {
    MSC_RESPONSE_NONE        = 0, /**< No response is expected. */
    MSC_RESPONSE_136_BIT     = 1, /**< 136-bit response is expected. */
    MSC_RESPONSE_48_BIT      = 2, /**< 48-bit response is expected. */
    MSC_RESPONSE_48_BIT_BUSY = 3, /**< 48-bit response with DAT0 busy is expected. */
} msc_response_type_t;

/**
 * @brief Captured response word selector.
 */
typedef enum {
    MSC_RESPONSE_WORD_01 = 0, /**< Select RESP01_R. */
    MSC_RESPONSE_WORD_23 = 1, /**< Select RESP23_R. */
    MSC_RESPONSE_WORD_45 = 2, /**< Select RESP45_R. */
    MSC_RESPONSE_WORD_67 = 3, /**< Select RESP67_R. */
} msc_response_word_t;

/**
 * @brief DMA engine selector for HOST_CTRL1_R.DMA_SEL.
 */
typedef enum {
    MSC_DMA_V4_SDMA        = 0, /**< Select v4 SDMA. */
    MSC_DMA_V4_ADMA2       = 2, /**< Select v4 ADMA2. */
    MSC_DMA_V4_ADMA2_OR_3  = 3, /**< Select v4 ADMA2 or ADMA3. */
    MSC_DMA_V3_SDMA        = 0, /**< Select v3 SDMA. */
    MSC_DMA_V3_ADMA2_32BIT = 2, /**< Select v3 32-bit ADMA2. */
    MSC_DMA_V3_ADMA2_64BIT = 3, /**< Select v3 64-bit ADMA2. */
} msc_dma_select_t;

/**
 * @brief DAT bus width selected by HOST_CTRL1_R.DAT_XFER_W & HOST_CTRL1_R.EXT_DAT_XFER.
 */
typedef enum {
    MSC_BUS_WIDTH_1BIT = 1, /**< Use DAT0 only. */
    MSC_BUS_WIDTH_4BIT = 4, /**< Use DAT[3:0]. */
    MSC_BUS_WIDTH_8BIT = 8, /**< Use DAT[7:0]. */
} msc_bus_width_t;

/**
 * @brief VDD1 bus voltage selector for PWR_CTRL_R.SD_BUS_VOL_VDD1.
 */
typedef enum {
    MSC_VDD1_SD_1V8   = 5, /**< SD mode 1.8 V. */
    MSC_VDD1_SD_3V0   = 6, /**< SD mode 3.0 V. */
    MSC_VDD1_SD_3V3   = 7, /**< SD mode 3.3 V. */
    MSC_VDD1_EMMC_1V2 = 5, /**< eMMC mode 1.2 V. */
    MSC_VDD1_EMMC_1V8 = 6, /**< eMMC mode 1.8 V. */
    MSC_VDD1_EMMC_3V0 = 7, /**< eMMC mode 3.0 V. */
} msc_vdd1_voltage_t;

/**
 * @brief VDD2 bus voltage selector for PWR_CTRL_R.SD_BUS_VOL_VDD2.
 */
typedef enum {
    MSC_VDD2_NOT_SUPPORTED = 0, /**< No VDD2 voltage is supported. */
    MSC_VDD2_1V8           = 5, /**< UHS-II VDD2 1.8 V. */
} msc_vdd2_voltage_t;

/**
 * @brief Software reset mask bits for SW_RST_R.
 * @note Values may be ORed when requesting a combined reset.
 */
typedef enum {
    MSC_SOFTWARE_RESET_DAT = (1U << 2), /**< Reset DAT line logic through SW_RST_R.SW_RST_DAT. */
    MSC_SOFTWARE_RESET_CMD = (1U << 1), /**< Reset CMD line logic through SW_RST_R.SW_RST_CMD. */
    MSC_SOFTWARE_RESET_ALL = (1U << 0), /**< Reset the controller through SW_RST_R.SW_RST_ALL. */
} msc_software_reset_t;

/**
 * @brief Speed mode selector for HOST_CTRL2_R.UHS_MODE_SEL.
 */
typedef enum {
    MSC_SPEED_MODE_SD_SDR12    = 0, /**< SD SDR12 mode. */
    MSC_SPEED_MODE_SD_SDR25    = 1, /**< SD SDR25 mode. */
    MSC_SPEED_MODE_SD_SDR50    = 2, /**< SD SDR50 mode. */
    MSC_SPEED_MODE_SD_SDR104   = 3, /**< SD SDR104 mode. */
    MSC_SPEED_MODE_SD_DDR50    = 4, /**< SD DDR50 mode. */
    MSC_SPEED_MODE_EMMC_LEGACY = 0, /**< eMMC legacy mode. */
    MSC_SPEED_MODE_EMMC_HS_SDR = 1, /**< eMMC high-speed SDR mode. */
    MSC_SPEED_MODE_EMMC_HS200  = 3, /**< eMMC HS200 mode. */
    MSC_SPEED_MODE_EMMC_HS_DDR = 4, /**< eMMC high-speed DDR mode. */
} msc_speed_mode_t;

/**
 * @brief Preset value register selector.
 */
typedef enum {
    MSC_PRESET_INIT         = 0, /**< PRESET_INIT_R. */
    MSC_PRESET_DS           = 1, /**< PRESET_DS_R. */
    MSC_PRESET_HS           = 2, /**< PRESET_HS_R. */
    MSC_PRESET_SDR12        = 3, /**< PRESET_SDR12_R. */
    MSC_PRESET_SDR25        = 4, /**< PRESET_SDR25_R. */
    MSC_PRESET_SDR50        = 5, /**< PRESET_SDR50_R. */
    MSC_PRESET_SDR104_HS200 = 6, /**< PRESET_SDR104_R for SDR104 or HS200. */
    MSC_PRESET_DDR50        = 7, /**< PRESET_DDR50_R. */
    MSC_PRESET_UHS2_HS400   = 8, /**< PRESET_UHS2_R for UHS-II or HS400. */
} msc_preset_index_t;

/** @brief Address related register, shared base definition.
 * @note Used by:
 *  ADMA_SA_LOW_R(0x058) / ADMA_SA_HIGH_R(0x05C) /
 *  ADMA_ID_LOW_R(0x078) / ADMA_ID_HIGH_R(0x07C)
 */
#define MSC_ADDR_R_ADDR_SHIFT                       (0U)
#define MSC_ADDR_R_ADDR_MASK                        ((uint32_t)(0xFFFFFFFFUL << MSC_ADDR_R_ADDR_SHIFT))

/** @brief SDMA system address register (SDMASA_R, 0x000) */
#define MSC_SDMASA_R_BLOCKCNT_SDMASA_SHIFT          (0U)
#define MSC_SDMASA_R_BLOCKCNT_SDMASA_MASK           ((uint32_t)(0xFFFFFFFFUL << MSC_SDMASA_R_BLOCKCNT_SDMASA_SHIFT))

/** @brief Block size register (BLOCKSIZE_R, 0x004) */
#define MSC_BLOCKSIZE_R_SDMA_BUF_BDARY_SHIFT        (12U)
#define MSC_BLOCKSIZE_R_SDMA_BUF_BDARY_MASK         ((uint16_t)(0x7U << MSC_BLOCKSIZE_R_SDMA_BUF_BDARY_SHIFT))
#define MSC_BLOCKSIZE_R_XFER_BLOCK_SIZE_SHIFT       (0U)
#define MSC_BLOCKSIZE_R_XFER_BLOCK_SIZE_MASK        ((uint16_t)(0xFFFU << MSC_BLOCKSIZE_R_XFER_BLOCK_SIZE_SHIFT))

/** @brief Block count register (BLOCKCOUNT_R, 0x006) */
#define MSC_BLOCKCOUNT_R_BLOCK_CNT_SHIFT            (0U)
#define MSC_BLOCKCOUNT_R_BLOCK_CNT_MASK             ((uint16_t)(0xFFFFU << MSC_BLOCKCOUNT_R_BLOCK_CNT_SHIFT))

/** @brief Argument register (ARGUMENT_R, 0x008) */
#define MSC_ARGUMENT_R_ARGUMENT_SHIFT               (0U)
#define MSC_ARGUMENT_R_ARGUMENT_MASK                ((uint32_t)(0xFFFFFFFFUL << MSC_ARGUMENT_R_ARGUMENT_SHIFT))

/** @brief Transfer mode register (XFER_MODE_R, 0x00C) */
#define MSC_XFER_MODE_R_RESP_INT_DIS_SHIFT          (8U)
#define MSC_XFER_MODE_R_RESP_INT_DIS_MASK           ((uint16_t)(1U << MSC_XFER_MODE_R_RESP_INT_DIS_SHIFT))
#define MSC_XFER_MODE_R_RESP_ERR_CHK_EN_SHIFT       (7U)
#define MSC_XFER_MODE_R_RESP_ERR_CHK_EN_MASK        ((uint16_t)(1U << MSC_XFER_MODE_R_RESP_ERR_CHK_EN_SHIFT))
#define MSC_XFER_MODE_R_RESP_TYPE_SHIFT             (6U)
#define MSC_XFER_MODE_R_RESP_TYPE_MASK              ((uint16_t)(1U << MSC_XFER_MODE_R_RESP_TYPE_SHIFT))
#define MSC_XFER_MODE_R_MULTI_BLK_SEL_SHIFT         (5U)
#define MSC_XFER_MODE_R_MULTI_BLK_SEL_MASK          ((uint16_t)(1U << MSC_XFER_MODE_R_MULTI_BLK_SEL_SHIFT))
#define MSC_XFER_MODE_R_DATA_XFER_DIR_SHIFT         (4U)
#define MSC_XFER_MODE_R_DATA_XFER_DIR_MASK          ((uint16_t)(1U << MSC_XFER_MODE_R_DATA_XFER_DIR_SHIFT))
#define MSC_XFER_MODE_R_AUTO_CMD_EN_SHIFT           (2U)
#define MSC_XFER_MODE_R_AUTO_CMD_EN_MASK            ((uint16_t)(0x3U << MSC_XFER_MODE_R_AUTO_CMD_EN_SHIFT))
#define MSC_XFER_MODE_R_BLK_CNT_EN_SHIFT            (1U)
#define MSC_XFER_MODE_R_BLK_CNT_EN_MASK             ((uint16_t)(1U << MSC_XFER_MODE_R_BLK_CNT_EN_SHIFT))
#define MSC_XFER_MODE_R_DMA_EN_SHIFT                (0U)
#define MSC_XFER_MODE_R_DMA_EN_MASK                 ((uint16_t)(1U << MSC_XFER_MODE_R_DMA_EN_SHIFT))

/** @brief Command register (CMD_R, 0x00E) */
#define MSC_CMD_R_CMD_INDEX_SHIFT           (8U)
#define MSC_CMD_R_CMD_INDEX_MASK            ((uint16_t)(0x3FU << MSC_CMD_R_CMD_INDEX_SHIFT))
#define MSC_CMD_R_CMD_TYPE_SHIFT            (6U)
#define MSC_CMD_R_CMD_TYPE_MASK             ((uint16_t)(0x3U << MSC_CMD_R_CMD_TYPE_SHIFT))
#define MSC_CMD_R_DATA_PRES_SEL_SHIFT       (5U)
#define MSC_CMD_R_DATA_PRES_SEL_MASK        ((uint16_t)(1U << MSC_CMD_R_DATA_PRES_SEL_SHIFT))
#define MSC_CMD_R_CMD_IDX_CHK_EN_SHIFT      (4U)
#define MSC_CMD_R_CMD_IDX_CHK_EN_MASK       ((uint16_t)(1U << MSC_CMD_R_CMD_IDX_CHK_EN_SHIFT))
#define MSC_CMD_R_CMD_CRC_CHK_EN_SHIFT      (3U)
#define MSC_CMD_R_CMD_CRC_CHK_EN_MASK       ((uint16_t)(1U << MSC_CMD_R_CMD_CRC_CHK_EN_SHIFT))
#define MSC_CMD_R_SUB_CMD_FLAG_SHIFT        (2U)
#define MSC_CMD_R_SUB_CMD_FLAG_MASK         ((uint16_t)(1U << MSC_CMD_R_SUB_CMD_FLAG_SHIFT))
#define MSC_CMD_R_RESP_TYPE_SEL_SHIFT       (0U)
#define MSC_CMD_R_RESP_TYPE_SEL_MASK        ((uint16_t)(0x3U << MSC_CMD_R_RESP_TYPE_SEL_SHIFT))

/** @brief Response register masks (RESP01_R / RESP23_R / RESP45_R / RESP67_R, 0x010-0x01C) */
#define MSC_RESP_R_RESP_SHIFT               (0U)
#define MSC_RESP_R_RESP_MASK                ((uint32_t)(0xFFFFFFFFUL << MSC_RESP_R_RESP_SHIFT))

/** @brief Buffer data port register (BUF_DATA_R, 0x020) */
#define MSC_BUF_DATA_R_BUF_DATA_SHIFT       (0U)
#define MSC_BUF_DATA_R_BUF_DATA_MASK        ((uint32_t)(0xFFFFFFFFUL << MSC_BUF_DATA_R_BUF_DATA_SHIFT))

/** @brief Present state register (PSTATE_REG, 0x024) */
#define MSC_PSTATE_REG_SUB_CMD_STAT_SHIFT       (28U)
#define MSC_PSTATE_REG_SUB_CMD_STAT_MASK        ((uint32_t)(1UL << MSC_PSTATE_REG_SUB_CMD_STAT_SHIFT))
#define MSC_PSTATE_REG_CMD_ISSU_ERR_SHIFT       (27U)
#define MSC_PSTATE_REG_CMD_ISSU_ERR_MASK        ((uint32_t)(1UL << MSC_PSTATE_REG_CMD_ISSU_ERR_SHIFT))
#define MSC_PSTATE_REG_HOST_REG_VOL_SHIFT       (25U)
#define MSC_PSTATE_REG_HOST_REG_VOL_MASK        ((uint32_t)(1UL << MSC_PSTATE_REG_HOST_REG_VOL_SHIFT))
#define MSC_PSTATE_REG_CMD_LINE_L_SHIFT         (24U)
#define MSC_PSTATE_REG_CMD_LINE_L_MASK          ((uint32_t)(1UL << MSC_PSTATE_REG_CMD_LINE_L_SHIFT))
#define MSC_PSTATE_REG_DAT_3_0_SHIFT            (20U)
#define MSC_PSTATE_REG_DAT_3_0_MASK             ((uint32_t)(0xFUL << MSC_PSTATE_REG_DAT_3_0_SHIFT))
#define MSC_PSTATE_REG_BUF_RD_EN_SHIFT          (11U)
#define MSC_PSTATE_REG_BUF_RD_EN_MASK           ((uint32_t)(1UL << MSC_PSTATE_REG_BUF_RD_EN_SHIFT))
#define MSC_PSTATE_REG_BUF_WR_EN_SHIFT          (10U)
#define MSC_PSTATE_REG_BUF_WR_EN_MASK           ((uint32_t)(1UL << MSC_PSTATE_REG_BUF_WR_EN_SHIFT))
#define MSC_PSTATE_REG_RD_XFER_ACT_SHIFT        (9U)
#define MSC_PSTATE_REG_RD_XFER_ACT_MASK         ((uint32_t)(1UL << MSC_PSTATE_REG_RD_XFER_ACT_SHIFT))
#define MSC_PSTATE_REG_WR_XFER_ACT_SHIFT        (8U)
#define MSC_PSTATE_REG_WR_XFER_ACT_MASK         ((uint32_t)(1UL << MSC_PSTATE_REG_WR_XFER_ACT_SHIFT))
#define MSC_PSTATE_REG_DAT_7_4_SHIFT            (4U)
#define MSC_PSTATE_REG_DAT_7_4_MASK             ((uint32_t)(0xFUL << MSC_PSTATE_REG_DAT_7_4_SHIFT))
#define MSC_PSTATE_REG_RE_TUNE_REQ_SHIFT        (3U)
#define MSC_PSTATE_REG_RE_TUNE_REQ_MASK         ((uint32_t)(1UL << MSC_PSTATE_REG_RE_TUNE_REQ_SHIFT))
#define MSC_PSTATE_REG_DAT_LINE_ACT_SHIFT       (2U)
#define MSC_PSTATE_REG_DAT_LINE_ACT_MASK        ((uint32_t)(1UL << MSC_PSTATE_REG_DAT_LINE_ACT_SHIFT))
#define MSC_PSTATE_REG_CMD_INH_DAT_SHIFT        (1U)
#define MSC_PSTATE_REG_CMD_INH_DAT_MASK         ((uint32_t)(1UL << MSC_PSTATE_REG_CMD_INH_DAT_SHIFT))
#define MSC_PSTATE_REG_CMD_INH_SHIFT            (0U)
#define MSC_PSTATE_REG_CMD_INH_MASK             ((uint32_t)(1UL << MSC_PSTATE_REG_CMD_INH_SHIFT))

/** @brief Host control 1 register (HOST_CTRL1_R, 0x028) */
#define MSC_HOST_CTRL1_R_CARD_DETECT_SIG_LVL_SHIFT      (7U)
#define MSC_HOST_CTRL1_R_CARD_DETECT_SIG_LVL_MASK       ((uint8_t)(1U << MSC_HOST_CTRL1_R_CARD_DETECT_SIG_LVL_SHIFT))
#define MSC_HOST_CTRL1_R_CARD_DETECT_TEST_LVL_SHIFT     (6U)
#define MSC_HOST_CTRL1_R_CARD_DETECT_TEST_LVL_MASK      ((uint8_t)(1U << MSC_HOST_CTRL1_R_CARD_DETECT_TEST_LVL_SHIFT))
#define MSC_HOST_CTRL1_R_EXT_DAT_XFER_SHIFT             (5U)
#define MSC_HOST_CTRL1_R_EXT_DAT_XFER_MASK              ((uint8_t)(1U << MSC_HOST_CTRL1_R_EXT_DAT_XFER_SHIFT))
#define MSC_HOST_CTRL1_R_DMA_SEL_SHIFT                  (3U)
#define MSC_HOST_CTRL1_R_DMA_SEL_MASK                   ((uint8_t)(0x3U << MSC_HOST_CTRL1_R_DMA_SEL_SHIFT))
#define MSC_HOST_CTRL1_R_HS_EN_SHIFT                    (2U)
#define MSC_HOST_CTRL1_R_HS_EN_MASK                     ((uint8_t)(1U << MSC_HOST_CTRL1_R_HS_EN_SHIFT))
#define MSC_HOST_CTRL1_R_DAT_XFER_W_SHIFT               (1U)
#define MSC_HOST_CTRL1_R_DAT_XFER_W_MASK                ((uint8_t)(1U << MSC_HOST_CTRL1_R_DAT_XFER_W_SHIFT))

/** @brief Power control register (PWR_CTRL_R, 0x029) */
#define MSC_PWR_CTRL_R_SD_BUS_VOL_VDD2_SHIFT    (5U)
#define MSC_PWR_CTRL_R_SD_BUS_VOL_VDD2_MASK     ((uint8_t)(0x7U << MSC_PWR_CTRL_R_SD_BUS_VOL_VDD2_SHIFT))
#define MSC_PWR_CTRL_R_SD_BUS_PWR_VDD2_SHIFT    (4U)
#define MSC_PWR_CTRL_R_SD_BUS_PWR_VDD2_MASK     ((uint8_t)(1U << MSC_PWR_CTRL_R_SD_BUS_PWR_VDD2_SHIFT))
#define MSC_PWR_CTRL_R_SD_BUS_VOL_VDD1_SHIFT    (1U)
#define MSC_PWR_CTRL_R_SD_BUS_VOL_VDD1_MASK     ((uint8_t)(0x7U << MSC_PWR_CTRL_R_SD_BUS_VOL_VDD1_SHIFT))
#define MSC_PWR_CTRL_R_SD_BUS_PWR_VDD1_SHIFT    (0U)
#define MSC_PWR_CTRL_R_SD_BUS_PWR_VDD1_MASK     ((uint8_t)(1U << MSC_PWR_CTRL_R_SD_BUS_PWR_VDD1_SHIFT))

/** @brief Block gap control register (BGAP_CTRL_R, 0x02A) */
#define MSC_BGAP_CTRL_R_INT_AT_BGAP_SHIFT       (3U)
#define MSC_BGAP_CTRL_R_INT_AT_BGAP_MASK        ((uint8_t)(1U << MSC_BGAP_CTRL_R_INT_AT_BGAP_SHIFT))
#define MSC_BGAP_CTRL_R_RD_WAIT_CTRL_SHIFT      (2U)
#define MSC_BGAP_CTRL_R_RD_WAIT_CTRL_MASK       ((uint8_t)(1U << MSC_BGAP_CTRL_R_RD_WAIT_CTRL_SHIFT))
#define MSC_BGAP_CTRL_R_CONT_REQ_SHIFT          (1U)
#define MSC_BGAP_CTRL_R_CONT_REQ_MASK           ((uint8_t)(1U << MSC_BGAP_CTRL_R_CONT_REQ_SHIFT))
#define MSC_BGAP_CTRL_R_STOP_BG_REQ_SHIFT       (0U)
#define MSC_BGAP_CTRL_R_STOP_BG_REQ_MASK        ((uint8_t)(1U << MSC_BGAP_CTRL_R_STOP_BG_REQ_SHIFT))

/** @brief Wakeup control register (WUP_CTRL_R, 0x02B) */
#define MSC_WUP_CTRL_R_CARD_REMOVAL_SHIFT       (2U)
#define MSC_WUP_CTRL_R_CARD_REMOVAL_MASK        ((uint8_t)(1U << MSC_WUP_CTRL_R_CARD_REMOVAL_SHIFT))
#define MSC_WUP_CTRL_R_CARD_INSERT_SHIFT        (1U)
#define MSC_WUP_CTRL_R_CARD_INSERT_MASK         ((uint8_t)(1U << MSC_WUP_CTRL_R_CARD_INSERT_SHIFT))
#define MSC_WUP_CTRL_R_CARD_INIT_SHIFT          (0U)
#define MSC_WUP_CTRL_R_CARD_INIT_MASK           ((uint8_t)(1U << MSC_WUP_CTRL_R_CARD_INIT_SHIFT))

/** @brief Clock control register (CLK_CTRL_R, 0x02C) */
#define MSC_CLK_CTRL_R_CARD_LP_EN_SHIFT             (4U)
#define MSC_CLK_CTRL_R_CARD_LP_EN_MASK              ((uint16_t)(1U << MSC_CLK_CTRL_R_CARD_LP_EN_SHIFT))
#define MSC_CLK_CTRL_R_PLL_ENABLE_SHIFT             (3U)
#define MSC_CLK_CTRL_R_PLL_ENABLE_MASK              ((uint16_t)(1U << MSC_CLK_CTRL_R_PLL_ENABLE_SHIFT))
#define MSC_CLK_CTRL_R_SD_CLK_EN_SHIFT              (2U)
#define MSC_CLK_CTRL_R_SD_CLK_EN_MASK               ((uint16_t)(1U << MSC_CLK_CTRL_R_SD_CLK_EN_SHIFT))
#define MSC_CLK_CTRL_R_INTERNAL_CLK_STABLE_SHIFT    (1U)
#define MSC_CLK_CTRL_R_INTERNAL_CLK_STABLE_MASK     ((uint16_t)(1U << MSC_CLK_CTRL_R_INTERNAL_CLK_STABLE_SHIFT))
#define MSC_CLK_CTRL_R_INTERNAL_CLK_EN_SHIFT        (0U)
#define MSC_CLK_CTRL_R_INTERNAL_CLK_EN_MASK         ((uint16_t)(1U << MSC_CLK_CTRL_R_INTERNAL_CLK_EN_SHIFT))

/** @brief Timeout control register (TOUT_CTRL_R, 0x02E) */
#define MSC_TOUT_CTRL_R_TOUT_CNT_SHIFT      (0U)
#define MSC_TOUT_CTRL_R_TOUT_CNT_MASK       ((uint8_t)(0xFU << MSC_TOUT_CTRL_R_TOUT_CNT_SHIFT))

/** @brief Software reset register (SW_RST_R, 0x02F) */
#define MSC_SW_RST_R_SW_RST_DAT_SHIFT       (2U)
#define MSC_SW_RST_R_SW_RST_DAT_MASK        ((uint8_t)(1U << MSC_SW_RST_R_SW_RST_DAT_SHIFT))
#define MSC_SW_RST_R_SW_RST_CMD_SHIFT       (1U)
#define MSC_SW_RST_R_SW_RST_CMD_MASK        ((uint8_t)(1U << MSC_SW_RST_R_SW_RST_CMD_SHIFT))
#define MSC_SW_RST_R_SW_RST_ALL_SHIFT       (0U)
#define MSC_SW_RST_R_SW_RST_ALL_MASK        ((uint8_t)(1U << MSC_SW_RST_R_SW_RST_ALL_SHIFT))

/** @brief Normal interrupt related register, shared base definition.
 * @note Used by:
 *  NORMAL_INT_STAT_R(0x030) / NORMAL_INT_STAT_EN_R(0x034) / NORMAL_INT_SIGNAL_EN_R(0x038)
 * @note Register manual describes field availability as follows:
 *  NORMAL_INT_STAT_R exposes all fields below.
 *  NORMAL_INT_STAT_EN_R omits ERR_INT[15] and CARD_INTERRUPT[8].
 *  NORMAL_INT_SIGNAL_EN_R omits ERR_INT[15].
 *  Actual usage follows the driver code.
 */
#define MSC_NORMAL_INT_ERR_INT_SHIFT        (15U)
#define MSC_NORMAL_INT_ERR_INT_MASK         ((uint16_t)(1U << MSC_NORMAL_INT_ERR_INT_SHIFT))
#define MSC_NORMAL_INT_CQE_EVNT_SHIFT       (14U)
#define MSC_NORMAL_INT_CQE_EVNT_MASK        ((uint16_t)(1U << MSC_NORMAL_INT_CQE_EVNT_SHIFT))
#define MSC_NORMAL_INT_FX_EVNT_SHIFT        (13U)
#define MSC_NORMAL_INT_FX_EVNT_MASK         ((uint16_t)(1U << MSC_NORMAL_INT_FX_EVNT_SHIFT))
#define MSC_NORMAL_INT_RE_TUNE_EVNT_SHIFT   (12U)
#define MSC_NORMAL_INT_RE_TUNE_EVNT_MASK    ((uint16_t)(1U << MSC_NORMAL_INT_RE_TUNE_EVNT_SHIFT))
#define MSC_NORMAL_INT_CARD_INTERRUPT_SHIFT (8U)
#define MSC_NORMAL_INT_CARD_INTERRUPT_MASK  ((uint16_t)(1U << MSC_NORMAL_INT_CARD_INTERRUPT_SHIFT))
#define MSC_NORMAL_INT_BUF_RD_RDY_SHIFT     (5U)
#define MSC_NORMAL_INT_BUF_RD_RDY_MASK      ((uint16_t)(1U << MSC_NORMAL_INT_BUF_RD_RDY_SHIFT))
#define MSC_NORMAL_INT_BUF_WR_RDY_SHIFT     (4U)
#define MSC_NORMAL_INT_BUF_WR_RDY_MASK      ((uint16_t)(1U << MSC_NORMAL_INT_BUF_WR_RDY_SHIFT))
#define MSC_NORMAL_INT_DMA_INT_SHIFT        (3U)
#define MSC_NORMAL_INT_DMA_INT_MASK         ((uint16_t)(1U << MSC_NORMAL_INT_DMA_INT_SHIFT))
#define MSC_NORMAL_INT_BGAP_EVNT_SHIFT      (2U)
#define MSC_NORMAL_INT_BGAP_EVNT_MASK       ((uint16_t)(1U << MSC_NORMAL_INT_BGAP_EVNT_SHIFT))
#define MSC_NORMAL_INT_XFER_CMPLT_SHIFT     (1U)
#define MSC_NORMAL_INT_XFER_CMPLT_MASK      ((uint16_t)(1U << MSC_NORMAL_INT_XFER_CMPLT_SHIFT))
#define MSC_NORMAL_INT_CMD_CMPLT_SHIFT      (0U)
#define MSC_NORMAL_INT_CMD_CMPLT_MASK       ((uint16_t)(1U << MSC_NORMAL_INT_CMD_CMPLT_SHIFT))

#define MSC_NORMAL_INT_CMD_MASK     (MSC_NORMAL_INT_CMD_CMPLT_MASK)

#define MSC_NORMAL_INT_DATA_MASK    (MSC_NORMAL_INT_BUF_RD_RDY_MASK | \
                                     MSC_NORMAL_INT_BUF_WR_RDY_MASK | \
                                     MSC_NORMAL_INT_DMA_INT_MASK | \
                                     MSC_NORMAL_INT_BGAP_EVNT_MASK | \
                                     MSC_NORMAL_INT_XFER_CMPLT_MASK)

/** @brief Error interrupt related register, shared base definition.
 * @note Used by:
 *  ERROR_INT_STAT_R(0x032) / ERROR_INT_STAT_EN_R(0x036) / ERROR_INT_SIGNAL_EN_R(0x03A)
 */
#define MSC_ERROR_INT_VENDOR_ERR3_SHIFT     (15U)
#define MSC_ERROR_INT_VENDOR_ERR3_MASK      ((uint16_t)(1U << MSC_ERROR_INT_VENDOR_ERR3_SHIFT))
#define MSC_ERROR_INT_VENDOR_ERR2_SHIFT     (14U)
#define MSC_ERROR_INT_VENDOR_ERR2_MASK      ((uint16_t)(1U << MSC_ERROR_INT_VENDOR_ERR2_SHIFT))
#define MSC_ERROR_INT_VENDOR_ERR1_SHIFT     (13U)
#define MSC_ERROR_INT_VENDOR_ERR1_MASK      ((uint16_t)(1U << MSC_ERROR_INT_VENDOR_ERR1_SHIFT))
#define MSC_ERROR_INT_BOOT_ACK_ERR_SHIFT    (12U)
#define MSC_ERROR_INT_BOOT_ACK_ERR_MASK     ((uint16_t)(1U << MSC_ERROR_INT_BOOT_ACK_ERR_SHIFT))
#define MSC_ERROR_INT_RESP_ERR_SHIFT        (11U)
#define MSC_ERROR_INT_RESP_ERR_MASK         ((uint16_t)(1U << MSC_ERROR_INT_RESP_ERR_SHIFT))
#define MSC_ERROR_INT_TUNING_ERR_SHIFT      (10U)
#define MSC_ERROR_INT_TUNING_ERR_MASK       ((uint16_t)(1U << MSC_ERROR_INT_TUNING_ERR_SHIFT))
#define MSC_ERROR_INT_ADMA_ERR_SHIFT        (9U)
#define MSC_ERROR_INT_ADMA_ERR_MASK         ((uint16_t)(1U << MSC_ERROR_INT_ADMA_ERR_SHIFT))
#define MSC_ERROR_INT_AUTO_CMD_ERR_SHIFT    (8U)
#define MSC_ERROR_INT_AUTO_CMD_ERR_MASK     ((uint16_t)(1U << MSC_ERROR_INT_AUTO_CMD_ERR_SHIFT))
#define MSC_ERROR_INT_CUR_LMT_ERR_SHIFT     (7U)
#define MSC_ERROR_INT_CUR_LMT_ERR_MASK      ((uint16_t)(1U << MSC_ERROR_INT_CUR_LMT_ERR_SHIFT))
#define MSC_ERROR_INT_DAT_END_BIT_ERR_SHIFT (6U)
#define MSC_ERROR_INT_DAT_END_BIT_ERR_MASK  ((uint16_t)(1U << MSC_ERROR_INT_DAT_END_BIT_ERR_SHIFT))
#define MSC_ERROR_INT_DATA_CRC_ERR_SHIFT    (5U)
#define MSC_ERROR_INT_DATA_CRC_ERR_MASK     ((uint16_t)(1U << MSC_ERROR_INT_DATA_CRC_ERR_SHIFT))
#define MSC_ERROR_INT_DATA_TOUT_ERR_SHIFT   (4U)
#define MSC_ERROR_INT_DATA_TOUT_ERR_MASK    ((uint16_t)(1U << MSC_ERROR_INT_DATA_TOUT_ERR_SHIFT))
#define MSC_ERROR_INT_CMD_IDX_ERR_SHIFT     (3U)
#define MSC_ERROR_INT_CMD_IDX_ERR_MASK      ((uint16_t)(1U << MSC_ERROR_INT_CMD_IDX_ERR_SHIFT))
#define MSC_ERROR_INT_CMD_END_BIT_ERR_SHIFT (2U)
#define MSC_ERROR_INT_CMD_END_BIT_ERR_MASK  ((uint16_t)(1U << MSC_ERROR_INT_CMD_END_BIT_ERR_SHIFT))
#define MSC_ERROR_INT_CMD_CRC_ERR_SHIFT     (1U)
#define MSC_ERROR_INT_CMD_CRC_ERR_MASK      ((uint16_t)(1U << MSC_ERROR_INT_CMD_CRC_ERR_SHIFT))
#define MSC_ERROR_INT_CMD_TOUT_ERR_SHIFT    (0U)
#define MSC_ERROR_INT_CMD_TOUT_ERR_MASK     ((uint16_t)(1U << MSC_ERROR_INT_CMD_TOUT_ERR_SHIFT))

#define MSC_ERROR_INT_CMD_MASK  (MSC_ERROR_INT_RESP_ERR_MASK | \
                                 MSC_ERROR_INT_AUTO_CMD_ERR_MASK | \
                                 MSC_ERROR_INT_CMD_IDX_ERR_MASK | \
                                 MSC_ERROR_INT_CMD_END_BIT_ERR_MASK | \
                                 MSC_ERROR_INT_CMD_CRC_ERR_MASK | \
                                 MSC_ERROR_INT_CMD_TOUT_ERR_MASK)

#define MSC_ERROR_INT_DATA_MASK (MSC_ERROR_INT_ADMA_ERR_MASK | \
                                 MSC_ERROR_INT_DAT_END_BIT_ERR_MASK | \
                                 MSC_ERROR_INT_DATA_CRC_ERR_MASK | \
                                 MSC_ERROR_INT_DATA_TOUT_ERR_MASK)

#define MSC_ERROR_INT_ALL_MASK  (MSC_ERROR_INT_CMD_MASK | MSC_ERROR_INT_DATA_MASK)

/** @brief Auto CMD status register (AUTO_CMD_STAT_R, 0x03C) */
#define MSC_AUTO_CMD_STAT_R_C_NOT_A_C12_SHIFT       (7U)
#define MSC_AUTO_CMD_STAT_R_C_NOT_A_C12_MASK        ((uint16_t)(1U << MSC_AUTO_CMD_STAT_R_C_NOT_A_C12_SHIFT))
#define MSC_AUTO_CMD_STAT_R_A_C_RESP_ERR_SHIFT      (5U)
#define MSC_AUTO_CMD_STAT_R_A_C_RESP_ERR_MASK       ((uint16_t)(1U << MSC_AUTO_CMD_STAT_R_A_C_RESP_ERR_SHIFT))
#define MSC_AUTO_CMD_STAT_R_A_C_IDX_ERR_SHIFT       (4U)
#define MSC_AUTO_CMD_STAT_R_A_C_IDX_ERR_MASK        ((uint16_t)(1U << MSC_AUTO_CMD_STAT_R_A_C_IDX_ERR_SHIFT))
#define MSC_AUTO_CMD_STAT_R_A_C_EBIT_ERR_SHIFT      (3U)
#define MSC_AUTO_CMD_STAT_R_A_C_EBIT_ERR_MASK       ((uint16_t)(1U << MSC_AUTO_CMD_STAT_R_A_C_EBIT_ERR_SHIFT))
#define MSC_AUTO_CMD_STAT_R_A_C_CRC_ERR_SHIFT       (2U)
#define MSC_AUTO_CMD_STAT_R_A_C_CRC_ERR_MASK        ((uint16_t)(1U << MSC_AUTO_CMD_STAT_R_A_C_CRC_ERR_SHIFT))
#define MSC_AUTO_CMD_STAT_R_A_C_TOUT_ERR_SHIFT      (1U)
#define MSC_AUTO_CMD_STAT_R_A_C_TOUT_ERR_MASK       ((uint16_t)(1U << MSC_AUTO_CMD_STAT_R_A_C_TOUT_ERR_SHIFT))
#define MSC_AUTO_CMD_STAT_R_A_C12_NOT_EXEC_SHIFT    (0U)
#define MSC_AUTO_CMD_STAT_R_A_C12_NOT_EXEC_MASK     ((uint16_t)(1U << MSC_AUTO_CMD_STAT_R_A_C12_NOT_EXEC_SHIFT))

/** @brief Host control 2 register (HOST_CTRL2_R, 0x03E) */
#define MSC_HOST_CTRL2_R_ASYNC_INT_EN_SHIFT         (14U)
#define MSC_HOST_CTRL2_R_ASYNC_INT_EN_MASK          ((uint16_t)(1U << MSC_HOST_CTRL2_R_ASYNC_INT_EN_SHIFT))
#define MSC_HOST_CTRL2_R_ADDRESSING_SHIFT           (13U)
#define MSC_HOST_CTRL2_R_ADDRESSING_MASK            ((uint16_t)(1U << MSC_HOST_CTRL2_R_ADDRESSING_SHIFT))
#define MSC_HOST_CTRL2_R_HOST_V4_EN_SHIFT           (12U)
#define MSC_HOST_CTRL2_R_HOST_V4_EN_MASK            ((uint16_t)(1U << MSC_HOST_CTRL2_R_HOST_V4_EN_SHIFT))
#define MSC_HOST_CTRL2_R_CMD23_EN_SHIFT             (11U)
#define MSC_HOST_CTRL2_R_CMD23_EN_MASK              ((uint16_t)(1U << MSC_HOST_CTRL2_R_CMD23_EN_SHIFT))
#define MSC_HOST_CTRL2_R_ADMA2_LEN_MD_SHIFT         (10U)
#define MSC_HOST_CTRL2_R_ADMA2_LEN_MD_MASK          ((uint16_t)(1U << MSC_HOST_CTRL2_R_ADMA2_LEN_MD_SHIFT))
#define MSC_HOST_CTRL2_R_RSVD_KEEP_0_SHIFT          (8U)
#define MSC_HOST_CTRL2_R_RSVD_KEEP_0_MASK           ((uint16_t)(1U << MSC_HOST_CTRL2_R_RSVD_KEEP_0_SHIFT))
#define MSC_HOST_CTRL2_R_SMP_CLK_SEL_SHIFT          (7U)
#define MSC_HOST_CTRL2_R_SMP_CLK_SEL_MASK           ((uint16_t)(1U << MSC_HOST_CTRL2_R_SMP_CLK_SEL_SHIFT))
#define MSC_HOST_CTRL2_R_EXEC_TUNING_SHIFT          (6U)
#define MSC_HOST_CTRL2_R_EXEC_TUNING_MASK           ((uint16_t)(1U << MSC_HOST_CTRL2_R_EXEC_TUNING_SHIFT))
#define MSC_HOST_CTRL2_R_SIGNALING_1V8_EN_SHIFT     (3U)
#define MSC_HOST_CTRL2_R_SIGNALING_1V8_EN_MASK      ((uint16_t)(1U << MSC_HOST_CTRL2_R_SIGNALING_1V8_EN_SHIFT))
#define MSC_HOST_CTRL2_R_UHS_MODE_SEL_SHIFT         (0U)
#define MSC_HOST_CTRL2_R_UHS_MODE_SEL_MASK          ((uint16_t)(0x7U << MSC_HOST_CTRL2_R_UHS_MODE_SEL_SHIFT))

/** @brief Capabilities 1 register (CAPABILITIES1_R, 0x040) */
#define MSC_CAPABILITIES1_R_ASYNC_INT_SUPPORT_SHIFT     (29U)
#define MSC_CAPABILITIES1_R_ASYNC_INT_SUPPORT_MASK      ((uint32_t)(1UL << MSC_CAPABILITIES1_R_ASYNC_INT_SUPPORT_SHIFT))
#define MSC_CAPABILITIES1_R_SYS_ADDR_64_V3_SHIFT        (28U)
#define MSC_CAPABILITIES1_R_SYS_ADDR_64_V3_MASK         ((uint32_t)(1UL << MSC_CAPABILITIES1_R_SYS_ADDR_64_V3_SHIFT))
#define MSC_CAPABILITIES1_R_SYS_ADDR_64_V4_SHIFT        (27U)
#define MSC_CAPABILITIES1_R_SYS_ADDR_64_V4_MASK         ((uint32_t)(1UL << MSC_CAPABILITIES1_R_SYS_ADDR_64_V4_SHIFT))
#define MSC_CAPABILITIES1_R_SUS_RES_SUPPORT_SHIFT       (23U)
#define MSC_CAPABILITIES1_R_SUS_RES_SUPPORT_MASK        ((uint32_t)(1UL << MSC_CAPABILITIES1_R_SUS_RES_SUPPORT_SHIFT))
#define MSC_CAPABILITIES1_R_SDMA_SUPPORT_SHIFT          (22U)
#define MSC_CAPABILITIES1_R_SDMA_SUPPORT_MASK           ((uint32_t)(1UL << MSC_CAPABILITIES1_R_SDMA_SUPPORT_SHIFT))
#define MSC_CAPABILITIES1_R_HIGH_SPEED_SUPPORT_SHIFT    (21U)
#define MSC_CAPABILITIES1_R_HIGH_SPEED_SUPPORT_MASK     ((uint32_t)(1UL << MSC_CAPABILITIES1_R_HIGH_SPEED_SUPPORT_SHIFT))
#define MSC_CAPABILITIES1_R_ADMA2_SUPPORT_SHIFT         (19U)
#define MSC_CAPABILITIES1_R_ADMA2_SUPPORT_MASK          ((uint32_t)(1UL << MSC_CAPABILITIES1_R_ADMA2_SUPPORT_SHIFT))
#define MSC_CAPABILITIES1_R_EMBEDDED_8_BIT_SHIFT        (18U)
#define MSC_CAPABILITIES1_R_EMBEDDED_8_BIT_MASK         ((uint32_t)(1UL << MSC_CAPABILITIES1_R_EMBEDDED_8_BIT_SHIFT))
#define MSC_CAPABILITIES1_R_MAX_BLK_LEN_SHIFT           (16U)
#define MSC_CAPABILITIES1_R_MAX_BLK_LEN_MASK            ((uint32_t)(0x3UL << MSC_CAPABILITIES1_R_MAX_BLK_LEN_SHIFT))

/** @brief Capabilities 2 register (CAPABILITIES2_R, 0x044) */
#define MSC_CAPABILITIES2_R_ADMA3_SUPPORT_SHIFT         (27U)
#define MSC_CAPABILITIES2_R_ADMA3_SUPPORT_MASK          ((uint32_t)(1UL << MSC_CAPABILITIES2_R_ADMA3_SUPPORT_SHIFT))
#define MSC_CAPABILITIES2_R_RE_TUNING_MODES_SHIFT       (14U)
#define MSC_CAPABILITIES2_R_RE_TUNING_MODES_MASK        ((uint32_t)(0x3UL << MSC_CAPABILITIES2_R_RE_TUNING_MODES_SHIFT))
#define MSC_CAPABILITIES2_R_USE_TUNING_SDR50_SHIFT      (13U)
#define MSC_CAPABILITIES2_R_USE_TUNING_SDR50_MASK       ((uint32_t)(1UL << MSC_CAPABILITIES2_R_USE_TUNING_SDR50_SHIFT))
#define MSC_CAPABILITIES2_R_RETUNE_CNT_SHIFT            (8U)
#define MSC_CAPABILITIES2_R_RETUNE_CNT_MASK             ((uint32_t)(0xFUL << MSC_CAPABILITIES2_R_RETUNE_CNT_SHIFT))
#define MSC_CAPABILITIES2_R_DDR50_SUPPORT_SHIFT         (2U)
#define MSC_CAPABILITIES2_R_DDR50_SUPPORT_MASK          ((uint32_t)(1UL << MSC_CAPABILITIES2_R_DDR50_SUPPORT_SHIFT))
#define MSC_CAPABILITIES2_R_SDR104_SUPPORT_SHIFT        (1U)
#define MSC_CAPABILITIES2_R_SDR104_SUPPORT_MASK         ((uint32_t)(1UL << MSC_CAPABILITIES2_R_SDR104_SUPPORT_SHIFT))
#define MSC_CAPABILITIES2_R_SDR50_SUPPORT_SHIFT         (0U)
#define MSC_CAPABILITIES2_R_SDR50_SUPPORT_MASK          ((uint32_t)(1UL << MSC_CAPABILITIES2_R_SDR50_SUPPORT_SHIFT))

/** @brief Current capabilities 1 register (CURR_CAPABILITIES1_R, 0x048) */
#define MSC_CURR_CAPABILITIES1_R_MAX_CUR_18V_SHIFT      (16U)
#define MSC_CURR_CAPABILITIES1_R_MAX_CUR_18V_MASK       ((uint32_t)(0xFFUL << MSC_CURR_CAPABILITIES1_R_MAX_CUR_18V_SHIFT))
#define MSC_CURR_CAPABILITIES1_R_MAX_CUR_30V_SHIFT      (8U)
#define MSC_CURR_CAPABILITIES1_R_MAX_CUR_30V_MASK       ((uint32_t)(0xFFUL << MSC_CURR_CAPABILITIES1_R_MAX_CUR_30V_SHIFT))
#define MSC_CURR_CAPABILITIES1_R_MAX_CUR_33V_SHIFT      (0U)
#define MSC_CURR_CAPABILITIES1_R_MAX_CUR_33V_MASK       ((uint32_t)(0xFFUL << MSC_CURR_CAPABILITIES1_R_MAX_CUR_33V_SHIFT))

/** @brief Current capabilities 2 register (CURR_CAPABILITIES2_R, 0x04C) */
#define MSC_CURR_CAPABILITIES2_R_MAX_CUR_VDD2_18V_SHIFT         (0U)
#define MSC_CURR_CAPABILITIES2_R_MAX_CUR_VDD2_18V_MASK          ((uint32_t)(0xFFUL << MSC_CURR_CAPABILITIES2_R_MAX_CUR_VDD2_18V_SHIFT))

/** @brief Force event register for auto CMD error status register (FORCE_AUTO_CMD_STAT_R, 0x050) */
#define MSC_FORCE_AUTO_CMD_STAT_R_FC_CMD_NOT_ISS_AC12_SHIFT     (7U)
#define MSC_FORCE_AUTO_CMD_STAT_R_FC_CMD_NOT_ISS_AC12_MASK      ((uint16_t)(1U << MSC_FORCE_AUTO_CMD_STAT_R_FC_CMD_NOT_ISS_AC12_SHIFT))
#define MSC_FORCE_AUTO_CMD_STAT_R_FC_AC_RESP_ERR_SHIFT          (5U)
#define MSC_FORCE_AUTO_CMD_STAT_R_FC_AC_RESP_ERR_MASK           ((uint16_t)(1U << MSC_FORCE_AUTO_CMD_STAT_R_FC_AC_RESP_ERR_SHIFT))
#define MSC_FORCE_AUTO_CMD_STAT_R_FC_AC_IDX_ERR_SHIFT           (4U)
#define MSC_FORCE_AUTO_CMD_STAT_R_FC_AC_IDX_ERR_MASK            ((uint16_t)(1U << MSC_FORCE_AUTO_CMD_STAT_R_FC_AC_IDX_ERR_SHIFT))
#define MSC_FORCE_AUTO_CMD_STAT_R_FC_AC_EBIT_ERR_SHIFT          (3U)
#define MSC_FORCE_AUTO_CMD_STAT_R_FC_AC_EBIT_ERR_MASK           ((uint16_t)(1U << MSC_FORCE_AUTO_CMD_STAT_R_FC_AC_EBIT_ERR_SHIFT))
#define MSC_FORCE_AUTO_CMD_STAT_R_FC_AC_CRC_ERR_SHIFT           (2U)
#define MSC_FORCE_AUTO_CMD_STAT_R_FC_AC_CRC_ERR_MASK            ((uint16_t)(1U << MSC_FORCE_AUTO_CMD_STAT_R_FC_AC_CRC_ERR_SHIFT))
#define MSC_FORCE_AUTO_CMD_STAT_R_FC_AC_TOUT_ERR_SHIFT          (1U)
#define MSC_FORCE_AUTO_CMD_STAT_R_FC_AC_TOUT_ERR_MASK           ((uint16_t)(1U << MSC_FORCE_AUTO_CMD_STAT_R_FC_AC_TOUT_ERR_SHIFT))
#define MSC_FORCE_AUTO_CMD_STAT_R_FC_AC12_NOT_EXEC_SHIFT        (0U)
#define MSC_FORCE_AUTO_CMD_STAT_R_FC_AC12_NOT_EXEC_MASK         ((uint16_t)(1U << MSC_FORCE_AUTO_CMD_STAT_R_FC_AC12_NOT_EXEC_SHIFT))

/** @brief Force event register for error interrupt status register (FORCE_ERROR_INT_STAT_R, 0x052) */
#define MSC_FORCE_ERROR_INT_STAT_R_FC_VENDOR_ERR3_SHIFT         (15U)
#define MSC_FORCE_ERROR_INT_STAT_R_FC_VENDOR_ERR3_MASK          ((uint16_t)(1U << MSC_FORCE_ERROR_INT_STAT_R_FC_VENDOR_ERR3_SHIFT))
#define MSC_FORCE_ERROR_INT_STAT_R_FC_VENDOR_ERR2_SHIFT         (14U)
#define MSC_FORCE_ERROR_INT_STAT_R_FC_VENDOR_ERR2_MASK          ((uint16_t)(1U << MSC_FORCE_ERROR_INT_STAT_R_FC_VENDOR_ERR2_SHIFT))
#define MSC_FORCE_ERROR_INT_STAT_R_FC_VENDOR_ERR1_SHIFT         (13U)
#define MSC_FORCE_ERROR_INT_STAT_R_FC_VENDOR_ERR1_MASK          ((uint16_t)(1U << MSC_FORCE_ERROR_INT_STAT_R_FC_VENDOR_ERR1_SHIFT))
#define MSC_FORCE_ERROR_INT_STAT_R_FC_BOOT_ACK_ERR_SHIFT        (12U)
#define MSC_FORCE_ERROR_INT_STAT_R_FC_BOOT_ACK_ERR_MASK         ((uint16_t)(1U << MSC_FORCE_ERROR_INT_STAT_R_FC_BOOT_ACK_ERR_SHIFT))
#define MSC_FORCE_ERROR_INT_STAT_R_FC_RESP_ERR_SHIFT            (11U)
#define MSC_FORCE_ERROR_INT_STAT_R_FC_RESP_ERR_MASK             ((uint16_t)(1U << MSC_FORCE_ERROR_INT_STAT_R_FC_RESP_ERR_SHIFT))
#define MSC_FORCE_ERROR_INT_STAT_R_FC_TUNING_ERR_SHIFT          (10U)
#define MSC_FORCE_ERROR_INT_STAT_R_FC_TUNING_ERR_MASK           ((uint16_t)(1U << MSC_FORCE_ERROR_INT_STAT_R_FC_TUNING_ERR_SHIFT))
#define MSC_FORCE_ERROR_INT_STAT_R_FC_ADMA_ERR_SHIFT            (9U)
#define MSC_FORCE_ERROR_INT_STAT_R_FC_ADMA_ERR_MASK             ((uint16_t)(1U << MSC_FORCE_ERROR_INT_STAT_R_FC_ADMA_ERR_SHIFT))
#define MSC_FORCE_ERROR_INT_STAT_R_FC_AUTO_C_ERR_SHIFT          (8U)
#define MSC_FORCE_ERROR_INT_STAT_R_FC_AUTO_C_ERR_MASK           ((uint16_t)(1U << MSC_FORCE_ERROR_INT_STAT_R_FC_AUTO_C_ERR_SHIFT))
#define MSC_FORCE_ERROR_INT_STAT_R_FC_CUR_LMT_ERR_SHIFT         (7U)
#define MSC_FORCE_ERROR_INT_STAT_R_FC_CUR_LMT_ERR_MASK          ((uint16_t)(1U << MSC_FORCE_ERROR_INT_STAT_R_FC_CUR_LMT_ERR_SHIFT))
#define MSC_FORCE_ERROR_INT_STAT_R_FC_D_END_BIT_ERR_SHIFT       (6U)
#define MSC_FORCE_ERROR_INT_STAT_R_FC_D_END_BIT_ERR_MASK        ((uint16_t)(1U << MSC_FORCE_ERROR_INT_STAT_R_FC_D_END_BIT_ERR_SHIFT))
#define MSC_FORCE_ERROR_INT_STAT_R_FC_D_CRC_ERR_SHIFT           (5U)
#define MSC_FORCE_ERROR_INT_STAT_R_FC_D_CRC_ERR_MASK            ((uint16_t)(1U << MSC_FORCE_ERROR_INT_STAT_R_FC_D_CRC_ERR_SHIFT))
#define MSC_FORCE_ERROR_INT_STAT_R_FC_D_TOUT_ERR_SHIFT          (4U)
#define MSC_FORCE_ERROR_INT_STAT_R_FC_D_TOUT_ERR_MASK           ((uint16_t)(1U << MSC_FORCE_ERROR_INT_STAT_R_FC_D_TOUT_ERR_SHIFT))
#define MSC_FORCE_ERROR_INT_STAT_R_FC_C_IDX_ERR_SHIFT           (3U)
#define MSC_FORCE_ERROR_INT_STAT_R_FC_C_IDX_ERR_MASK            ((uint16_t)(1U << MSC_FORCE_ERROR_INT_STAT_R_FC_C_IDX_ERR_SHIFT))
#define MSC_FORCE_ERROR_INT_STAT_R_FC_C_END_BIT_ERR_SHIFT       (2U)
#define MSC_FORCE_ERROR_INT_STAT_R_FC_C_END_BIT_ERR_MASK        ((uint16_t)(1U << MSC_FORCE_ERROR_INT_STAT_R_FC_C_END_BIT_ERR_SHIFT))
#define MSC_FORCE_ERROR_INT_STAT_R_FC_C_CRC_ERR_SHIFT           (1U)
#define MSC_FORCE_ERROR_INT_STAT_R_FC_C_CRC_ERR_MASK            ((uint16_t)(1U << MSC_FORCE_ERROR_INT_STAT_R_FC_C_CRC_ERR_SHIFT))
#define MSC_FORCE_ERROR_INT_STAT_R_FC_C_TOUT_ERR_SHIFT          (0U)
#define MSC_FORCE_ERROR_INT_STAT_R_FC_C_TOUT_ERR_MASK           ((uint16_t)(1U << MSC_FORCE_ERROR_INT_STAT_R_FC_C_TOUT_ERR_SHIFT))

/** @brief ADMA error status register (ADMA_ERR_STAT_R, 0x054) */
#define MSC_ADMA_ERR_STAT_R_ADMA_LEN_ERR_SHIFT      (2U)
#define MSC_ADMA_ERR_STAT_R_ADMA_LEN_ERR_MASK       ((uint32_t)(1UL << MSC_ADMA_ERR_STAT_R_ADMA_LEN_ERR_SHIFT))
#define MSC_ADMA_ERR_STAT_R_ADMA_ERR_STA_SHIFT      (0U)
#define MSC_ADMA_ERR_STAT_R_ADMA_ERR_STA_MASK       ((uint32_t)(0x3UL << MSC_ADMA_ERR_STAT_R_ADMA_ERR_STA_SHIFT))

/** @brief Preset value related register, shared base definition.
 * @note Used by:
 *  PRESET_INIT_R(0x060) / PRESET_DS_R(0x062) / PRESET_HS_R(0x064) /
 *  PRESET_SDR12_R(0x066) / PRESET_SDR25_R(0x068) / PRESET_SDR50_R(0x06A) /
 *  PRESET_SDR104_R(0x06C) / PRESET_DDR50_R(0x06e) / PRESET_UHS2_R(0x074)
 */
#define MSC_PRESET_R_DRV_SEL_VAL_SHIFT              (14U)
#define MSC_PRESET_R_DRV_SEL_VAL_MASK               ((uint16_t)(0x3U << MSC_PRESET_R_DRV_SEL_VAL_SHIFT))
#define MSC_PRESET_R_CLK_GEN_SEL_VAL_SHIFT          (10U)
#define MSC_PRESET_R_CLK_GEN_SEL_VAL_MASK           ((uint16_t)(1U << MSC_PRESET_R_CLK_GEN_SEL_VAL_SHIFT))
#define MSC_PRESET_R_FREQ_SEL_VAL_SHIFT             (0U)
#define MSC_PRESET_R_FREQ_SEL_VAL_MASK              ((uint16_t)(0x3FFU << MSC_PRESET_R_FREQ_SEL_VAL_SHIFT))

/** @brief Slot interrupt status register (SLOT_INTR_STATUS_R, 0x0FC) */
#define MSC_SLOT_INTR_STATUS_R_INTR_SLOT_SHIFT      (0U)
#define MSC_SLOT_INTR_STATUS_R_INTR_SLOT_MASK       ((uint16_t)(0xFFU << MSC_SLOT_INTR_STATUS_R_INTR_SLOT_SHIFT))

/** @brief Host controller version register (HOST_CNTRL_VERS_R, 0x0FE) */
#define MSC_HOST_CNTRL_VERS_R_VENDOR_VERSION_NUM_SHIFT  (8U)
#define MSC_HOST_CNTRL_VERS_R_VENDOR_VERSION_NUM_MASK   ((uint16_t)(0xFFU << MSC_HOST_CNTRL_VERS_R_VENDOR_VERSION_NUM_SHIFT))
#define MSC_HOST_CNTRL_VERS_R_SPEC_VERSION_NUM_SHIFT    (0U)
#define MSC_HOST_CNTRL_VERS_R_SPEC_VERSION_NUM_MASK     ((uint16_t)(0xFFU << MSC_HOST_CNTRL_VERS_R_SPEC_VERSION_NUM_SHIFT))

/** @brief MSHC version related registers, shared base definition.
 * @note Used by:
 *  MSHC_VER_ID_R(0x500) / MSHC_VER_TYPE_R(0x504)
 */
#define MSC_MSHC_VER_R_VALUE_SHIFT          (0U)
#define MSC_MSHC_VER_R_VALUE_MASK           ((uint32_t)(0xFFFFFFFFUL << MSC_MSHC_VER_R_VALUE_SHIFT))

/** @brief MSHC control register (MSHC_CTRL_R, 0x508) */
#define MSC_MSHC_CTRL_R_SW_CG_DIS_SHIFT             (4U)
#define MSC_MSHC_CTRL_R_SW_CG_DIS_MASK              ((uint32_t)(1UL << MSC_MSHC_CTRL_R_SW_CG_DIS_SHIFT))
#define MSC_MSHC_CTRL_R_CMD_CONFLICT_CHECK_SHIFT    (0U)
#define MSC_MSHC_CTRL_R_CMD_CONFLICT_CHECK_MASK     ((uint32_t)(1UL << MSC_MSHC_CTRL_R_CMD_CONFLICT_CHECK_SHIFT))

/** @brief EMMC control register (EMMC_CTRL_R, 0x52C) */
#define MSC_EMMC_CTRL_R_CQE_PREFETCH_DISABLE_SHIFT      (10U)
#define MSC_EMMC_CTRL_R_CQE_PREFETCH_DISABLE_MASK       ((uint32_t)(1UL << MSC_EMMC_CTRL_R_CQE_PREFETCH_DISABLE_SHIFT))
#define MSC_EMMC_CTRL_R_CQE_ALGO_SEL_SHIFT              (9U)
#define MSC_EMMC_CTRL_R_CQE_ALGO_SEL_MASK               ((uint32_t)(1UL << MSC_EMMC_CTRL_R_CQE_ALGO_SEL_SHIFT))
#define MSC_EMMC_CTRL_R_EMMC_RST_N_OE_SHIFT             (3U)
#define MSC_EMMC_CTRL_R_EMMC_RST_N_OE_MASK              ((uint32_t)(1UL << MSC_EMMC_CTRL_R_EMMC_RST_N_OE_SHIFT))
#define MSC_EMMC_CTRL_R_EMMC_RST_N_SHIFT                (2U)
#define MSC_EMMC_CTRL_R_EMMC_RST_N_MASK                 ((uint32_t)(1UL << MSC_EMMC_CTRL_R_EMMC_RST_N_SHIFT))
#define MSC_EMMC_CTRL_R_DISABLE_DATA_CRC_CHK_SHIFT      (1U)
#define MSC_EMMC_CTRL_R_DISABLE_DATA_CRC_CHK_MASK       ((uint32_t)(1UL << MSC_EMMC_CTRL_R_DISABLE_DATA_CRC_CHK_SHIFT))
#define MSC_EMMC_CTRL_R_CARD_IS_EMMC_SHIFT              (0U)
#define MSC_EMMC_CTRL_R_CARD_IS_EMMC_MASK               ((uint32_t)(1UL << MSC_EMMC_CTRL_R_CARD_IS_EMMC_SHIFT))

/** @brief Tuning and auto-tuning control register (AT_CTRL_R, 0x540) */
#define MSC_AT_CTRL_R_SWIN_TH_VAL_SHIFT         (24U)
#define MSC_AT_CTRL_R_SWIN_TH_VAL_MASK          ((uint32_t)(0xFFUL << MSC_AT_CTRL_R_SWIN_TH_VAL_SHIFT))
#define MSC_AT_CTRL_R_POST_CHANGE_DLY_SHIFT     (19U)
#define MSC_AT_CTRL_R_POST_CHANGE_DLY_MASK      ((uint32_t)(0x3UL << MSC_AT_CTRL_R_POST_CHANGE_DLY_SHIFT))
#define MSC_AT_CTRL_R_PRE_CHANGE_DLY_SHIFT      (17U)
#define MSC_AT_CTRL_R_PRE_CHANGE_DLY_MASK       ((uint32_t)(0x3UL << MSC_AT_CTRL_R_PRE_CHANGE_DLY_SHIFT))
#define MSC_AT_CTRL_R_TUNE_CLK_STOP_EN_SHIFT    (16U)
#define MSC_AT_CTRL_R_TUNE_CLK_STOP_EN_MASK     ((uint32_t)(1UL << MSC_AT_CTRL_R_TUNE_CLK_STOP_EN_SHIFT))
#define MSC_AT_CTRL_R_SW_TUNE_EN_SHIFT          (4U)
#define MSC_AT_CTRL_R_SW_TUNE_EN_MASK           ((uint32_t)(1UL << MSC_AT_CTRL_R_SW_TUNE_EN_SHIFT))
#define MSC_AT_CTRL_R_RPT_TUNE_ERR_SHIFT        (3U)
#define MSC_AT_CTRL_R_RPT_TUNE_ERR_MASK         ((uint32_t)(1UL << MSC_AT_CTRL_R_RPT_TUNE_ERR_SHIFT))
#define MSC_AT_CTRL_R_SWIN_TH_EN_SHIFT          (2U)
#define MSC_AT_CTRL_R_SWIN_TH_EN_MASK           ((uint32_t)(1UL << MSC_AT_CTRL_R_SWIN_TH_EN_SHIFT))

/** @brief Tuning and auto-tuning status register (AT_STAT_R, 0x544) */
#define MSC_AT_STAT_R_PH_SEL_CODE_SHIFT     (0U)
#define MSC_AT_STAT_R_PH_SEL_CODE_MASK      ((uint32_t)(0x7UL << MSC_AT_STAT_R_PH_SEL_CODE_SHIFT))

/** @brief Low-power control register (LP_CTRL_R, 0x550) */
#define MSC_LP_CTRL_R_LP_TH_VAL_SHIFT       (8U)
#define MSC_LP_CTRL_R_LP_TH_VAL_MASK        ((uint32_t)(0xFFUL << MSC_LP_CTRL_R_LP_TH_VAL_SHIFT))
#define MSC_LP_CTRL_R_LP_TH_EN_SHIFT        (7U)
#define MSC_LP_CTRL_R_LP_TH_EN_MASK         ((uint32_t)(1UL << MSC_LP_CTRL_R_LP_TH_EN_SHIFT))
#define MSC_LP_CTRL_R_LP_CNT_SHIFT          (0U)
#define MSC_LP_CTRL_R_LP_CNT_MASK           ((uint32_t)(0x7FUL << MSC_LP_CTRL_R_LP_CNT_SHIFT))

#ifdef __cplusplus
}
#endif

#endif /* G32S10_MSC_REGS_H */
