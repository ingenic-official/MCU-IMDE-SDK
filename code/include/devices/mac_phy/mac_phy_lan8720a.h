/**
 * @file mac_phy_lan8720a.h
 * @brief LAN8720A Ethernet PHY device interface.
 */
#ifndef MAC_PHY_LAN8720A_H
#define MAC_PHY_LAN8720A_H

#include "devices/mac_phy/mac_phy.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Get the compiled-in LAN8720A PHY device template.
 *
 * The returned object is a static driver-owned template that remains valid for
 * the lifetime of the firmware. The caller does not own the returned object
 * and must not modify it directly. Copy it to caller-owned storage before
 * configuring the runtime MDIO bus or PHY address fields.
 *
 * The template has no configured MDIO callbacks or runtime PHY address. Its
 * operation table must not be called until those fields have been configured
 * on a caller-owned copy. This getter does not access hardware and may be
 * called from ISR context; PHY operations obtained from the template may
 * access MDIO, wait, or block and must be called from task/thread context.
 *
 * @return Pointer to the compiled-in LAN8720A PHY template. The pointer is
 *         never NULL when the LAN8720A driver is compiled in.
 */
const mac_phy_device_t *lan8720a_device_get(void);

#ifdef __cplusplus
}
#endif

#endif /* MAC_PHY_LAN8720A_H */
