/**
 * @file ll_usb_phy.h
 * @brief Inline low-level helpers for the G32S10 USB2.0 PHY registers.
 */
#ifndef LL_USB_PHY_H
#define LL_USB_PHY_H

#include "im_mmio.h"
#include "im_types.h"
#include "usb_phy_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

static inline uint32_t ll_usb_phy_get_rx_squelch_trigger(const usb_phy_regs_t *usb_phyx)
{
    return im_mmio_field_read_32((uintptr_t)&usb_phyx->rx_squelch_trigger,
                                 USB_PHY_RX_SQUELCH_TRIGGER_MASK,
                                 USB_PHY_RX_SQUELCH_TRIGGER_SHIFT);
}

static inline void ll_usb_phy_set_rx_squelch_trigger(usb_phy_regs_t *usb_phyx,
                                                     uint32_t trigger)
{
    im_mmio_field_write_32((uintptr_t)&usb_phyx->rx_squelch_trigger,
                           USB_PHY_RX_SQUELCH_TRIGGER_MASK,
                           USB_PHY_RX_SQUELCH_TRIGGER_SHIFT,
                           trigger);
}

static inline void ll_usb_phy_set_tx_pre_emphasis(usb_phy_regs_t *usb_phyx,
                                                  uint32_t selection)
{
    uint32_t value = im_mmio_read_32((uintptr_t)&usb_phyx->tx_pre_emphasis);

    value &= ~USB_PHY_TX_PRE_EMPHASIS_MASK;
    value |= selection & USB_PHY_TX_PRE_EMPHASIS_MASK;
    value |= USB_PHY_TX_PRE_EMPHASIS_RESERVED_DEFAULT_BIT;
    im_mmio_write_32((uintptr_t)&usb_phyx->tx_pre_emphasis, value);
}

static inline void ll_usb_phy_set_tx_hs_pre_emphasis(usb_phy_regs_t *usb_phyx,
                                                     uint32_t value)
{
    im_mmio_write_32((uintptr_t)&usb_phyx->tx_hs_pre_emphasis, value);
}

static inline void ll_usb_phy_set_tx_hs_pre_emphasis_strength(
    usb_phy_regs_t *usb_phyx, uint32_t strength)
{
    im_mmio_field_write_32((uintptr_t)&usb_phyx->tx_hs_pre_emphasis,
                           USB_PHY_TX_HS_PRE_EMPHASIS_STRENGTH_MASK,
                           USB_PHY_TX_HS_PRE_EMPHASIS_STRENGTH_SHIFT,
                           strength);
}

/**
 * @brief Enable SOF-based filtering of host disconnect indications.
 * @param usb_phyx USB PHY register block.
 * @note Clear SOF_DISCONNECT_CONTROL (0x1CC) bit 7 to enable continuous
 *       disconnect detection. Preserve the configured SOF count in bits [6:0].
 */
static inline void ll_usb_phy_enable_host_disconnect_debounce(usb_phy_regs_t *usb_phyx)
{
    im_mmio_clear_bit_32((uintptr_t)&usb_phyx->sof_disconnect_control,
                        USB_PHY_SOF_DISCONNECT_CONTINUOUS_DISABLE_BIT);
}

/**
 * @brief Bypass host disconnect detection for PHY debugging.
 * @param usb_phyx USB PHY register block.
 * @note Write the complete HOST_DISCONNECT (0x0C0) register with 0x0B,
 *       selecting bypass encoding 5 in bits [3:1]. The normal programming
 *       value is USB_HOST_DISCONNECT_DEFAULT (0x07).
 */
static inline void ll_usb_phy_set_host_disconnect_bypass(usb_phy_regs_t *usb_phyx)
{
    im_mmio_write_32((uintptr_t)&usb_phyx->host_disconnect,
                     USB_HOST_DISCONNECT_BYPASS);
}

/**
 * @brief Set the host disconnect voltage threshold.
 * @param usb_phyx USB PHY register block.
 * @param trigger USB_PHY_DISCONNECT_TRIGGER_* encoding.
 * @note The four-bit encoding spans {0x060[1:0], 0x068[0], 0x064[7]}.
 *       Preserve other fields, including the RX squelch threshold at 0x064.
 */
static inline void ll_usb_phy_set_host_disconnect_trigger(usb_phy_regs_t *usb_phyx,
                                                        uint32_t trigger)
{
    im_mmio_field_write_32((uintptr_t)&usb_phyx->disconnect_trigger,
                          USB_PHY_DISCONNECT_TRIGGER_60_MASK,
                          USB_PHY_DISCONNECT_TRIGGER_60_SHIFT,
                          trigger >> 2U);
    im_mmio_field_write_32((uintptr_t)&usb_phyx->disconnect_trigger_ext,
                          1U << USB_PHY_DISCONNECT_TRIGGER_68_BIT,
                          USB_PHY_DISCONNECT_TRIGGER_68_BIT,
                          trigger >> 1U);
    im_mmio_field_write_32((uintptr_t)&usb_phyx->rx_squelch_trigger,
                          1U << USB_PHY_DISCONNECT_TRIGGER_64_BIT,
                          USB_PHY_DISCONNECT_TRIGGER_64_BIT,
                          trigger);
}

static inline void ll_usb_phy_enable_io_high_z(usb_phy_regs_t *usb_phyx)
{
    im_mmio_set_bit_32((uintptr_t)&usb_phyx->otg_session, USB_PHY_OTG_SESSION_IO_HIGH_Z_BIT);
}

static inline void ll_usb_phy_disable_io_high_z(usb_phy_regs_t *usb_phyx)
{
    im_mmio_clear_bit_32((uintptr_t)&usb_phyx->otg_session, USB_PHY_OTG_SESSION_IO_HIGH_Z_BIT);
}

static inline void ll_usb_phy_set_hs_eye_height(usb_phy_regs_t *usb_phyx,
                                                uint32_t eye_height)
{
    im_mmio_field_write_32((uintptr_t)&usb_phyx->hs_eye_height,
                           USB_PHY_HS_EYE_HEIGHT_MASK,
                           USB_PHY_HS_EYE_HEIGHT_SHIFT,
                           eye_height);
}

static inline void ll_usb_phy_set_hs_odt_fsls_strength_low4(
    usb_phy_regs_t *usb_phyx, uint32_t strength)
{
    im_mmio_field_write_32((uintptr_t)&usb_phyx->hs_odt_fsls_strength,
                           USB_PHY_HS_ODT_FSLS_STRENGTH_LOW4_MASK,
                           USB_PHY_HS_ODT_FSLS_STRENGTH_LOW4_SHIFT,
                           strength);
}

static inline void ll_usb_phy_clear_legacy_detect_config(usb_phy_regs_t *usb_phyx)
{
    im_mmio_clear_bit_32((uintptr_t)&usb_phyx->phy_detect, USB_PHY_PHY_DETECT_LEGACY_CONFIG_BIT);
}

static inline void ll_usb_phy_force_vbus_valid(usb_phy_regs_t *usb_phyx)
{
    im_mmio_set_bit_32((uintptr_t)&usb_phyx->vbus_control,
                       USB_PHY_VBUS_CONTROL_FORCE_VALID_BIT);
}

static inline void ll_usb_phy_force_a_b_session_valid(usb_phy_regs_t *usb_phyx)
{
    uint32_t value = im_mmio_read_32(
        (uintptr_t)&usb_phyx->session_valid_control);

    value |= (1U << USB_PHY_FORCE_A_SESSION_VALID_BIT) |
             (1U << USB_PHY_FORCE_B_SESSION_VALID_BIT);
    im_mmio_write_32((uintptr_t)&usb_phyx->session_valid_control, value);
}

static inline void ll_usb_phy_enable_vbus_detect_power_down(usb_phy_regs_t *usb_phyx)
{
    im_mmio_set_bit_32((uintptr_t)&usb_phyx->vbus_control, USB_PHY_VBUS_CONTROL_DETECT_POWERDOWN_BIT);
}

static inline void ll_usb_phy_disable_vbus_detect_power_down(usb_phy_regs_t *usb_phyx)
{
    im_mmio_clear_bit_32((uintptr_t)&usb_phyx->vbus_control, USB_PHY_VBUS_CONTROL_DETECT_POWERDOWN_BIT);
}

static inline void ll_usb_phy_enable_legacy_receiver_driver(usb_phy_regs_t *usb_phyx)
{
    im_mmio_set_bit_32((uintptr_t)&usb_phyx->pll_control0, USB_PHY_PLL_LEGACY_RECEIVER_DRIVER_BIT);
}

static inline void ll_usb_phy_disable_legacy_receiver_driver(usb_phy_regs_t *usb_phyx)
{
    im_mmio_clear_bit_32((uintptr_t)&usb_phyx->pll_control0, USB_PHY_PLL_LEGACY_RECEIVER_DRIVER_BIT);
}

static inline void ll_usb_phy_write_bc_detect_control(usb_phy_regs_t *usb_phyx,
                                                     uint32_t value)
{
    im_mmio_write_32((uintptr_t)&usb_phyx->pll_control1, value);
}

static inline bool ll_usb_phy_bc_data_contact_detected(const usb_phy_regs_t *usb_phyx)
{
    return im_mmio_read_bit_32((uintptr_t)&usb_phyx->vbus_valid_control,
                               USB_PHY_BC_DETECT_DATA_CONTACT_STATUS_BIT) != 0U;
}

static inline bool ll_usb_phy_bc_primary_detected(const usb_phy_regs_t *usb_phyx)
{
    return im_mmio_read_bit_32((uintptr_t)&usb_phyx->session_valid_control,
                               USB_PHY_BC_DETECT_PRIMARY_STATUS_BIT) != 0U;
}

static inline bool ll_usb_phy_bc_secondary_detected(const usb_phy_regs_t *usb_phyx)
{
    return im_mmio_read_bit_32((uintptr_t)&usb_phyx->session_valid_control,
                               USB_PHY_BC_DETECT_SECONDARY_STATUS_BIT) != 0U;
}

static inline void ll_usb_phy_disable_dpdm_pulldown(usb_phy_regs_t *usb_phyx)
{
    im_mmio_set_bit_32((uintptr_t)&usb_phyx->dpdm_pulldown_control,
                       USB_PHY_DPDM_PULLDOWN_DISABLE_BIT);
}

static inline void ll_usb_phy_enable_dpdm_pulldown(usb_phy_regs_t *usb_phyx)
{
    im_mmio_clear_bit_32((uintptr_t)&usb_phyx->dpdm_pulldown_control,
                         USB_PHY_DPDM_PULLDOWN_DISABLE_BIT);
}

#ifdef __cplusplus
}
#endif

#endif /* LL_USB_PHY_H */
