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

static inline void ll_usb_phy_enable_io_high_z(usb_phy_regs_t *usb_phyx)
{
    im_mmio_set_bit_32((uintptr_t)&usb_phyx->otg_session, USB_PHY_OTG_SESSION_IO_HIGH_Z_BIT);
}

static inline void ll_usb_phy_disable_io_high_z(usb_phy_regs_t *usb_phyx)
{
    im_mmio_clear_bit_32((uintptr_t)&usb_phyx->otg_session, USB_PHY_OTG_SESSION_IO_HIGH_Z_BIT);
}

static inline void ll_usb_phy_clear_legacy_detect_config(usb_phy_regs_t *usb_phyx)
{
    im_mmio_clear_bit_32((uintptr_t)&usb_phyx->phy_detect, USB_PHY_PHY_DETECT_LEGACY_CONFIG_BIT);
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
