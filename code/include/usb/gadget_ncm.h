/**
 * @file gadget_ncm.h
 * @brief Public API for the USB CDC-NCM gadget.
 */
#ifndef IM_GADGET_NCM_H
#define IM_GADGET_NCM_H

#include <common.h>
#include <stdbool.h>
#include "gadget_common.h"

/**
 * @brief Configuration for the USB CDC-NCM gadget.
 *
 * The structure is copied during gadget_ncm_init(), but the address strings it
 * points to must remain valid until USB unbind or gadget_ncm_cleanup().
 */
struct usb_ncm_param {
    /** Device IPv4 address in dotted-decimal notation. */
    const char *ipaddr;
    /** IPv4 netmask in dotted-decimal notation. */
    const char *netmask;
    /** IPv4 default gateway in dotted-decimal notation. */
    const char *gw;
    /** Maximum transmission unit; 0 selects the default value of 1500. */
    int mtu;
    /** Device Ethernet MAC address; an all-zero value selects the default. */
    unsigned char dev_mac[6];
    /** Host Ethernet MAC address; an all-zero value selects the default. */
    unsigned char host_mac[6];
};

/**
 * @brief Initialize and register the USB CDC-NCM gadget.
 *
 * @param id USB vendor and product identifiers. Must not be NULL.
 * @param param NCM network and MAC parameters. Must not be NULL, and the IPv4
 *              strings must contain valid addresses that remain readable until
 *              the gadget is unbound or cleaned up.
 *
 * @return 0 on success, otherwise a negative errno value reported while
 *         registering or binding the gadget.
 *
 * @pre USB core and lwIP/TCPIP initialization have completed successfully.
 * @note This function must be called from task context before using the NCM
 *       network APIs. It must not be called from interrupt context or
 *       concurrently with gadget_ncm_cleanup().
 * @warning Passing a NULL @p id is a programming error and triggers a panic.
 */
int gadget_ncm_init(const struct gadget_id *id, struct usb_ncm_param *param);

/**
 * @brief Unregister the USB CDC-NCM gadget and release its resources.
 *
 * Any pointer previously returned by gadget_ncm_get_netif() becomes invalid
 * after this function starts. Callers must stop using the NCM network APIs and
 * synchronize access to the interface before cleanup.
 *
 * @pre gadget_ncm_init() previously completed successfully.
 * @note This function blocks during driver and network-interface teardown and
 *       therefore must be called from task context, not interrupt context.
 */
void gadget_ncm_cleanup(void);

/**
 * @brief Get the active CDC-NCM network interface.
 *
 * @return A borrowed pointer to the active lwIP network interface, or NULL if
 *         the NCM function has not been bound or has been unbound.
 *
 * @note The returned pointer remains valid only until USB unbind or
 *       gadget_ncm_cleanup(). Callers must synchronize pointer use with
 *       cleanup; this API does not take a reference.
 */
struct netif *gadget_ncm_get_netif(void);

/**
 * @brief Set the administrative link state of the CDC-NCM interface.
 *
 * @param up true to bring the link up, false to bring it down.
 *
 * @return 0 on success; -ENODEV if no active NCM interface exists; -ENOLINK if
 *         link-up is requested while the USB host is disconnected; otherwise
 *         the lwIP error returned by the netif operation.
 *
 * @note This function must be called from task context, not interrupt context.
 */
int gadget_ncm_set_link(bool up);

/**
 * @brief Configure the IPv4 address of the CDC-NCM interface and bring it up.
 *
 * @param ip Device IPv4 address in dotted-decimal notation. Must not be NULL.
 * @param netmask IPv4 netmask in dotted-decimal notation. Must not be NULL.
 * @param gw IPv4 default gateway in dotted-decimal notation. Must not be NULL.
 *
 * @return 0 on success; -ENODEV if no active NCM interface exists; -EINVAL if
 *         any address is invalid; otherwise the lwIP error returned by the
 *         address update.
 *
 * @note This function must be called from task context, not interrupt context.
 * @note The strings are parsed immediately and need not remain valid after the
 *       call returns.
 */
int gadget_ncm_set_ipv4(const char *ip, const char *netmask, const char *gw);

/**
 * @brief Configure a static IPv6 address on the CDC-NCM interface.
 *
 * @param ip6 IPv6 address accepted by lwIP. Must not be NULL.
 * @param prefix_len IPv6 prefix length. The current implementation accepts 64.
 *
 * @return 0 on success; -ENODEV if no active NCM interface exists; -EINVAL if
 *         the address or prefix length is invalid; -EOPNOTSUPP if lwIP IPv6
 *         support is disabled.
 *
 * @note This function must be called from task context, not interrupt context.
 */
int gadget_ncm_set_ipv6(const char *ip6, int prefix_len);

/**
 * @brief Clear the static IPv6 address from the CDC-NCM interface.
 *
 * @return 0 on success; -ENODEV if no active NCM interface exists;
 *         -EOPNOTSUPP if lwIP IPv6 support is disabled.
 *
 * @note This function must be called from task context, not interrupt context.
 */
int gadget_ncm_clear_ipv6(void);

#endif /* IM_GADGET_NCM_H */
