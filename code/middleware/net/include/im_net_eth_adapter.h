/**
 * @file im_net_eth_adapter.h
 * @brief lwIP Ethernet netif adapter built on HAL MAC and external PHY drivers.
 */
#ifndef IM_NET_ETH_ADAPTER_H
#define IM_NET_ETH_ADAPTER_H

#include "devices/mac_phy/mac_phy.h"
#include "hal_mac.h"
#include "im_net_common_adapter.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct im_net_eth im_net_eth_t;

/** @brief Value used to request PHY address scanning. */
#define IM_NET_ETH_PHY_ADDR_AUTO MAC_PHY_ADDR_INVALID

/**
 * @brief Board-provided external Ethernet PHY configuration.
 *
 * The PHY device is a driver-owned static template. The Ethernet adapter
 * copies it into its runtime context and installs the MDIO callbacks before
 * accessing the hardware.
 */
typedef struct {
    /** PHY driver template. Must remain valid for the lifetime of the firmware. */
    const mac_phy_device_t *phy_device;
    /** PHY address, or IM_NET_ETH_PHY_ADDR_AUTO to scan. */
    uint8_t phy_addr;
    /** MDIO transaction timeout in milliseconds. Zero means single-poll/no-wait. */
    uint32_t mdio_timeout_ms;
    /** Ethernet pause time field used when flow control is enabled. */
    uint16_t pause_time;
    /** MAC flow-control policy applied to the negotiated link. */
    hal_mac_flow_control_t flow_control;
} im_net_eth_phy_config_t;

/** @brief Ethernet netif event callback. */
typedef void (*im_net_eth_event_callback_t)(im_net_eth_t *eth,
                                            uint32_t events,
                                            void *user_data);

/**
 * @brief Register the board-selected Ethernet PHY and its runtime policy.
 *
 * Call this before im_net_eth_init() or im_net_eth_start(). The adapter copies
 * @p config and rejects registration after Ethernet initialization has begun.
 *
 * @param config Board-owned PHY configuration. Must not be NULL and must
 *               remain valid until this call returns.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for an invalid configuration,
 *         IM_ERR_BUSY after Ethernet initialization, otherwise an error code.
 */
error_code_t im_net_eth_register_phy(const im_net_eth_phy_config_t *config);

/** @brief Current Ethernet link information. */
typedef struct {
    /** Current adapter state. */
    im_net_link_state_t state;
    /** true when the PHY reports link up. */
    bool link_up;
    /** true when auto-negotiation is enabled. */
    bool autoneg_enabled;
    /** true when auto-negotiation is enabled and complete. */
    bool autoneg_complete;
    /** Negotiated or forced link speed. */
    hal_mac_speed_t speed;
    /** Negotiated or forced duplex mode. */
    hal_mac_duplex_t duplex;
    /** Resolved full-duplex flow-control direction. */
    hal_mac_flow_control_t flow_control;
} im_net_eth_link_info_t;

/**
 * @brief Register an optional Ethernet netif event callback.
 * @param callback Callback function, or NULL to unregister.
 * @param user_data User data passed to callback.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_eth_register_callback(im_net_eth_event_callback_t callback,
                                          void *user_data);

/**
 * @brief Get the configured Ethernet MAC address.
 * @param addr_out Output MAC address buffer in network order.
 * @param addr_size Output buffer size in bytes.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_eth_mac_addr_get(uint8_t *addr_out, uint32_t addr_size);

/**
 * @brief Get current IPv4 information for the Ethernet adapter.
 * @param info_out Output IPv4 information.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_eth_ip_get(im_net_ipv4_addr_t *info_out);

/**
 * @brief Get current IPv6 addresses for the Ethernet adapter.
 * @param addr_out Output IPv6 address array.
 * @param addr_count Number of entries available in @p addr_out.
 * @param actual_count_out Output number of IPv6 addresses copied.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_eth_ipv6_addr_get(im_net_ipv6_addr_t *addr_out,
                                      uint32_t addr_count,
                                      uint32_t *actual_count_out);

/**
 * @brief Get current Ethernet link information.
 * @param info_out Output link information.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_eth_link_state_get(im_net_eth_link_info_t *info_out);

/**
 * @brief Get the current Ethernet PHY address.
 * @param addr_out Output PHY address.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_eth_phy_addr_get(uint8_t *addr_out);

/**
 * @brief Read one Ethernet PHY register through MDIO.
 * @param reg_addr PHY register address.
 * @param data_out Output register value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_eth_phy_read(uint8_t reg_addr, uint16_t *data_out);

/**
 * @brief Write one Ethernet PHY register through MDIO.
 * @param reg_addr PHY register address.
 * @param data Register value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_eth_phy_write(uint8_t reg_addr, uint16_t data);

/**
 * @brief Initialize Ethernet MAC middleware and add one lwIP netif.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_eth_init(void);

/**
 * @brief Remove the lwIP netif and deinitialize MAC middleware.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_eth_deinit(void);

/**
 * @brief Start Ethernet MAC traffic and bring the lwIP netif up.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_eth_start(void);

/**
 * @brief Stop DHCP, bring the lwIP netif down, and stop MAC traffic.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_eth_stop(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_NET_ETH_ADAPTER_H */
