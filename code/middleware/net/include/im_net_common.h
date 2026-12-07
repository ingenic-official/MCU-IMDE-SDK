/**
 * @file im_net_common.h
 * @brief Common lwIP helpers shared by network adapters.
 */
#ifndef IM_NET_COMMON_H
#define IM_NET_COMMON_H

#include <stdbool.h>
#include <stdint.h>

#include "im_net_common_adapter.h"
#include "lwip/ip4_addr.h"
#include "lwip/netif.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Parse a dotted-decimal IPv4 address into host byte order.
 */
error_code_t im_net_ipv4_parse(const char *text, uint32_t *addr_out);

/**
 * @brief Convert a host-byte-order IPv4 value to an lwIP address.
 */
void im_net_ip4_from_u32(ip4_addr_t *addr, uint32_t value);

/**
 * @brief Convert an lwIP IPv4 address to host byte order.
 */
uint32_t im_net_ip4_to_u32(const ip4_addr_t *addr);

/**
 * @brief Check whether a netif has a non-zero IPv4 address.
 */
bool im_net_has_ip4_addr(const struct netif *netif);

/**
 * @brief Check whether a netif has at least one valid IPv6 address.
 */
bool im_net_has_ip6_addr(const struct netif *netif);

/**
 * @brief Initialize the IPv6 link-local address for a netif.
 */
void im_net_ipv6_linklocal_init(struct netif *netif);

/**
 * @brief Apply DNS servers from a network configuration.
 */
void im_net_dns_config_set(const im_net_config_t *config);

/**
 * @brief Convert configured static IPv4 settings to lwIP addresses.
 */
void im_net_ip_config_set(const im_net_config_t *config,
                          ip4_addr_t *ipaddr,
                          ip4_addr_t *netmask,
                          ip4_addr_t *gateway);

/**
 * @brief Update IPv4/IPv6 address transition events for a netif.
 */
void im_net_ip_event_update(const struct netif *netif,
                            bool *has_ipv4_addr,
                            bool *has_ipv6_addr,
                            uint32_t *events);

/**
 * @brief Check whether an adapter state represents a started interface.
 */
bool im_net_state_is_started(im_net_link_state_t state);

/**
 * @brief Initialize the lwIP core once for all network adapters.
 */
error_code_t im_net_lwip_core_init(void);

/**
 * @brief Whether the lwIP core (tcpip thread) is up.
 * @return true after the first successful im_net_lwip_core_init().
 */
bool im_net_lwip_is_initialized(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_NET_COMMON_H */
