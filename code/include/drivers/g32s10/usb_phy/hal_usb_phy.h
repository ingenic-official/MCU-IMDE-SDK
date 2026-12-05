/**
 * @file hal_usb_phy.h
 * @brief HAL APIs for the G32S10 USB2.0 PHY.
 */
#ifndef HAL_USB_PHY_H
#define HAL_USB_PHY_H

#include "im_config.h"
#include "im_error.h"
#include "usb/platform.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Default switch for optional USB PHY debug helper APIs. */
#ifndef CONFIG_USB_PHY_ENABLE_DEBUG_HELPERS
#define CONFIG_USB_PHY_ENABLE_DEBUG_HELPERS   (0U)
#endif

/**
 * @brief Initialize USB PHY and CPM-side USB PHY controls.
 *
 * Matches struct usb_phy_ops::phy_init.
 *
 * @note This blocking API programs CPM and PHY registers and waits for hardware
 *       reset timing. It must not be called from interrupt context.
 * @note This compatibility callback has no return value. Callers that need
 *       detailed failure reporting must validate platform setup before invoking
 *       the USB middleware.
 */
void hal_usb_phy_init(void);

/**
 * @brief Reset and ungate the USB PHY reference clock path.
 *
 * Matches struct usb_phy_ops::phy_reset.
 *
 * @note This blocking API can briefly affect the PHY clock and suspend state.
 *       It must not be called from interrupt context or while another context is
 *       accessing the USB PHY.
 */
void hal_usb_phy_reset(void);

/**
 * @brief Force or release USB PHY suspend.
 * @param suspend Non-zero to enter forced suspend, zero to resume.
 * @param wakeup Wakeup-source hint kept for middleware compatibility.
 *
 * Matches struct usb_phy_ops::phy_suspend.
 *
 * @note This API changes PHY power and receiver-driver state. It must be called
 *       only from the USB middleware power-management path and not from
 *       interrupt context.
 */
void hal_usb_phy_suspend(int suspend, int wakeup);

/**
 * @brief Query whether the PHY has a pending resume condition.
 *
 * Matches struct usb_phy_ops::phy_resume_status.
 *
 * @return Non-zero when resuming, otherwise zero.
 *
 * @note This query does not access hardware in the current implementation and
 *       may be called from interrupt-related USB middleware paths.
 */
int hal_usb_phy_resume_status(void);

/**
 * @brief Select host, peripheral, or OTG IDDIG behavior.
 * @param mode Requested PHY mode.
 * @return 0 on success, otherwise -1.
 *
 * @note This API changes CPM-side IDDIG forcing. It must not be called from
 *       interrupt context or while the USB link is actively transferring data.
 * @note The integer return type is kept for existing middleware compatibility;
 *       invalid @p mode or CPM register access failure returns -1.
 */
int hal_usb_phy_set_mode(enum otg_phy_mode mode);

/**
 * @brief Dump all named USB PHY registers with INFO log level.
 * @return IM_OK on success, otherwise an error code.
 *
 * @note This blocking diagnostic API reads USB PHY registers and must not be
 *       called from interrupt context.
 * @note The API returns IM_ERR_UNSUPPORTED when debug helpers are disabled by
 *       CONFIG_SDK_ENABLE_DEBUG_HELPERS or CONFIG_USB_PHY_ENABLE_DEBUG_HELPERS.
 */
error_code_t hal_usb_phy_regs_dump(void);

/**
 * @brief Detect charger/downstream-port type using PHY BC detect controls.
 *
 * Matches struct usb_phy_ops::phy_power_detect.
 *
 * @return Detected USB power type.
 *
 * @note This blocking API performs BC detect timing delays and reads PHY status
 *       registers. It must not be called from interrupt context.
 * @note The result is valid only when the PHY is powered and connected to a USB
 *       downstream port that supports battery-charging detection.
 */
enum usb_device_power hal_usb_phy_power_detect(void);

#ifdef __cplusplus
}
#endif

#endif /* HAL_USB_PHY_H */
