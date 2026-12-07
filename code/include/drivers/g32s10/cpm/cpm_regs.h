/**
 * @file cpm_regs.h
 * @brief G32S10 CPM/AON register layout, field masks, and hardware values.
 */
#ifndef G32S10_CPM_REGS_H
#define G32S10_CPM_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

/**
 * @brief G32S10 CPM register layout.
 */
typedef struct {
    __IO uint32_t cpccr;          /**< 0x000 CPU/bus clock control. */
    __IO uint32_t lpcr;           /**< 0x004 Low-power control. */
    uint32_t reserved_0[1];       /**< 0x008 Reserved. */
    __IO uint32_t cppcr;          /**< 0x00C PLL control. */
    __IO uint32_t cpapcr;         /**< 0x010 APLL control. */
    __IO uint32_t cpmpcr;         /**< 0x014 MPLL control. */
    __IO uint32_t cpapacr;        /**< 0x018 APLL aux control. */
    __IO uint32_t cpmpacr;        /**< 0x01C MPLL aux control. */
    __IO uint32_t pswcst0;        /**< 0x020 Power switch status 0. */
    __IO uint32_t opcr;           /**< 0x024 Oscillator/power control. */
    __IO uint32_t pswcst1;        /**< 0x028 Power switch status 1. */
    __IO uint32_t cpccr1;         /**< 0x02C HM/PM clock control. */
    __IO uint32_t psramcdr;       /**< 0x030 PSRAM clock divider. */
    __IO uint32_t cpspr;          /**< 0x034 Clock switch parameter. */
    __IO uint32_t cpsppr;         /**< 0x038 Clock switch parameter protection. */
    __IO uint32_t usbpcr;         /**< 0x03C USB parameter control. */
    __IO uint32_t usbrdt;         /**< 0x040 USB reset detect timer. */
    uint32_t reserved_1[1];       /**< 0x044 Reserved. */
    __IO uint32_t usbpcr1;        /**< 0x048 USB parameter control 1. */
    __IO uint32_t rsacdr;         /**< 0x04C RSA clock divider. */
    __IO uint32_t uartcdr;        /**< 0x050 UART clock divider. */
    __IO uint32_t maccdr;         /**< 0x054 MAC clock divider. */
    __IO uint32_t sfccdr;         /**< 0x058 SFC clock divider. */
    __IO uint32_t pwmcdr;         /**< 0x05C PWM clock divider. */
    __IO uint32_t ssi_slv0cdr;    /**< 0x060 SSI (SPI) slave0 clock divider. */
    __IO uint32_t lpcdr;          /**< 0x064 LCD clock divider. */
    __IO uint32_t msc0cdr;        /**< 0x068 MSC0 clock divider. */
    __IO uint32_t pwmacdr;        /**< 0x06C PWMA clock divider. */
    __IO uint32_t i2stcdr;        /**< 0x070 I2S transmit clock divider. */
    __IO uint32_t ssi0cdr;        /**< 0x074 SSI0 (SPI0) clock divider. */
    __IO uint32_t i2stcdr1;       /**< 0x078 I2S transmit clock divider 1. */
    __IO uint32_t cim0cdr;        /**< 0x07C CIM0 clock divider. */
    __IO uint32_t i2srcdr;        /**< 0x080 I2S receive clock divider. */
    __IO uint32_t ssi1cdr;        /**< 0x084 SSI1 (SPI1) clock divider. */
    __IO uint32_t i2srcdr1;       /**< 0x088 I2S receive clock divider 1. */
    __IO uint32_t osc_ctrl;       /**< 0x08C Oscillator control. */
    __IO uint32_t ssi_slv1cdr;    /**< 0x090 SSI (SPI) slave1 clock divider. */
    __IO uint32_t cim1cdr;        /**< 0x094 CIM1 clock divider. */
    __IO uint32_t can0cdr;        /**< 0x098 CAN0 clock divider. */
    __IO uint32_t can1cdr;        /**< 0x09C CAN1 clock divider. */
    __IO uint32_t tpccdr;         /**< 0x0A0 TPC clock divider. */
    __IO uint32_t msc1cdr;        /**< 0x0A4 MSC1 clock divider. */
    __IO uint32_t sadc0cdr;       /**< 0x0A8 SADC0 clock divider. */
    __IO uint32_t sadc1cdr;       /**< 0x0AC SADC1 clock divider. */
    __IO uint32_t cpm_intr;       /**< 0x0B0 CPM interrupt status. */
    __IO uint32_t cpm_intre;      /**< 0x0B4 CPM interrupt enable. */
    __IO uint32_t jpegcdr;        /**< 0x0B8 JPEG clock divider. */
    __IO uint32_t mscalercdr;     /**< 0x0BC MScaler clock divider. */
    __IO uint32_t ispmcdr;        /**< 0x0C0 ISP clock divider. */
    __IO uint32_t srbc;           /**< 0x0C4 Soft reset/bus control. */
    __IO uint32_t mprio0;         /**< 0x0C8 Master priority 0. */
    __IO uint32_t mprio1;         /**< 0x0CC Master priority 1. */
    __IO uint32_t drcg;           /**< 0x0D0 Dynamic register clock gate. */
    __I  uint32_t cpcsr;          /**< 0x0D4 Clock status. */
    __IO uint32_t mac_ptpcdr;     /**< 0x0D8 MAC PTP clock divider. */
    __IO uint32_t marbctr;        /**< 0x0DC Memory arbiter control. */
    __IO uint32_t macptp_tsp0;    /**< 0x0E0 MAC PTP timestamp 0. */
    __IO uint32_t macptp_tsp1;    /**< 0x0E4 MAC PTP timestamp 1. */
    __IO uint32_t macphyc;        /**< 0x0E8 MAC PHY control. */
    __IO uint32_t mestsel;        /**< 0x0EC Metastability cycle select. */
    __IO uint32_t memctrl_ma0;    /**< 0x0F0 RAM timing control 0. */
    __IO uint32_t memctrl_ma1;    /**< 0x0F4 RAM timing control 1. */
} cpm_regs_t;

/**
 * @brief G32S10 AON register layout.
 */
typedef struct {
    __IO uint32_t roscc;          /**< 0x000 ROSC/LP/RT clock control. */
    __IO uint32_t memcl;          /**< 0x004 Memory control. */
    __IO uint32_t slpcl;          /**< 0x008 Sleep control. */
    __IO uint32_t rstcl;          /**< 0x00C Reset control. */
    __IO uint32_t lpclkgr;        /**< 0x010 LP clock gate control. */
    __IO uint32_t hpclkgr0;       /**< 0x014 HP0 clock gate control. */
    __IO uint32_t hpclkgr1;       /**< 0x018 HP1 clock gate control. */
    __IO uint32_t retention;      /**< 0x01C Retention control. */
    __O  uint32_t trimc;          /**< 0x020 Trim control. */
    __IO uint32_t trims;          /**< 0x024 Trim status. */
    uint32_t reserved_0[2];       /**< 0x028-0x02C Reserved. */
    __IO uint32_t swc0;           /**< 0x030 Switch control 0. */
    __IO uint32_t swc1;           /**< 0x034 Switch control 1. */
    __IO uint32_t swc2;           /**< 0x038 Switch control 2. */
    __IO uint32_t swc3;           /**< 0x03C Switch control 3. */
    __IO uint32_t swc4;           /**< 0x040 Switch control 4. */
    __IO uint32_t swc5;           /**< 0x044 Switch control 5. */
    __IO uint32_t swc6;           /**< 0x048 Switch control 6. */
    __IO uint32_t swc7;           /**< 0x04C Switch control 7. */
    __IO uint32_t i2stcdr;        /**< 0x050 I2S transmit clock divider. */
    __IO uint32_t i2stcdr1;       /**< 0x054 I2S transmit clock divider 1. */
    __IO uint32_t i2srcdr;        /**< 0x058 I2S receive clock divider. */
    __IO uint32_t i2srcdr1;       /**< 0x05C I2S receive clock divider 1. */
    uint32_t reserved_1[40];      /**< 0x060-0x0FC Reserved. */
    __IO uint32_t flag;           /**< 0x100 AON flag. */
    uint32_t reserved_2[895];     /**< 0x104-0xEFC Reserved. */
    __I  uint32_t chipid;         /**< 0xF00 Chip ID. */
} aon_regs_t;

/**
 * @brief CPM and AON register block instances.
 */
#define CPM                                ((cpm_regs_t *)(uintptr_t)CPM_IOBASE)
#define AON                                ((aon_regs_t *)(uintptr_t)AON_IOBASE)

/**
 * @brief CPCCR (0x000) SCLK_A, CPU, H1, H2/P source, CE, and divider masks.
 * @note Divider fields are zero-based register values: field 0 means divide
 *       by 1, field 1 means divide by 2, and so on.
 */
#define CPCCR_SCLK_A_SRC_SHIFT             30U
#define CPCCR_SCLK_A_SRC_MASK              (0x3U << CPCCR_SCLK_A_SRC_SHIFT)
#define CPCCR_CPU_SRC_SHIFT                28U
#define CPCCR_CPU_SRC_MASK                 (0x3U << CPCCR_CPU_SRC_SHIFT)
#define CPCCR_H1_SRC_SHIFT                 26U
#define CPCCR_H1_SRC_MASK                  (0x3U << CPCCR_H1_SRC_SHIFT)
#define CPCCR_H2_P_SRC_SHIFT               24U
#define CPCCR_H2_P_SRC_MASK                (0x3U << CPCCR_H2_P_SRC_SHIFT)

#define CPCCR_CPU_CE_BIT                   22U
#define CPCCR_H1_CE_BIT                    21U
#define CPCCR_H2_P_CE_BIT                  20U

#define CPCCR_PCLK_DIV_SHIFT               16U
#define CPCCR_PCLK_DIV_MASK                (0xFU << CPCCR_PCLK_DIV_SHIFT)
#define CPCCR_H2CLK_DIV_SHIFT              12U
#define CPCCR_H2CLK_DIV_MASK               (0xFU << CPCCR_H2CLK_DIV_SHIFT)
#define CPCCR_H1CLK_DIV_SHIFT              8U
#define CPCCR_H1CLK_DIV_MASK               (0xFU << CPCCR_H1CLK_DIV_SHIFT)
#define CPCCR_L2CLK_DIV_SHIFT              4U
#define CPCCR_L2CLK_DIV_MASK               (0xFU << CPCCR_L2CLK_DIV_SHIFT)
#define CPCCR_CCLK_DIV_SHIFT               0U
#define CPCCR_CCLK_DIV_MASK                (0xFU << CPCCR_CCLK_DIV_SHIFT)

/**
 * @brief SCLK_A source encodings used by CPCCR SCLK_A source field.
 */
typedef enum {
    CPM_SCLK_A_SRC_NONE = 0U,
    CPM_SCLK_A_SRC_EXCLK = 1U,
    CPM_SCLK_A_SRC_APLL = 2U,
} cpm_sclk_a_source_t;

/**
 * @brief Main clock source encodings used by CPCCR/CPCCR1 source fields.
 */
typedef enum {
    CPM_MAIN_SRC_NONE = 0U,
    CPM_MAIN_SRC_SCLK_A = 1U,
    CPM_MAIN_SRC_MPLL = 2U,
} cpm_main_source_t;

/**
 * @brief LPCR (0x004) low-power control and power-down counter masks.
 * @note TNPU_PD_CNT reset/default value is 0x1F. PD_CNT reset/default value is
 *       0x3F. LPC_R selects the low-power control result mode.
 */
#define LPCR_TNPU_PD_BIT                   31U
#define LPCR_TNPU_PD_STATE_BIT             30U
#define LPCR_TNPU_PD_CNT_SHIFT             10U
#define LPCR_TNPU_PD_CNT_MASK              (0xFFFU << LPCR_TNPU_PD_CNT_SHIFT)
#define LPCR_PD_CNT_SHIFT                  4U
#define LPCR_PD_CNT_MASK                   (0x3FU << LPCR_PD_CNT_SHIFT)
#define LPCR_LPC_R_SHIFT                   0U
#define LPCR_LPC_R_MASK                    (0x3U << LPCR_LPC_R_SHIFT)

/**
 * @brief Sleep instruction mode encodings used by sleep-control fields.
 */
typedef enum {
    CPM_SLEEP_INSTRUCTION_MODE_IDLE = 0U,
    CPM_SLEEP_INSTRUCTION_MODE_SLEEP = 1U,
} cpm_sleep_instruction_mode_t;

/**
 * @brief CPPCR (0x00C) PLL bypass, DAC power-down, and PLL stability masks.
 */
#define CPPCR_ADAC_PD_BIT                  31U
#define CPPCR_APLL_BP_BIT                  30U
#define CPPCR_MDAC_PD_BIT                  29U
#define CPPCR_MPLL_BP_BIT                  28U
#define CPPCR_PLLST_SHIFT                  0U
#define CPPCR_PLLST_MASK                   (0xFFU << CPPCR_PLLST_SHIFT)

/**
 * @brief APLL/MPLL control register feedback, reference, divider, and status masks.
 * @note PLL output divider 1 should be greater than or equal to output divider 2.
 *       Divider 1 must not be smaller than divider 2.
 */
#define PLL_M_SHIFT                        20U
#define PLL_M_MASK                         (0xFFFU << PLL_M_SHIFT)
#define PLL_N_SHIFT                        14U
#define PLL_N_MASK                         (0x3FU << PLL_N_SHIFT)
#define PLL_OD1_SHIFT                      11U
#define PLL_OD1_MASK                       (0x7U << PLL_OD1_SHIFT)
#define PLL_OD2_SHIFT                      8U
#define PLL_OD2_MASK                       (0x7U << PLL_OD2_SHIFT)
#define PLL_DSMPD_BIT                      7U
#define PLL_PHASEPD_BIT                    6U
#define PLL_POSTDIVPD_BIT                  5U
#define PLL_VCOPD_BIT                      4U
#define PLL_ON_BIT                         3U
#define PLL_LOCK_BIT                       2U
#define PLL_ENABLE_BIT                     0U

/**
 * @brief APLL/MPLL auxiliary fractional value masks.
 */
#define PLL_FRAC_SHIFT                     0U
#define PLL_FRAC_MASK                      (0xFFFFFFU << PLL_FRAC_SHIFT)

/**
 * @brief PSWCST0 (0x020) power-switch status masks for switch groups 0 and 1.
 */
#define PSWCST0_PSWC1ST_SHIFT              16U
#define PSWCST0_PSWC1ST_MASK               (0xFFFU << PSWCST0_PSWC1ST_SHIFT)
#define PSWCST0_PSWC0ST_SHIFT              0U
#define PSWCST0_PSWC0ST_MASK               (0xFFFU << PSWCST0_PSWC0ST_SHIFT)

/**
 * @brief OPCR (0x024) oscillator, idle, interrupt mask, and power control masks.
 * @note SPENDN0 controls whether USB PHY is forced into suspend mode. Value 0
 *       means forced suspend; value 1 means the PHY is not forced into suspend.
 */
#define OPCR_IDLE_DIS_BIT                  31U
#define OPCR_MASK_INT_BIT                  30U
#define OPCR_SS_SDM_SHIFT                  25U
#define OPCR_SS_SDM_MASK                   (0x3U << OPCR_SS_SDM_SHIFT)
#define OPCR_REQ_MODE_BIT                  24U
#define OPCR_GATE_USBPHY_CLK_BIT           23U
#define OPCR_NEMC_ROM_CLR_DS_EN_BIT        22U
#define OPCR_O1ST_SHIFT                    8U
#define OPCR_O1ST_MASK                     (0xFFFU << OPCR_O1ST_SHIFT)
#define OPCR_SPENDN0_BIT                   7U
#define OPCR_O1SE_BIT                      4U
#define OPCR_PD_BIT                        3U
#define OPCR_BUS_MODE_BIT                  1U

/**
 * @brief AHB asynchronous bridge mode encodings.
 */
typedef enum {
    CPM_AHB_ASYNC_BRIDGE_MODE_NORMAL = 0U,
    CPM_AHB_ASYNC_BRIDGE_MODE_ACCELERATED = 1U,
} cpm_ahb_async_bridge_mode_t;

/**
 * @brief PSWCST1 (0x028) power-switch status masks for switch groups 2 and 3.
 */
#define PSWCST1_PSWC3ST_SHIFT              16U
#define PSWCST1_PSWC3ST_MASK               (0xFFFU << PSWCST1_PSWC3ST_SHIFT)
#define PSWCST1_PSWC2ST_SHIFT              0U
#define PSWCST1_PSWC2ST_MASK               (0xFFFU << PSWCST1_PSWC2ST_SHIFT)

/**
 * @brief CPCCR1 (0x02C) V0 and HM/PM source, CE, stop, and divider masks.
 * @note Divider fields are zero-based register values: field 0 means divide
 *       by 1, field 1 means divide by 2, and so on.
 */
#define CPCCR1_V0_SRC_SHIFT                30U
#define CPCCR1_V0_SRC_MASK                 (0x3U << CPCCR1_V0_SRC_SHIFT)
#define CPCCR1_V0_CE_BIT                   29U
#define CPCCR1_V0_STOP_BIT                 28U
#define CPCCR1_V0CLK_DIV_SHIFT             24U
#define CPCCR1_V0CLK_DIV_MASK              (0xFU << CPCCR1_V0CLK_DIV_SHIFT)
#define CPCCR1_HM_PM_SRC_SHIFT             9U
#define CPCCR1_HM_PM_SRC_MASK              (0x3U << CPCCR1_HM_PM_SRC_SHIFT)
#define CPCCR1_HM_PM_CE_BIT                8U
#define CPCCR1_PMCLK_DIV_SHIFT             4U
#define CPCCR1_PMCLK_DIV_MASK              (0xFU << CPCCR1_PMCLK_DIV_SHIFT)

/**
 * @brief Common module CDR source, CE, busy, stop, and divider masks.
 * @note DIV fields are zero-based register values: field 0 means divide by 1,
 *       field 1 means divide by 2, and so on.
 */
#define MODULE_CLOCK_CS_SHIFT              30U
#define MODULE_CLOCK_CS_MASK               (0x3U << MODULE_CLOCK_CS_SHIFT)
#define MODULE_CLOCK_CE_BIT                29U
#define MODULE_CLOCK_BUSY_BIT              28U
#define MODULE_CLOCK_STOP_BIT              27U
#define MODULE_CLOCK_DIV_SHIFT             0U
#define MODULE_CLOCK_DIV_4BIT_MASK         0x0FU
#define MODULE_CLOCK_DIV_8BIT_MASK         0xFFU

/**
 * @brief Common module CDR source encodings.
 * @note Value 2 is interpreted by the target CDR type. It selects EXCLK for
 *       UART/CAN/SADC and APLL_DIV8 for MSC.
 */
typedef enum {
    CPM_MODULE_SRC_SCLK_A = 0U,
    CPM_MODULE_SRC_MPLL = 1U,
    CPM_MODULE_SRC_EXTAL_OR_APLL_DIV8 = 2U,
    CPM_MODULE_SRC_EXTAL = 3U,
} cpm_module_source_t;

/**
 * @brief External-clock CDR special control masks.
 * @note This bit is shared by CDRs whose source mux can select an external
 *       clock input.
 */
#define EXCLK_CDR_EXCLK_EN_BIT             20U

/**
 * @brief CPSPPR (0x038) clock-switch parameter protection key masks.
 * @note Write CPSPPR_KEY_VALUE to the key field when unlocking protected
 *       clock-switch parameter updates.
 */
#define CPSPPR_KEY_VALUE                   0x5A5AU
#define CPSPPR_KEY_SHIFT                   0U
#define CPSPPR_KEY_MASK                    (0xFFFFU << CPSPPR_KEY_SHIFT)

/**
 * @brief USBPCR (0x03C) USB PHY parameter control masks.
 */
#define USBPCR_POR_BIT                     22U

/**
 * @brief USB scaledown mode encodings used by USB PHY control fields.
 */
typedef enum {
    CPM_USB_SCALEDOWN_DISABLED = 0U,
    CPM_USB_SCALEDOWN_DEVICE_SUSPEND_RESUME_ONLY = 1U,
    CPM_USB_SCALEDOWN_OTHER_MODES_ONLY = 2U,
    CPM_USB_SCALEDOWN_ALL = 3U,
} cpm_usb_scaledown_mode_t;

/**
 * @brief USBRDT (0x040) USB reset detect and IDDIG masks.
 */
#define USBRDT_UTMI_RST_BIT                27U
#define USBRDT_IDDIG_EN_BIT                1U
#define USBRDT_IDDIG_REG_BIT               0U
#define USBRDT_IDDIG_REG_SHIFT             USBRDT_IDDIG_REG_BIT
#define USBRDT_IDDIG_REG_MASK              ((uint32_t)1U << USBRDT_IDDIG_REG_SHIFT)

/**
 * @brief USB IDDIG sampled value encodings.
 */
typedef enum {
    CPM_USB_IDDIG_MINI_A = 0U,
    CPM_USB_IDDIG_MINI_B = 1U,
} cpm_usb_iddig_t;

/**
 * @brief USBPCR1 (0x048) USB D+/D- pull-down enable masks.
 */
#define USBPCR1_DPPD_EN_BIT                29U
#define USBPCR1_DMPD_EN_BIT                28U

/**
 * @brief UARTCDR (0x050) UART clock special control masks.
 * @note EXCLK_EN enables the external UART clock source path in addition to
 *       the common CDR source/divider fields.
 */
#define UARTCDR_EXCLK_EN_BIT               20U

/**
 * @brief UART clock source encodings used by UARTCDR.
 */
typedef enum {
    CPM_UART_CLOCK_SOURCE_SCLK_A = 0U,
    CPM_UART_CLOCK_SOURCE_MPLL = 1U,
    CPM_UART_CLOCK_SOURCE_EXCLK = 2U,
} cpm_uart_clock_source_t;

/**
 * @brief SFCCDR (0x058) SFC clock special control masks.
 * @note ORI_SEL selects the SFC device clock output mode.
 */
#define SFCCDR_ORI_SEL_SHIFT               8U
#define SFCCDR_ORI_SEL_MASK                (0x3U << SFCCDR_ORI_SEL_SHIFT)

/**
 * @brief SFC device clock output mode encodings used by SFCCDR ORI_SEL.
 */
typedef enum {
    CPM_SFC_DEVICE_CLOCK_TEST_CLK0 = 0U,
    CPM_SFC_DEVICE_CLOCK_DIV_CLK = 1U,
    CPM_SFC_DEVICE_CLOCK_DIV_CLK_HALF = 2U,
    CPM_SFC_DEVICE_CLOCK_RESERVED = 3U,
} cpm_sfc_device_clock_t;

/**
 * @brief LPCDR (0x064) LCD clock special control masks.
 */
#define LPCDR_LCD_IO_SEL_BIT               26U

/**
 * @brief MSCxCDR (0x068/0x0A4) MSC source, phase, tuning, and divider masks.
 * @note MSC0 has an EXCLK_EN bit. RX_SEL and TX_SEL hold phase selections.
 */
#define MSC0CDR_EXCLK_EN_BIT               21U
#define MSC_CDR_TUNINGDIS_BIT              20U
#define MSC_CDR_RX_SEL_SHIFT               17U
#define MSC_CDR_RX_SEL_MASK                (0x7U << MSC_CDR_RX_SEL_SHIFT)
#define MSC_CDR_TX_SEL_SHIFT               15U
#define MSC_CDR_TX_SEL_MASK                (0x3U << MSC_CDR_TX_SEL_SHIFT)
#define MSC_CDR_DIV_SHIFT                  0U
#define MSC_CDR_DIV_MASK                   (0xFFU << MSC_CDR_DIV_SHIFT)

/**
 * @brief MSC clock source encodings used by MSCxCDR.
 */
typedef enum {
    CPM_MSC_CLOCK_SOURCE_SCLK_A = 0U,
    CPM_MSC_CLOCK_SOURCE_MPLL = 1U,
    CPM_MSC_CLOCK_SOURCE_APLL_DIV8 = 2U,
    CPM_MSC_CLOCK_SOURCE_EXCLK = 3U,
} cpm_msc_clock_source_t;

/**
 * @brief MSC receive phase encodings used by MSC_CDR_RX_SEL.
 */
typedef enum {
    CPM_MSC_RX_PHASE_0 = 0U,
    CPM_MSC_RX_PHASE_45 = 1U,
    CPM_MSC_RX_PHASE_90 = 2U,
    CPM_MSC_RX_PHASE_135 = 3U,
    CPM_MSC_RX_PHASE_180 = 4U,
    CPM_MSC_RX_PHASE_225 = 5U,
    CPM_MSC_RX_PHASE_270 = 6U,
    CPM_MSC_RX_PHASE_315 = 7U,
    /* For software use only to determine unknown/invalid and non-writable registers */
    CPM_MSC_RX_PHASE_UNKNOWN = 8U,
} cpm_msc_rx_phase_t;

/**
 * @brief MSC transmit phase encodings used by MSC_CDR_TX_SEL.
 */
typedef enum {
    CPM_MSC_TX_PHASE_90 = 0U,
    CPM_MSC_TX_PHASE_135 = 1U,
    CPM_MSC_TX_PHASE_180 = 2U,
    CPM_MSC_TX_PHASE_270 = 3U,
    /* For software use only to determine unknown/invalid and non-writable registers */
    CPM_MSC_TX_PHASE_UNKNOWN = 4U,
} cpm_msc_tx_phase_t;

/**
 * @brief I2S CDR (0x070/0x080) source, CE, M divider, and N divider masks.
 * @note Output rate is derived as Fin * M / N by the HAL.
 */
#define I2S_CDR_SOURCE_SHIFT               30U
#define I2S_CDR_SOURCE_MASK                (0x3U << I2S_CDR_SOURCE_SHIFT)
#define I2S_CDR_CE_BIT                     29U
#define I2S_CDR_DIV_M_SHIFT                20U
#define I2S_CDR_DIV_M_MASK                 (0x1FFU << I2S_CDR_DIV_M_SHIFT)
#define I2S_CDR_DIV_N_SHIFT                0U
#define I2S_CDR_DIV_N_MASK                 (0xFFFFFU << I2S_CDR_DIV_N_SHIFT)

/**
 * @brief I2S clock source encodings used by CPM/AON I2S CDRs.
 */
typedef enum {
    CPM_I2S_CLOCK_SOURCE_SCLK_A = 0U,
    CPM_I2S_CLOCK_SOURCE_MPLL = 1U,
} cpm_i2s_clock_source_t;

/**
 * @brief I2S CDR1 (0x078/0x088) N/D mode and D divider masks.
 * @note The spec recommends using D = N / 2 for the common I2S D-path case.
 */
#define I2S_CDR1_NEN_BIT                   31U
#define I2S_CDR1_DEN_BIT                   30U
#define I2S_CDR1_DIV_D_SHIFT               0U
#define I2S_CDR1_DIV_D_MASK                (0xFFFFFU << I2S_CDR1_DIV_D_SHIFT)

/**
 * @brief OSC_CTRL (0x08C) oscillator drive-strength masks.
 */
#define OSC_CTRL_DS_SHIFT                  0U
#define OSC_CTRL_DS_MASK                   (0x3U << OSC_CTRL_DS_SHIFT)

/**
 * @brief Oscillator drive-strength encodings used by OSC_CTRL DS.
 */
typedef enum {
    CPM_OSC_DS_0 = 0U,
    CPM_OSC_DS_1 = 1U,
    CPM_OSC_DS_2 = 2U,
    CPM_OSC_DS_3 = 3U,
} cpm_osc_drive_strength_t;

/**
 * @brief CPM_INTR (0x0B0) interrupt status bits.
 * @note Reading CPM_INTR clears both ADEV and VBUS interrupt status bits in
 *       hardware. Cache one full read before testing individual bits.
 */
#define CPM_INTR_VBUS_BIT                  1U
#define CPM_INTR_ADEV_BIT                  0U

/**
 * @brief CPM_INTRE (0x0B4) interrupt enable bits.
 */
#define CPM_INTRE_VBUS_BIT                 1U
#define CPM_INTRE_ADEV_BIT                 0U

/**
 * @brief SRBC (0x0C4) soft reset, stop request, and stop acknowledge masks.
 * @note STP bits request bus/module stop, ACK bits report stop acknowledge,
 *       and SR bits assert the corresponding software reset.
 */
#define SRBC_JPEG_DEC_STP_BIT              31U
#define SRBC_JPEG_DEC_ACK_BIT              30U
#define SRBC_TNPU_STP_BIT                  28U
#define SRBC_TNPU_ACK_BIT                  27U
#define SRBC_JPEG_STP_BIT                  25U
#define SRBC_JPEG_ACK_BIT                  24U
#define SRBC_JPEG_SR_BIT                   23U
#define SRBC_MSCALER_STP_BIT               22U
#define SRBC_MSCALER_ACK_BIT               21U
#define SRBC_MSCALER_SR_BIT                20U
#define SRBC_ISP_STP_BIT                   19U
#define SRBC_ISP_ACK_BIT                   18U
#define SRBC_SADC1_SR_BIT                  16U
#define SRBC_SADC0_SR_BIT                  15U
#define SRBC_CAN1_SR_BIT                   13U
#define SRBC_CAN0_SR_BIT                   12U
#define SRBC_TPC_SR_BIT                    11U
#define SRBC_JPEG_DEC_SR_BIT               10U
#define SRBC_CIM_SR_BIT                    9U
#define SRBC_LCD_SR_BIT                    8U
#define SRBC_AHB2_STP_BIT                  6U
#define SRBC_AHB2_ACK_BIT                  5U
#define SRBC_CPU_STP_BIT                   4U
#define SRBC_CPU_ACK_BIT                   3U
#define SRBC_MSC1_SR_BIT                   2U
#define SRBC_MSC0_SR_BIT                   1U

/**
 * @brief MPRIO0 (0x0C8) channel ready-select and priority masks.
 */
#define MPRIO0_CH6_HREADY_SEL_BIT          31U
#define MPRIO0_CH5_HREADY_SEL_BIT          30U
#define MPRIO0_CH7_PRIO_SHIFT              21U
#define MPRIO0_CH7_PRIO_MASK               (0x7U << MPRIO0_CH7_PRIO_SHIFT)
#define MPRIO0_CH6_PRIO_SHIFT              18U
#define MPRIO0_CH6_PRIO_MASK               (0x7U << MPRIO0_CH6_PRIO_SHIFT)
#define MPRIO0_CH5_PRIO_SHIFT              15U
#define MPRIO0_CH5_PRIO_MASK               (0x7U << MPRIO0_CH5_PRIO_SHIFT)
#define MPRIO0_CH4_PRIO_SHIFT              12U
#define MPRIO0_CH4_PRIO_MASK               (0x7U << MPRIO0_CH4_PRIO_SHIFT)
#define MPRIO0_CH3_PRIO_SHIFT              9U
#define MPRIO0_CH3_PRIO_MASK               (0x7U << MPRIO0_CH3_PRIO_SHIFT)
#define MPRIO0_CH2_PRIO_SHIFT              6U
#define MPRIO0_CH2_PRIO_MASK               (0x7U << MPRIO0_CH2_PRIO_SHIFT)
#define MPRIO0_CH1_PRIO_SHIFT              3U
#define MPRIO0_CH1_PRIO_MASK               (0x7U << MPRIO0_CH1_PRIO_SHIFT)
#define MPRIO0_CH0_PRIO_SHIFT              0U
#define MPRIO0_CH0_PRIO_MASK               (0x7U << MPRIO0_CH0_PRIO_SHIFT)

/**
 * @brief MPRIO1 (0x0CC) H0M, X1M, and X0M priority masks.
 */
#define MPRIO1_H0M2_PRIO_SHIFT             30U
#define MPRIO1_H0M2_PRIO_MASK              (0x3U << MPRIO1_H0M2_PRIO_SHIFT)
#define MPRIO1_H0M1_PRIO_SHIFT             28U
#define MPRIO1_H0M1_PRIO_MASK              (0x3U << MPRIO1_H0M1_PRIO_SHIFT)
#define MPRIO1_H0M0_PRIO_SHIFT             26U
#define MPRIO1_H0M0_PRIO_MASK              (0x3U << MPRIO1_H0M0_PRIO_SHIFT)
#define MPRIO1_X1M2_PRIO_SHIFT             12U
#define MPRIO1_X1M2_PRIO_MASK              (0x3U << MPRIO1_X1M2_PRIO_SHIFT)
#define MPRIO1_X1M1_PRIO_SHIFT             10U
#define MPRIO1_X1M1_PRIO_MASK              (0x3U << MPRIO1_X1M1_PRIO_SHIFT)
#define MPRIO1_X1M0_PRIO_SHIFT             8U
#define MPRIO1_X1M0_PRIO_MASK              (0x3U << MPRIO1_X1M0_PRIO_SHIFT)
#define MPRIO1_X0M3_PRIO_SHIFT             6U
#define MPRIO1_X0M3_PRIO_MASK              (0x3U << MPRIO1_X0M3_PRIO_SHIFT)
#define MPRIO1_X0M2_PRIO_SHIFT             4U
#define MPRIO1_X0M2_PRIO_MASK              (0x3U << MPRIO1_X0M2_PRIO_SHIFT)
#define MPRIO1_X0M1_PRIO_SHIFT             2U
#define MPRIO1_X0M1_PRIO_MASK              (0x3U << MPRIO1_X0M1_PRIO_SHIFT)
#define MPRIO1_X0M0_PRIO_SHIFT             0U
#define MPRIO1_X0M0_PRIO_MASK              (0x3U << MPRIO1_X0M0_PRIO_SHIFT)

/**
 * @brief DRCG (0x0D0) dynamic register clock gate masks.
 */
#define DRCG_I2C_CLKGATE_BYPASS_BIT        8U

/**
 * @brief CPCSR (0x0D4) clock mux stable and divider busy status masks.
 */
#define CPCSR_V0_MUX_STABLE_BIT            31U
#define CPCSR_AHBM_MUX_STABLE_BIT          30U
#define CPCSR_AHB2_MUX_STABLE_BIT          29U
#define CPCSR_AHB1_MUX_STABLE_BIT          28U
#define CPCSR_CPU_MUX_STABLE_BIT           27U
#define CPCSR_SRC_MUX_STABLE_BIT           26U
#define CPCSR_V0DIV_BUSY_BIT               4U
#define CPCSR_HMDIV_BUSY_BIT               3U
#define CPCSR_H2DIV_BUSY_BIT               2U
#define CPCSR_H1DIV_BUSY_BIT               1U
#define CPCSR_CDIV_BUSY_BIT                0U

/**
 * @brief MARBCTR (0x0DC) memory arbiter regulator masks.
 */
#define MARBCTR_H0_ARB_REGULATOR_SHIFT     24U
#define MARBCTR_H0_ARB_REGULATOR_MASK      (0xFFU << MARBCTR_H0_ARB_REGULATOR_SHIFT)
#define MARBCTR_H1X0_ARB_REGULATOR_SHIFT   16U
#define MARBCTR_H1X0_ARB_REGULATOR_MASK    (0xFFU << MARBCTR_H1X0_ARB_REGULATOR_SHIFT)
#define MARBCTR_H1X1_ARB_REGULATOR_SHIFT   8U
#define MARBCTR_H1X1_ARB_REGULATOR_MASK    (0xFFU << MARBCTR_H1X1_ARB_REGULATOR_SHIFT)
#define MARBCTR_PSRAM_ARB_REGULATOR_SHIFT  0U
#define MARBCTR_PSRAM_ARB_REGULATOR_MASK   (0xFFU << MARBCTR_PSRAM_ARB_REGULATOR_SHIFT)

/**
 * @brief MACPHYC (0x0E8) MAC speed, software reset, and PTP PPS masks.
 * @note MAC_SPEED value 0 selects 1000 Mbps, value 2 selects 10 Mbps, and
 *       value 3 selects 100 Mbps. Reset/default value is 2.
 */
#define MACPHYC_MAC_SPEED_SHIFT            30U
#define MACPHYC_MAC_SPEED_MASK             (0x3U << MACPHYC_MAC_SPEED_SHIFT)
#define MACPHYC_SOFT_RST_BIT               3U
#define MACPHYC_MAC_PTP_PPS_BIT            0U

/**
 * @brief MAC speed encodings used by MACPHYC MAC_SPEED.
 * @note MAC_SPEED register reset/default value is 2, which selects 10 Mbps.
 */
typedef enum {
    CPM_MAC_SPEED_1000M = 0U,
    CPM_MAC_SPEED_10M = 2U,
    CPM_MAC_SPEED_100M = 3U,
} cpm_mac_speed_t;

/**
 * @brief MESTSEL (0x0EC) metastability sync, remap, and selection masks.
 */
#define MESTSEL_UART2_SR_BIT               31U
#define MESTSEL_UART3_SR_BIT               30U
#define MESTSEL_UART4_SR_BIT               29U
#define MESTSEL_UART5_SR_BIT               28U
#define MESTSEL_UART6_SR_BIT               27U
#define MESTSEL_UART7_SR_BIT               26U
#define MESTSEL_I2C1_SR_BIT                25U
#define MESTSEL_I2C2_SR_BIT                24U
#define MESTSEL_V0_REMAP_BIT               5U
#define MESTSEL_AHBM_REMAP_BIT             4U
#define MESTSEL_AHB1_REMAP_BIT             3U
#define MESTSEL_AHB0_REMAP_BIT             2U
#define MESTSEL_AHB1_PSRAM_MEST_SEL_BIT    1U
#define MESTSEL_AHB_MEST_SEL_BIT           0U

/**
 * @brief MESTSEL (0x0EC) metastability synchronizer cycle encodings.
 * @note Used by MESTSEL_AHB_MEST_SEL_BIT and
 *       MESTSEL_AHB1_PSRAM_MEST_SEL_BIT.
 */
typedef enum {
    CPM_MEST_SYNC_TWO_CYCLES = 0U,
    CPM_MEST_SYNC_THREE_CYCLES = 1U,
} cpm_mest_sync_cycles_t;

/**
 * @brief MEMCTRL_MA0 (0x0F0) RAM power-down masks for main peripheral RAMs.
 */
#define MEMCTRL_MA0_DSI_TX_RAM_PD_BIT      31U
#define MEMCTRL_MA0_UART7_RAM_PD_BIT       30U
#define MEMCTRL_MA0_UART6_RAM_PD_BIT       29U
#define MEMCTRL_MA0_UART5_RAM_PD_BIT       28U
#define MEMCTRL_MA0_UART4_RAM_PD_BIT       27U
#define MEMCTRL_MA0_UART3_RAM_PD_BIT       26U
#define MEMCTRL_MA0_UART2_RAM_PD_BIT       25U
#define MEMCTRL_MA0_SSI_SLV1_RAM_PD_BIT    24U
#define MEMCTRL_MA0_SSI1_RAM_PD_BIT        23U
#define MEMCTRL_MA0_NEMC_RAM_PD_BIT        21U
#define MEMCTRL_MA0_CAN1_RAM_PD_BIT        20U
#define MEMCTRL_MA0_CAN0_RAM_PD_BIT        19U
#define MEMCTRL_MA0_RSA_RAM_PD_BIT         18U
#define MEMCTRL_MA0_SFC_RAM_PD_BIT         17U
#define MEMCTRL_MA0_AES_RAM_PD_BIT         16U
#define MEMCTRL_MA0_USB_RAM_PD_BIT         15U
#define MEMCTRL_MA0_MAC_RAM_PD_BIT         14U
#define MEMCTRL_MA0_TPC_RAM_PD_BIT         13U
#define MEMCTRL_MA0_PDMA_RAM_PD_BIT        12U
#define MEMCTRL_MA0_AHB_BRI_RAM_PD_BIT     11U
#define MEMCTRL_MA0_CH6_A2X_RAM_PD_BIT     9U
#define MEMCTRL_MA0_CH5_A2X_RAM_PD_BIT     8U
#define MEMCTRL_MA0_PSRAM_RAM_PD_BIT       7U
#define MEMCTRL_MA0_ISP_RAM_PD_BIT         6U
#define MEMCTRL_MA0_DPU_RAM_PD_BIT         5U
#define MEMCTRL_MA0_I2D_RAM_PD_BIT         4U
#define MEMCTRL_MA0_IPU_RAM_PD_BIT         3U
#define MEMCTRL_MA0_MSC1_RAM_PD_BIT        2U
#define MEMCTRL_MA0_MSC0_RAM_PD_BIT        1U

/**
 * @brief MEMCTRL_MA1 (0x0F4) RAM power-down masks for SADC/JPEG/MScaler RAMs.
 */
#define MEMCTRL_MA1_SADC1_RAM_PD_BIT       20U
#define MEMCTRL_MA1_SADC0_RAM_PD_BIT       19U
#define MEMCTRL_MA1_JPEG_DEC_RAM_PD_BIT    12U
#define MEMCTRL_MA1_JPEG_ENC_RAM_PD_BIT    11U
#define MEMCTRL_MA1_MSCALER_RAM_PD_BIT     10U

/**
 * @brief ROSCC (0x000) LP/RT clock source, ROSC2, and LP clock switch masks.
 * @note ROSC2 FSEL selects the calibrated frequency code and TRIM holds the
 *       oscillator trim value. LPCLK_CHANGE_OK reports LP clock switch status.
 */
#define ROSCC_LPCLKSEL_BIT                 31U
#define ROSCC_RTCLKSEL_SHIFT               29U
#define ROSCC_RTCLKSEL_MASK                (0x1U << ROSCC_RTCLKSEL_SHIFT)
#define ROSCC_LPCLK_SEL_AUTO_EN_BIT        28U
#define ROSCC_LPCLK_CHANGE_OK_BIT          27U
#define ROSCC_ROSC2_FSEL_SHIFT             23U
#define ROSCC_ROSC2_FSEL_MASK              (0x7U << ROSCC_ROSC2_FSEL_SHIFT)
#define ROSCC_ROSC2_TRIM_SHIFT             17U
#define ROSCC_ROSC2_TRIM_MASK              (0x3FU << ROSCC_ROSC2_TRIM_SHIFT)
#define ROSCC_LPCLK_CHANGE_CNT_SHIFT       4U
#define ROSCC_LPCLK_CHANGE_CNT_MASK        (0x3FU << ROSCC_LPCLK_CHANGE_CNT_SHIFT)

/**
 * @brief AON LPCLK source encodings used by ROSCC LPCLKSEL.
 */
typedef enum {
    AON_LPCLK_SRC_CPM = 0U,
    AON_LPCLK_SRC_ROSC2 = 1U,
} aon_lpclk_source_t;

/**
 * @brief AON RTCLK source encodings used by ROSCC RTCLKSEL.
 */
typedef enum {
    AON_RTCLK_SRC_ROSC2_DIV512 = 0U,
    AON_RTCLK_SRC_EXCLK_DIV512 = 1U,
    AON_RTCLK_SRC_EXT_32K = AON_RTCLK_SRC_EXCLK_DIV512,
} aon_rtclk_source_t;

/**
 * @brief AON ROSC2 frequency-select encodings used by ROSCC ROSC2_FSEL.
 */
typedef enum {
    AON_ROSC2_FSEL_16M = 0U,
    AON_ROSC2_FSEL_24M = 1U,
    AON_ROSC2_FSEL_32M = 2U,
    AON_ROSC2_FSEL_48M = 3U,
} aon_rosc2_fsel_t;

/**
 * @brief MEMCL (0x004) AON bus, mux, remap, and RAM power-down masks.
 * @note AON_BUS_MODE, AON_MUX_DATA, and AHB_MCU_REMAP are normally left at
 *       their hardware default values unless a board-specific flow requires
 *       changing the AON bus sampling or MCU remap behavior.
 */
#define MEMCL_AON_BUS_MODE_BIT             31U
#define MEMCL_AON_MUX_DATA_BIT             30U
#define MEMCL_AHB_MCU_REMAP_BIT            29U
#define MEMCL_I2C_CLKGATE_BYPASS_BIT       28U
#define MEMCL_V0_RETENTION_BIT             18U
#define MEMCL_AIC_RAM_PD_BIT               14U
#define MEMCL_SSI_SLV0_RAM_PD_BIT          13U
#define MEMCL_SSI0_RAM_PD_BIT              12U
#define MEMCL_UART1_RAM_PD_BIT             11U
#define MEMCL_UART0_RAM_PD_BIT             10U
#define MEMCL_DMA_MCU_RAM_PD_BIT           1U

/**
 * @brief AON bus mode encodings used by MEMCL AON_BUS_MODE.
 * @note This field is normally kept at its hardware default value.
 */
typedef enum {
    AON_BUS_MODE_NORMAL = 0U,
    AON_BUS_MODE_ACCELERATED = 1U,
} aon_bus_mode_t;

/**
 * @brief AON mux data sampling encodings used by MEMCL AON_MUX_DATA.
 * @note This field is normally kept at its hardware default value.
 */
typedef enum {
    AON_MUX_DATA_TWO_SAMPLES = 0U,
    AON_MUX_DATA_THREE_SAMPLES = 1U,
} aon_mux_data_samples_t;

/**
 * @brief SLPCL (0x008) sleep request, wakeup, retention, and ROSC count masks.
 */
#define SLPCL_LIGHT_SLEEP_BIT              31U
#define SLPCL_LIGHT_SLEEP_MASK_BIT         30U
#define SLPCL_LIGHT_SLEEP_WKUP_BIT         29U
#define SLPCL_PG_EN_BIT                    27U
#define SLPCL_POWERDOWN_BIT                26U
#define SLPCL_REQ_MODE_BIT                 24U
#define SLPCL_HIBER_MEM_RET_BIT            23U
#define SLPCL_LPCLK_SWITCH_REG_MODE_BIT    22U
#define SLPCL_ROSC_CNT_MAX_SHIFT           4U
#define SLPCL_ROSC_CNT_MAX_MASK            (0xFFFU << SLPCL_ROSC_CNT_MAX_SHIFT)
#define SLPCL_HIBER_MASK_BIT               0U

/**
 * @brief RSTCL (0x00C) HP domain, AHB master, and peripheral reset masks.
 */
#define RSTCL_HPDO_RESET_BIT               31U
#define RSTCL_AHBM_STP_BIT                 27U
#define RSTCL_AHBM_ACK_BIT                 26U
#define RSTCL_UART1_RESET_BIT              3U
#define RSTCL_UART0_RESET_BIT              2U
#define RSTCL_I2C0_RESET_BIT               1U
#define RSTCL_OTG1_RESET_BIT               0U

/**
 * @brief AON clock gate helper masks.
 * @note AON clock gate registers use one stop bit per peripheral. Clearing a
 *       stop bit enables that peripheral clock; setting it stops the clock.
 */
#define AON_CLKGR_BIT_COUNT                32U
#define AON_CLKGR_STOP_MASK(bit)           ((uint32_t)(1UL << (bit)))

/**
 * @brief AON LPCLKGR stop-bit indexes.
 * @note Clearing the bit enables the clock; setting the bit stops it.
 */
typedef enum {
    AON_LPCLKGR_CPU_V0_BIT = 0U,
    AON_LPCLKGR_AHB_MCU_BIT = 1U,
    AON_LPCLKGR_APB_MCU_BIT = 2U,
    AON_LPCLKGR_DMA_BIT = 3U,
    AON_LPCLKGR_WDT_BIT = 4U,
    AON_LPCLKGR_UART0_BIT = 5U,
    AON_LPCLKGR_UART1_BIT = 6U,
    AON_LPCLKGR_SMB0_BIT = 7U,
    AON_LPCLKGR_SSI0_BIT = 8U,
    AON_LPCLKGR_SSI_SLV0_BIT = 9U,
    AON_LPCLKGR_AIC_BIT = 10U,
    AON_LPCLKGR_ROSC_HP_BIT = 11U,
} aon_lpclkgr_bit_t;

/**
 * @brief AON HPCLKGR0 stop-bit indexes.
 * @note Clearing the bit enables the clock; setting the bit stops it.
 */
typedef enum {
    AON_HPCLKGR0_NEMC_BIT = 0U,
    AON_HPCLKGR0_EFUSE_BIT = 1U,
    AON_HPCLKGR0_OTG_BIT = 2U,
    AON_HPCLKGR0_MSC0_BIT = 3U,
    AON_HPCLKGR0_MSC1_BIT = 4U,
    AON_HPCLKGR0_LP_EXCLK_BIT = 5U,
    AON_HPCLKGR0_SMB1_BIT = 7U,
    AON_HPCLKGR0_SMB2_BIT = 8U,
    AON_HPCLKGR0_SADC0_BIT = 10U,
    AON_HPCLKGR0_TCU_BIT = 12U,
    AON_HPCLKGR0_UART2_BIT = 13U,
    AON_HPCLKGR0_UART3_BIT = 14U,
    AON_HPCLKGR0_SC_HASH_BIT = 15U,
    AON_HPCLKGR0_UART4_BIT = 16U,
    AON_HPCLKGR0_UART5_BIT = 17U,
    AON_HPCLKGR0_PDMA_BIT = 18U,
    AON_HPCLKGR0_UART6_BIT = 19U,
    AON_HPCLKGR0_LCD_BIT = 20U,
    AON_HPCLKGR0_MIPI_CSI_BIT = 21U,
    AON_HPCLKGR0_UART7_BIT = 22U,
    AON_HPCLKGR0_RSA_BIT = 23U,
    AON_HPCLKGR0_SSI1_BIT = 24U,
    AON_HPCLKGR0_TNPU_BIT = 26U,
    AON_HPCLKGR0_MIPI_DSI_BIT = 27U,
    AON_HPCLKGR0_CAN0_BIT = 28U,
    AON_HPCLKGR0_DTRNG_BIT = 29U,
    AON_HPCLKGR0_CAN1_BIT = 30U,
    AON_HPCLKGR0_CIM_BIT = 31U,
} aon_hpclkgr0_bit_t;

/**
 * @brief AON HPCLKGR1 stop-bit indexes.
 * @note Clearing the bit enables the clock; setting the bit stops it.
 */
typedef enum {
    AON_HPCLKGR1_MAC_BIT = 0U,
    AON_HPCLKGR1_AES_BIT = 1U,
    AON_HPCLKGR1_JPEG_DEC_BIT = 2U,
    AON_HPCLKGR1_TPC_BIT = 3U,
    AON_HPCLKGR1_SADC1_BIT = 4U,
    AON_HPCLKGR1_AHB1_BIT = 6U,
    AON_HPCLKGR1_SSI_SLV1_BIT = 7U,
    AON_HPCLKGR1_I2D_BIT = 8U,
    AON_HPCLKGR1_PWM_BIT = 9U,
    AON_HPCLKGR1_APB0_BIT = 10U,
    AON_HPCLKGR1_PWMA_BIT = 11U,
    AON_HPCLKGR1_IPU_BIT = 12U,
    AON_HPCLKGR1_SFC_BIT = 14U,
    AON_HPCLKGR1_PSRAM_BIT = 15U,
    AON_HPCLKGR1_OST_BIT = 18U,
    AON_HPCLKGR1_JPEG_BIT = 19U,
    AON_HPCLKGR1_MSCALER_BIT = 20U,
} aon_hpclkgr1_bit_t;

/**
 * @brief RETENTION (0x01C) retention enable mask.
 */
#define RETENTION_EN_BIT                   0U

/**
 * @brief TRIMC (0x020) trim-count control masks.
 * @note TRIM_COUNT_EN is write-only in the hardware spec. Do not infer the
 *       current enable state by reading this bit back.
 */
#define TRIMC_TRIM_COUNT_CLR_BIT           4U
#define TRIMC_TRIM_COUNT_EN_BIT            0U

/**
 * @brief TRIMS (0x024) trim status and trim-count result masks.
 */
#define TRIMS_TRIM_FINISH_BIT              31U
#define TRIMS_TRIM_COUNT_NUM_SHIFT         0U
#define TRIMS_TRIM_COUNT_NUM_MASK          (0xFFFFFU << TRIMS_TRIM_COUNT_NUM_SHIFT)

/**
 * @brief AON I2STCDR (0x050) source field masks.
 */
#define AON_I2STCDR_SOURCE_SHIFT           30U
#define AON_I2STCDR_SOURCE_MASK            (0x3U << AON_I2STCDR_SOURCE_SHIFT)

/**
 * @brief AON I2S CDR (0x050/0x058) CE, M divider, and N divider masks.
 * @note I2SRCDR source selection is shared with I2STCDR and has no separate
 *       source field.
 */
#define AON_I2S_CDR_CE_BIT                 29U
#define AON_I2S_CDR_DIV_M_SHIFT            20U
#define AON_I2S_CDR_DIV_M_MASK             (0x1FFU << AON_I2S_CDR_DIV_M_SHIFT)
#define AON_I2S_CDR_DIV_N_SHIFT            0U
#define AON_I2S_CDR_DIV_N_MASK             (0xFFFFFU << AON_I2S_CDR_DIV_N_SHIFT)

/**
 * @brief AON I2S source encodings used by the AON I2STCDR source field.
 */
typedef enum {
    AON_I2S_SOURCE_CPM = 0U,
    AON_I2S_SOURCE_AON = 1U,
} aon_i2s_clock_source_t;

/**
 * @brief AON I2S CDR1 (0x054/0x05C) N/D mode and D divider masks.
 * @note The spec recommends using D = N / 2 for the common I2S D-path case.
 */
#define AON_I2S_CDR1_NEN_BIT               31U
#define AON_I2S_CDR1_DEN_BIT               30U
#define AON_I2S_CDR1_DIV_D_SHIFT           0U
#define AON_I2S_CDR1_DIV_D_MASK            (0xFFFFFU << AON_I2S_CDR1_DIV_D_SHIFT)

/**
 * @brief Expected G32S10 AON chip ID value.
 */
#define AON_CHIP_ID_VALUE                  0xA3200101U

#endif /* G32S10_CPM_REGS_H */
