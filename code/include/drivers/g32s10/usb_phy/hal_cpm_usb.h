/**
 * @file hal_cpm_usb.h
 * @brief CPM-side helpers used by the G32S10 USB PHY HAL.
 */
#ifndef HAL_CPM_USB_H
#define HAL_CPM_USB_H

#include "im_config.h"
#include "im_error.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Default switch for optional USB PHY debug helper APIs. */
#ifndef CONFIG_USB_PHY_ENABLE_DEBUG_HELPERS
#define CONFIG_USB_PHY_ENABLE_DEBUG_HELPERS   (0U)
#endif

/**
 * @brief Ungate the USB PHY reference clock.
 * @return IM_OK on success.
 */
error_code_t hal_cpm_usb_phy_enable_refclk(void);

/**
 * @brief Gate the USB PHY reference clock.
 * @return IM_OK on success.
 */
error_code_t hal_cpm_usb_phy_disable_refclk(void);

/**
 * @brief Force or release USB PHY suspend through CPM OPCR.SPENDN0.
 * @param suspend true to force suspend, false to release forced suspend.
 * @return IM_OK on success.
 */
error_code_t hal_cpm_usb_phy_set_suspend(bool suspend);

/**
 * @brief Write CPM USBPCR for USB PHY parameter control.
 * @param value Raw USBPCR value.
 * @return IM_OK on success.
 */
error_code_t hal_cpm_usb_phy_write_parameter_control(uint32_t value);

/**
 * @brief Read CPM USBPCR.
 * @param value_out Output raw USBPCR value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_cpm_usb_phy_read_parameter_control(uint32_t *value_out);

/**
 * @brief Write CPM USBPCR1 for USB PHY parameter control.
 * @param value Raw USBPCR1 value.
 * @return IM_OK on success.
 */
error_code_t hal_cpm_usb_phy_write_parameter_control1(uint32_t value);

/**
 * @brief Read CPM USBPCR1.
 * @param value_out Output raw USBPCR1 value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_cpm_usb_phy_read_parameter_control1(uint32_t *value_out);

/**
 * @brief Assert the USB PHY UTMI reset.
 * @return IM_OK on success.
 */
error_code_t hal_cpm_usb_phy_assert_utmi_reset(void);

/**
 * @brief Release the USB PHY UTMI reset.
 * @return IM_OK on success.
 */
error_code_t hal_cpm_usb_phy_release_utmi_reset(void);

/**
 * @brief Force USB IDDIG to host or peripheral level.
 * @param peripheral true for mini-B/peripheral level, false for mini-A/host.
 * @return IM_OK on success.
 */
error_code_t hal_cpm_usb_phy_force_iddig(bool peripheral);

/**
 * @brief Release forced USB IDDIG control and use the PHY-provided signal.
 * @return IM_OK on success.
 */
error_code_t hal_cpm_usb_phy_release_iddig(void);

/**
 * @brief Dump CPM registers used by USB PHY control with INFO log level.
 * @return IM_OK on success, otherwise an error code.
 *
 * @note This diagnostic API reads CPM registers and must not be called from
 *       interrupt context.
 * @note The API returns IM_ERR_UNSUPPORTED when debug helpers are disabled by
 *       CONFIG_SDK_ENABLE_DEBUG_HELPERS or CONFIG_USB_PHY_ENABLE_DEBUG_HELPERS.
 */
error_code_t hal_cpm_usb_phy_regs_dump(void);

#ifdef __cplusplus
}
#endif

#endif /* HAL_CPM_USB_H */
