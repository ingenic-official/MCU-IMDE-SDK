/**
 * @file usb_phy_regs.h
 * @brief Register definitions for the G32S10 USB2.0 PHY.
 */
#ifndef G32S10_USB_PHY_REGS_H
#define G32S10_USB_PHY_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 USB2.0 PHY register layout.
 */
struct usb_phy_regs {
    uint32_t reserved_0[12];                 /**< 0x000-0x02C Reserved. */
    __IO uint32_t tx_pre_emphasis;           /**< 0x030 TX pre-emphasis control. */
    uint32_t reserved_1[3];                  /**< 0x034-0x03C Reserved. */
    __IO uint32_t tx_hs_pre_emphasis;        /**< 0x040 TX HS pre-emphasis control. */
    __IO uint32_t rx_clock_phase;            /**< 0x044 RX clock phase control. */
    __IO uint32_t tx_clock_phase;            /**< 0x048 TX clock phase control. */
    uint32_t reserved_2[5];                  /**< 0x04C-0x05C Reserved. */
    __IO uint32_t disconnect_trigger;        /**< 0x060 Host disconnect trigger control. */
    __IO uint32_t rx_squelch_trigger;        /**< 0x064 RX squelch trigger control. */
    __IO uint32_t disconnect_trigger_ext;    /**< 0x068 Host disconnect trigger control. */
    uint32_t reserved_3[1];                  /**< 0x06C Reserved. */
    __IO uint32_t phy_detect;                /**< 0x070 PHY detect control. */
    uint32_t reserved_4[1];                  /**< 0x074 Reserved. */
    __IO uint32_t otg_session;               /**< 0x078 OTG session/IO high-Z control. */
    uint32_t reserved_5[9];                  /**< 0x07C-0x09C Reserved. */
    __IO uint32_t bg_control;                /**< 0x0A0 Bandgap control. */
    uint32_t reserved_6[7];                  /**< 0x0A4-0x0BC Reserved. */
    __IO uint32_t host_disconnect;           /**< 0x0C0 Host disconnect control. */
    uint32_t reserved_10[15];                /**< 0x0C4-0x0FC Reserved. */
    __IO uint32_t pll_control0;              /**< 0x100 PLL control 0. */
    __IO uint32_t pll_control1;              /**< 0x104 PLL control 1. */
    __IO uint32_t vbus_control;              /**< 0x108 VBUS control. */
    __IO uint32_t session_valid_control;     /**< 0x10C A/B session valid control. */
    __IO uint32_t vbus_valid_control;        /**< 0x110 VBUS/session end control. */
    __IO uint32_t clock_enable;              /**< 0x114 PHY clock enable. */
    uint32_t reserved_7[1];                  /**< 0x118 Reserved. */
    __IO uint32_t hs_odt_fsls_strength;      /**< 0x11C HS ODT and FS/LS strength. */
    __IO uint32_t squelch_slew_tuning;       /**< 0x120 Squelch and slew tuning. */
    __IO uint32_t hs_eye_height;             /**< 0x124 HS eye height tuning. */
    uint32_t reserved_8[38];                 /**< 0x128-0x1BC Reserved. */
    __IO uint32_t dpdm_pulldown_control;     /**< 0x1C0 DP/DM pulldown control. */
    __IO uint32_t pll_wave_filter;           /**< 0x1C4 PLL wave filter control. */
    uint32_t reserved_9[1];                  /**< 0x1C8 Reserved. */
    __IO uint32_t sof_disconnect_control;    /**< 0x1CC SOF disconnect control. */
};

/** @brief USB PHY register block type. */
typedef volatile struct usb_phy_regs usb_phy_regs_t;

/** @brief USB PHY register block instance. */
#define USB_PHY ((usb_phy_regs_t *)(uintptr_t)USB_PHY_IOBASE)

#define USB_PHY_REG_OFFSET(member) \
    ((uint32_t)(uintptr_t)&(((usb_phy_regs_t *)0)->member))

/**
 * @brief Build a 32-bit contiguous field mask.
 * @param width Field width in bits. Valid range is 1..31.
 * @param shift Field least-significant bit position.
 * @note Keep (width + shift) <= 32. Passing width >= 32 would make the
 *       left-shift expression undefined by the C standard.
 */
#define USB_PHY_FIELD_MASK(width, shift) \
    (((uint32_t)((1UL << (width)) - 1UL)) << (shift))

/**
 * @brief TX_PRE_EMPHASIS (0x030) TX pre-emphasis enable mask and values.
 * @note The field value selects which packet types use TX pre-emphasis.
 * @note [7:3] is reserved with a documented default of 5'b01000. Preserve
 *       reserved bit 3 when changing only the pre-emphasis selection.
 */
#define USB_PHY_TX_PRE_EMPHASIS_SHIFT                    0U
#define USB_PHY_TX_PRE_EMPHASIS_MASK                     USB_PHY_FIELD_MASK(3U, 0U)
#define USB_PHY_TX_PRE_EMPHASIS_RESERVED_BIT             3U
#define USB_PHY_TX_PRE_EMPHASIS_RESERVED_DEFAULT_BIT     ((uint32_t)1U << 3)
#define USB_PHY_TX_PRE_EMPHASIS_DEFAULT                  0x1U
#define USB_PHY_TX_PRE_EMPHASIS_SOF_EOP                  0x1U
#define USB_PHY_TX_PRE_EMPHASIS_CHIRP                    0x2U
#define USB_PHY_TX_PRE_EMPHASIS_NON_CHIRP                0x4U
#define USB_PHY_TX_PRE_EMPHASIS_ALWAYS                   0x7U
#define USB_PHY_TX_PRE_EMPHASIS_EYE_TUNING_VALUE         0xFU

/**
 * @brief TX_HS_PRE_EMPHASIS (0x040) HS pre-emphasis strength masks.
 */
#define USB_PHY_TX_HS_PRE_EMPHASIS_RESERVED_LOW_VALUE      0x1U
#define USB_PHY_TX_HS_PRE_EMPHASIS_RESERVED_LOW_MASK       USB_PHY_FIELD_MASK(3U, 0U)
#define USB_PHY_TX_HS_PRE_EMPHASIS_STRENGTH_SHIFT        3U
#define USB_PHY_TX_HS_PRE_EMPHASIS_STRENGTH_MASK         USB_PHY_FIELD_MASK(3U, 3U)
#define USB_PHY_TX_HS_PRE_EMPHASIS_STRENGTH_DEFAULT      0x1U
#define USB_PHY_TX_HS_PRE_EMPHASIS_STRENGTH_6            0x6U
#define USB_PHY_TX_HS_PRE_EMPHASIS_STRENGTH_WEAKEST      0x0U
#define USB_PHY_TX_HS_PRE_EMPHASIS_STRENGTH_STRONGEST    0x7U
#define USB_PHY_TX_HS_PRE_EMPHASIS_HALF_BIT_ENABLE_BIT   6U
#define USB_PHY_TX_HS_PRE_EMPHASIS_HALF_BIT_ENABLE       ((uint32_t)1U << 6)
#define USB_PHY_TX_HS_PRE_EMPHASIS_RESERVED_HIGH_BIT     7U
#define USB_PHY_TX_HS_PRE_EMPHASIS_EYE_TUNING_VALUE       0x79U

/**
 * @brief RX_CLOCK_PHASE (0x044) RX clock phase tuning masks.
 */
#define USB_PHY_RX_CLOCK_PHASE_SHIFT                     5U
#define USB_PHY_RX_CLOCK_PHASE_MASK                      USB_PHY_FIELD_MASK(3U, 5U)
#define USB_PHY_RX_CLOCK_PHASE_DEFAULT                   0x0U
#define USB_PHY_RX_CLOCK_PHASE_EARLIEST                  0x0U
#define USB_PHY_RX_CLOCK_PHASE_LATEST                    0x7U

/**
 * @brief TX_CLOCK_PHASE (0x048) TX clock phase tuning masks.
 */
#define USB_PHY_TX_CLOCK_PHASE_SHIFT                     0U
#define USB_PHY_TX_CLOCK_PHASE_MASK                      USB_PHY_FIELD_MASK(3U, 0U)
#define USB_PHY_TX_CLOCK_PHASE_DEFAULT                   0x6U
#define USB_PHY_TX_CLOCK_PHASE_EARLIEST                  0x0U
#define USB_PHY_TX_CLOCK_PHASE_LATEST                    0x7U

/**
 * @brief DISCONNECT_TRIGGER (0x060/0x064/0x068) host disconnect threshold masks.
 * @note The full 4-bit threshold selection is a composite field:
 *       {0x060[1:0], 0x068[0], 0x064[7]}. The primary mask covers the local
 *       low bits in register 0x060; use the individual BIT macros for the
 *       extended bits.
 */
#define USB_PHY_DISCONNECT_TRIGGER_60_SHIFT              0U
#define USB_PHY_DISCONNECT_TRIGGER_60_MASK               USB_PHY_FIELD_MASK(2U, 0U)
#define USB_PHY_DISCONNECT_TRIGGER_64_BIT                7U
#define USB_PHY_DISCONNECT_TRIGGER_68_BIT                0U
#define USB_PHY_DISCONNECT_TRIGGER_SHIFT                 USB_PHY_DISCONNECT_TRIGGER_60_SHIFT
#define USB_PHY_DISCONNECT_TRIGGER_MASK                  USB_PHY_DISCONNECT_TRIGGER_60_MASK
#define USB_PHY_DISCONNECT_TRIGGER_DEFAULT               0x5U
#define USB_PHY_DISCONNECT_TRIGGER_625MV                 0x0U
#define USB_PHY_DISCONNECT_TRIGGER_675MV                 0x1U
#define USB_PHY_DISCONNECT_TRIGGER_612_5MV               0x2U
#define USB_PHY_DISCONNECT_TRIGGER_575MV_LOW             0x3U
#define USB_PHY_DISCONNECT_TRIGGER_550MV_LOW             0x4U
#define USB_PHY_DISCONNECT_TRIGGER_600MV_DEFAULT         0x5U
#define USB_PHY_DISCONNECT_TRIGGER_537_5MV               0x6U
#define USB_PHY_DISCONNECT_TRIGGER_500MV                 0x7U
#define USB_PHY_DISCONNECT_TRIGGER_600MV_HIGH            0x8U
#define USB_PHY_DISCONNECT_TRIGGER_650MV                 0x9U
#define USB_PHY_DISCONNECT_TRIGGER_587_5MV               0xAU
#define USB_PHY_DISCONNECT_TRIGGER_550MV_HIGH            0xBU
#define USB_PHY_DISCONNECT_TRIGGER_575MV_HIGH            0xCU
#define USB_PHY_DISCONNECT_TRIGGER_625MV_HIGH            0xDU
#define USB_PHY_DISCONNECT_TRIGGER_562_5MV               0xEU
#define USB_PHY_DISCONNECT_TRIGGER_525MV                 0xFU

/**
 * @brief RX_SQUELCH_TRIGGER (0x064) RX squelch threshold masks and values.
 */
#define USB_PHY_RX_SQUELCH_TRIGGER_SHIFT                 3U
#define USB_PHY_RX_SQUELCH_TRIGGER_MASK                  USB_PHY_FIELD_MASK(4U, 3U)
#define USB_PHY_RX_SQUELCH_TRIGGER_DEFAULT               0xCU
#define USB_PHY_RX_SQUELCH_TRIGGER_112_5MV               0x0U
#define USB_PHY_RX_SQUELCH_TRIGGER_150MV_LOW             0x1U
#define USB_PHY_RX_SQUELCH_TRIGGER_87_5MV                0x2U
#define USB_PHY_RX_SQUELCH_TRIGGER_162_5MV_LOW           0x3U
#define USB_PHY_RX_SQUELCH_TRIGGER_100MV_LOW             0x4U
#define USB_PHY_RX_SQUELCH_TRIGGER_137_5MV               0x5U
#define USB_PHY_RX_SQUELCH_TRIGGER_75MV                  0x6U
#define USB_PHY_RX_SQUELCH_TRIGGER_150MV_MID             0x7U
#define USB_PHY_RX_SQUELCH_TRIGGER_125MV                 0x8U
#define USB_PHY_RX_SQUELCH_TRIGGER_162_5MV_HIGH          0x9U
#define USB_PHY_RX_SQUELCH_TRIGGER_100MV_HIGH            0xAU
#define USB_PHY_RX_SQUELCH_TRIGGER_175MV                 0xBU
#define USB_PHY_RX_SQUELCH_TRIGGER_150MV                 0xCU
#define USB_PHY_RX_SQUELCH_TRIGGER_187_5MV               0xDU
#define USB_PHY_RX_SQUELCH_TRIGGER_125MV_HIGH            0xEU
#define USB_PHY_RX_SQUELCH_TRIGGER_200MV                 0xFU

/**
 * @brief PHY_DETECT (0x070) legacy detect configuration masks.
 */
#define USB_PHY_PHY_DETECT_LEGACY_CONFIG_BIT             3U

/**
 * @brief OTG_SESSION (0x078) OTG session and IO high-impedance masks.
 */
#define USB_PHY_OTG_SESSION_IO_HIGH_Z_BIT                5U

/**
 * @brief BG_CONTROL (0x0A0) bandgap output reference masks.
 */
#define USB_PHY_BG_OUTPUT_REFERENCE_SHIFT                2U
#define USB_PHY_BG_OUTPUT_REFERENCE_MASK                 USB_PHY_FIELD_MASK(2U, 2U)
#define USB_PHY_BG_OUTPUT_REFERENCE_DEFAULT              0x0U
#define USB_PHY_BG_CONTROL_DEFAULT                       0xF0U

/**
 * @brief HOST_DISCONNECT (0x0C0) Host disconnect control.
 * @note BYPASS and DEFAULT are whole-register programming values.
 */
#define USB_HOST_DISCONNECT_OFFSET                    0x0C0U
#define USB_HOST_DISCONNECT_WIDTH                     3U
#define USB_HOST_DISCONNECT_SHIFT                     1U
#define USB_HOST_DISCONNECT_MASK                      USB_PHY_FIELD_MASK(USB_HOST_DISCONNECT_WIDTH, USB_HOST_DISCONNECT_SHIFT)
#define USB_HOST_DISCONNECT_BYPASS                    0x0BU
#define USB_HOST_DISCONNECT_DEFAULT                   0x07U

/**
 * @brief PLL_CONTROL0 (0x100) PLL feedback and receiver-driver masks.
 */
#define USB_PHY_PLL_FEEDBACK_DIVIDER_OPTION_BIT          5U
#define USB_PHY_PLL_LEGACY_RECEIVER_DRIVER_BIT           6U
#define USB_PHY_PLL_CONTROL0_DEFAULT                     0x40U

/**
 * @brief PLL_CONTROL1 (0x104) PLL bandwidth and BC-detect control values.
 * @note The BC-detect values are whole-register programming values used for
 *       idle, data-contact, primary, and secondary charger-detection stages.
 */
#define USB_PHY_PLL_BANDWIDTH_OPTION_BIT                 0U
#define USB_PHY_PLL_BANDWIDTH_OPTION_DEFAULT             0U
#define USB_PHY_PLL_BANDWIDTH_OPTION_INCREASE            1U
#define USB_PHY_PLL_CONTROL1_DEFAULT                     0x00U

#define USB_PHY_BC_DETECT_CONTROL_IDLE                   0x00U
#define USB_PHY_BC_DETECT_CONTROL_DATA_CONTACT           0x60U
#define USB_PHY_BC_DETECT_CONTROL_PRIMARY                0x90U
#define USB_PHY_BC_DETECT_CONTROL_SECONDARY              0x0CU

/**
 * @brief VBUS_CONTROL (0x108) VBUS detect and chirp-squelch control masks.
 */
#define USB_PHY_VBUS_CONTROL_FORCE_VALID_BIT             2U
#define USB_PHY_VBUS_CONTROL_DETECT_POWERDOWN_BIT        3U
#define USB_PHY_VBUS_CONTROL_BYPASS_CHIRP_SQUELCH_BIT    4U
#define USB_PHY_VBUS_CONTROL_DEFAULT                     0x00U

/**
 * @brief SESSION_VALID_CONTROL (0x10C) A/B session-valid tuning and status masks.
 */
#define USB_PHY_A_SESSION_VALID_TUNING_SHIFT             0U
#define USB_PHY_A_SESSION_VALID_TUNING_MASK              USB_PHY_FIELD_MASK(3U, 0U)
#define USB_PHY_A_SESSION_VALID_TUNING_DEFAULT           0x0U
#define USB_PHY_B_SESSION_VALID_TUNING_SHIFT             3U
#define USB_PHY_B_SESSION_VALID_TUNING_MASK              USB_PHY_FIELD_MASK(3U, 3U)
#define USB_PHY_B_SESSION_VALID_TUNING_DEFAULT           0x0U
#define USB_PHY_FORCE_A_SESSION_VALID_BIT                6U
#define USB_PHY_FORCE_B_SESSION_VALID_BIT                7U
#define USB_PHY_BC_DETECT_PRIMARY_STATUS_BIT             1U
#define USB_PHY_BC_DETECT_SECONDARY_STATUS_BIT           0U
#define USB_PHY_SESSION_VALID_CONTROL_DEFAULT            0x00U

/**
 * @brief VBUS_VALID_CONTROL (0x110) session-end, VBUS-valid, and BC status masks.
 */
#define USB_PHY_SESSION_END_TUNING_SHIFT                 0U
#define USB_PHY_SESSION_END_TUNING_MASK                  USB_PHY_FIELD_MASK(3U, 0U)
#define USB_PHY_SESSION_END_TUNING_DEFAULT               0x0U
#define USB_PHY_VBUS_VALID_TUNING_SHIFT                  3U
#define USB_PHY_VBUS_VALID_TUNING_MASK                   USB_PHY_FIELD_MASK(3U, 3U)
#define USB_PHY_VBUS_VALID_TUNING_DEFAULT                0x0U
#define USB_PHY_FORCE_SESSION_END_BIT                    6U
#define USB_PHY_BC_DETECT_DATA_CONTACT_STATUS_BIT        5U
#define USB_PHY_VBUS_VALID_CONTROL_DEFAULT               0x00U

/**
 * @brief CLOCK_ENABLE (0x114) PHY clock enable masks.
 */
#define USB_PHY_CLOCK_ENABLE_BIT                         0U
#define USB_PHY_CLOCK_ENABLE_DEFAULT                     0U

/**
 * @brief HS_ODT_FSLS_STRENGTH (0x11C) HS ODT, FS/LS drive, and bias masks.
 */
#define USB_PHY_HS_ODT_FSLS_STRENGTH_SHIFT               0U
#define USB_PHY_HS_ODT_FSLS_STRENGTH_MASK                USB_PHY_FIELD_MASK(5U, 0U)
#define USB_PHY_HS_ODT_FSLS_STRENGTH_LOW4_SHIFT          0U
#define USB_PHY_HS_ODT_FSLS_STRENGTH_LOW4_MASK           USB_PHY_FIELD_MASK(4U, 0U)
#define USB_PHY_HS_ODT_FSLS_STRENGTH_LOW4_TUNING         0xEU
#define USB_PHY_HS_ODT_FSLS_STRENGTH_DEFAULT             0x15U
#define USB_PHY_HS_ODT_FSLS_STRENGTH_FASTEST             0x1FU
#define USB_PHY_HS_ODT_FSLS_STRENGTH_SLOWEST             0x10U
#define USB_PHY_DISCONNECT_DETECTOR_BIAS_SHIFT           5U
#define USB_PHY_DISCONNECT_DETECTOR_BIAS_MASK            USB_PHY_FIELD_MASK(2U, 5U)
#define USB_PHY_DISCONNECT_DETECTOR_BIAS_DEFAULT         0x1U
#define USB_PHY_HS_RECEIVER_BIAS_BIT                     7U
#define USB_PHY_HS_RECEIVER_BIAS_DEFAULT                 1U
#define USB_PHY_HS_ODT_FSLS_STRENGTH_REG_DEFAULT         0xB5U

/**
 * @brief SQUELCH_SLEW_TUNING (0x120) squelch bias and HS slew-rate masks.
 */
#define USB_PHY_SQUELCH_DETECTOR_BIAS_SHIFT              1U
#define USB_PHY_SQUELCH_DETECTOR_BIAS_MASK               USB_PHY_FIELD_MASK(2U, 1U)
#define USB_PHY_SQUELCH_DETECTOR_BIAS_DEFAULT            0x1U
#define USB_PHY_HS_DRIVER_SLEW_RATE_SHIFT                3U
#define USB_PHY_HS_DRIVER_SLEW_RATE_MASK                 USB_PHY_FIELD_MASK(3U, 3U)
#define USB_PHY_HS_DRIVER_SLEW_RATE_DEFAULT              0x2U
#define USB_PHY_SQUELCH_SLEW_TUNING_DEFAULT              0x52U

/**
 * @brief HS_EYE_HEIGHT (0x124) HS driver eye-height tuning masks and values.
 */
#define USB_PHY_HS_EYE_HEIGHT_SHIFT                      2U
#define USB_PHY_HS_EYE_HEIGHT_MASK                       USB_PHY_FIELD_MASK(3U, 2U)
#define USB_PHY_HS_EYE_HEIGHT_DEFAULT                    0x0U
#define USB_PHY_HS_EYE_HEIGHT_400MV                      0x0U
#define USB_PHY_HS_EYE_HEIGHT_475MV                      0x1U
#define USB_PHY_HS_EYE_HEIGHT_350MV                      0x2U
#define USB_PHY_HS_EYE_HEIGHT_500MV                      0x3U
#define USB_PHY_HS_EYE_HEIGHT_412_5MV                    0x4U
#define USB_PHY_HS_EYE_HEIGHT_425MV                      0x5U
#define USB_PHY_HS_EYE_HEIGHT_437_5MV                    0x6U
#define USB_PHY_HS_EYE_HEIGHT_450MV                      0x7U

/**
 * @brief DPDM_PULLDOWN_CONTROL (0x1C0) DP/DM pulldown control masks.
 */
#define USB_PHY_DPDM_PULLDOWN_DISABLE_BIT                7U
#define USB_PHY_DPDM_PULLDOWN_CONTROL_DEFAULT            0xDBU

/**
 * @brief PLL_WAVE_FILTER (0x1C4) PLL wave-filter tuning masks.
 */
#define USB_PHY_PLL_WAVE_FILTER_SHIFT                    0U
#define USB_PHY_PLL_WAVE_FILTER_MASK                     USB_PHY_FIELD_MASK(6U, 0U)
#define USB_PHY_PLL_WAVE_FILTER_DEFAULT                  0x0CU

/**
 * @brief SOF_DISCONNECT_CONTROL (0x1CC) SOF disconnect counter masks.
 */
#define USB_PHY_SOF_DISCONNECT_COUNT_SHIFT               0U
#define USB_PHY_SOF_DISCONNECT_COUNT_MASK                USB_PHY_FIELD_MASK(7U, 0U)
#define USB_PHY_SOF_DISCONNECT_COUNT_DEFAULT             0x08U
#define USB_PHY_SOF_DISCONNECT_CONTINUOUS_DISABLE_BIT    7U
#define USB_PHY_SOF_DISCONNECT_CONTROL_DEFAULT           0x88U

#ifdef __cplusplus
}
#endif

#endif /* G32S10_USB_PHY_REGS_H */
