/**
 * @file im_net_eth_internal.h
 * @brief Internal runtime context for the lwIP Ethernet adapter.
 */
#ifndef IM_NET_ETH_INTERNAL_H
#define IM_NET_ETH_INTERNAL_H

#include "devices/mac_phy/mac_phy.h"
#include "hal_mac.h"
#include "lwip/netif.h"
#include "im_net_eth_adapter.h"
#include "os/thread.h"
#include "os/thread_waiter.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Ethernet MAC/PHY hardware configuration used by the Ethernet adapter.
 */
typedef struct {
    /** MAC hw configuration. */
    hal_mac_config_t mac;
    /** External PHY configuration. */
    im_net_eth_phy_config_t phy;
} im_net_eth_hw_config_t;

/** @brief Ethernet netif configuration. */
typedef struct {
    /** MAC/PHY hardware configuration. */
    im_net_eth_hw_config_t hw_config;
    /** Common network configuration. */
    im_net_config_t net;
} im_net_eth_config_t;

/** @brief Ethernet netif adapter runtime context. */
struct im_net_eth {
    /** RX frame buffer used before copying data into pbufs. */
    uint8_t *rx_frame_buffer;
    /** RX frame buffer size in bytes. */
    uint32_t rx_frame_buffer_size;

    /** Ethernet adapter configuration. */
    im_net_eth_config_t eth_config;
    /** Ethernet thread handle. */
    thread_ptr_t eth_thread;
    /** Ethernet thread waiter. */
    thread_waiter_t eth_waiter;
    /** lwIP netif object owned by this adapter. */
    struct netif netif;
    /** MAC HAL handle owned by this adapter. */
    hal_mac_handle_t hal_handle;
    /** Runtime device for the selected external PHY. */
    mac_phy_device_t phy_device;

    /** Last decoded PHY link state. */
    mac_phy_link_state_t phy_link_state;
    /** Link configuration currently programmed into the MAC. */
    mac_phy_link_state_t phy_link_applied;
    /** Whether phy_link_applied is valid. */
    bool phy_link_applied_valid;
    /** Last sampled PHY link state used for change logging. */
    mac_phy_link_state_t last_phy_link_state;
    /** Last PHY ID read during initialization or scan. */
    mac_phy_id_t phy_id;
    /** Current adapter state. */
    im_net_link_state_t link_state;
    /** Events posted from IRQ context and dispatched by the Ethernet thread. */
    uint32_t pending_events;

    /** Optional event callback. */
    im_net_eth_event_callback_t event_callback;
    /** User data passed to event_callback. */
    void *event_user_data;
};

/**
 * @brief Check whether a PHY operation table provides the callbacks required by
 *        the Ethernet adapter.
 * @param ops PHY operation table to validate.
 * @return true when all required callbacks are present, otherwise false.
 */
static inline bool im_net_eth_phy_ops_is_valid(const mac_phy_ops_t *ops)
{
    return (ops != NULL) &&
           (ops->probe != NULL) &&
           (ops->read_id != NULL) &&
           (ops->reset != NULL) &&
           (ops->set_autoneg != NULL) &&
           (ops->get_link_state != NULL);
}

/**
 * @brief Initialize the external PHY runtime device and configure auto-negotiation.
 * @param eth Ethernet netif runtime context.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_eth_phy_init(im_net_eth_t *eth);

/**
 * @brief Update cached external PHY link state and apply it to the MAC.
 * @param eth Ethernet netif runtime context.
 * @return IM_OK when link config was applied, IM_ERR_NOT_READY when link is
 *         down or auto-negotiation is pending, otherwise an error code.
 */
error_code_t im_net_eth_phy_update_link(im_net_eth_t *eth);

/**
 * @brief Read the last cached external PHY link state.
 * @param eth Ethernet netif runtime context.
 * @param state_out Output cached link state.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_eth_phy_link_state_get(const im_net_eth_t *eth,
                                           mac_phy_link_state_t *state_out);

#ifdef __cplusplus
}
#endif

#endif /* IM_NET_ETH_INTERNAL_H */
