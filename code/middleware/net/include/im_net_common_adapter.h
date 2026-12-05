/**
 * @file im_net_common_adapter.h
 * @brief Common middleware network-interface types and constants.
 */
#ifndef IM_NET_COMMON_ADAPTER_H
#define IM_NET_COMMON_ADAPTER_H

#include "im_error.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define IM_NETIF_METRIC_LOOPBACK 0x00U
#define IM_NETIF_METRIC_ETHERNET 0x10U
#define IM_NETIF_METRIC_WIFI     0x20U
#define IM_NETIF_METRIC_INVALID  0xFFU

#define IM_NET_IPV6_ADDR_SIZE 16U

/** @brief Network-interface hardware or transport type. */
typedef enum {
    IM_NETIF_TYPE_ETHERNET = 0, /**< Wired Ethernet interface. */
    IM_NETIF_TYPE_WIFI,         /**< WiFi interface. */
    IM_NETIF_TYPE_LOOPBACK,     /**< lwIP loopback interface. */
    IM_NETIF_TYPE_INVALID,      /**< Invalid interface type. */
} im_netif_type_t;

/** @brief Network-interface IP assignment mode. */
typedef enum {
    IM_NETIF_IP_MODE_STATIC = 0, /**< Use the static IPv4 settings in config. */
    IM_NETIF_IP_MODE_DHCP,       /**< Start DHCP after the interface is up. */
    IM_NETIF_IP_MODE_AUTOIP,     /**< Reserved for AutoIP-only mode. */
} im_netif_ip_mode_t;

/** @brief Generic network-interface runtime state. */
typedef enum {
    IM_NET_LINK_STATE_RESET = 0, /**< Interface runtime context is not initialized. */
    IM_NET_LINK_STATE_READY,     /**< lwIP netif exists but traffic is stopped. */
    IM_NET_LINK_STATE_STARTED,   /**< Interface is administratively up. */
    IM_NET_LINK_STATE_LINK_DOWN, /**< Interface is started and link is down. */
    IM_NET_LINK_STATE_LINK_UP,   /**< Interface is started and link is up. */
    IM_NET_LINK_STATE_GOT_IP,    /**< Interface has a non-zero IPv4 address. */
    IM_NET_LINK_STATE_ERROR,     /**< Interface recorded an error. */
} im_net_link_state_t;

/** @brief Generic network-interface event flags. */
typedef enum {
    IM_NET_EVENT_NONE = 0U,               /**< No event pending. */
    IM_NET_EVENT_LINK_UP = (1U << 0U),    /**< Link became available. */
    IM_NET_EVENT_LINK_DOWN = (1U << 1U),  /**< Link became unavailable. */
    IM_NET_EVENT_GOT_IPV4 = (1U << 2U),   /**< IPv4 address became non-zero. */
    IM_NET_EVENT_LOST_IPV4 = (1U << 3U),  /**< IPv4 address became zero. */
    IM_NET_EVENT_RX = (1U << 4U),         /**< RX frame event. */
    IM_NET_EVENT_TX = (1U << 5U),         /**< TX complete event. */
    IM_NET_EVENT_ERROR = (1U << 6U),      /**< Interface error event. */
    IM_NET_EVENT_GOT_IPV6 = (1U << 7U),   /**< One or more IPv6 addresses became valid. */
    IM_NET_EVENT_LOST_IPV6 = (1U << 8U),  /**< All IPv6 addresses became invalid. */
} im_net_event_t;

/** @brief IPv4 address, gateway, and DNS settings in host byte order. */
typedef struct {
    /** IP assignment mode configured for this adapter. */
    im_netif_ip_mode_t ip_mode;
    /** IPv4 address in host byte order. */
    uint32_t addr;
    /** IPv4 netmask in host byte order. */
    uint32_t netmask;
    /** IPv4 gateway in host byte order. */
    uint32_t gateway;
    /** DNS server 1 in host byte order. */
    uint32_t dns1;
    /** DNS server 2 in host byte order. */
    uint32_t dns2;
} im_net_ipv4_addr_t;

/** @brief IPv6 address state reported by the network stack. */
typedef enum {
    IM_NET_IPV6_ADDR_STATE_INVALID = 0,    /**< IPv6 address is invalid. */
    IM_NET_IPV6_ADDR_STATE_TENTATIVE,      /**< IPv6 address is in DAD. */
    IM_NET_IPV6_ADDR_STATE_VALID,          /**< IPv6 address is valid. */
    IM_NET_IPV6_ADDR_STATE_PREFERRED,      /**< IPv6 address is valid and preferred. */
    IM_NET_IPV6_ADDR_STATE_DEPRECATED,     /**< IPv6 address is valid but deprecated. */
    IM_NET_IPV6_ADDR_STATE_DUPLICATED,     /**< IPv6 address failed DAD. */
} im_net_ipv6_addr_state_t;

/** @brief IPv6 address information in network byte order. */
typedef struct {
    /** IPv6 address bytes in network order. */
    uint8_t addr[IM_NET_IPV6_ADDR_SIZE];
    /** Address slot index in the underlying netif. */
    uint8_t index;
    /** Address state reported by the network stack. */
    im_net_ipv6_addr_state_t state;
} im_net_ipv6_addr_t;

/** @brief Common network configuration used by network adapters. */
typedef struct {
    /** Interface type used by metric routing. */
    im_netif_type_t type;
    /** Route metric. Lower non-zero values are preferred. */
    uint8_t metric;
    /** Set this interface as default when it is usable. */
    bool set_default;
    /** Optional lwIP hostname. Storage must outlive the netif adapter. */
    const char *hostname;
    /** Static IPv4 address, gateway, and DNS settings. */
    im_net_ipv4_addr_t ipv4;
} im_net_config_t;

#ifdef __cplusplus
}
#endif

#endif /* IM_NET_COMMON_ADAPTER_H */
