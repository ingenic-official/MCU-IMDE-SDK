/**
 * @file im_net_eth.c
 * @brief lwIP Ethernet netif adapter built on HAL MAC and external PHY drivers.
 */
#include "im_net_eth_internal.h"

#include <stdlib.h>
#include <string.h>

#include "im_check.h"
#include "im_config.h"
#include "im_irq.h"
#include "im_log.h"
#include "im_net_common.h"
#include "im_time.h"
#include "irqflags.h"
#if defined(CONFIG_DRIVER_DTRNG)
#include "hal_dtrng.h"
#endif
#if defined(CONFIG_DRIVER_EFUSE)
#include "hal_efuse.h"
#endif
#include "lwip/dhcp.h"
#include "lwip/etharp.h"
#include "lwip/ip4_addr.h"
#if LWIP_IPV6
#include "lwip/ethip6.h"
#include "lwip/ip6_addr.h"
#endif
#include "lwip/netifapi.h"
#include "lwip/pbuf.h"
#include "lwip/tcpip.h"
#include "metric/im_netif_metric.h"
#include "netif/ethernet.h"

#define IM_NET_ETH_NAME0                  'e'
#define IM_NET_ETH_NAME1                  'n'
#define IM_NET_ETH_DRAIN_LIMIT            256U
#define IM_NET_ETH_TX_TIMEOUT_MS          0U
#define IM_NET_ETH_RX_TIMEOUT_MS          0U
#define IM_NET_ETH_SERVICE_WAKE_EVENTS \
    (IM_NET_EVENT_LINK_UP | IM_NET_EVENT_LINK_DOWN | IM_NET_EVENT_GOT_IPV4 | \
     IM_NET_EVENT_LOST_IPV4 | IM_NET_EVENT_GOT_IPV6 | IM_NET_EVENT_LOST_IPV6 | \
     IM_NET_EVENT_RX | IM_NET_EVENT_TX | IM_NET_EVENT_ERROR)
#define IM_NET_ETH_DEFAULT_MAC0           0x02U
#define IM_NET_ETH_DEFAULT_MAC1           0x32U
#define IM_NET_ETH_DEFAULT_MAC2           0x10U
#define IM_NET_ETH_DEFAULT_MAC3           0x00U
#define IM_NET_ETH_DEFAULT_MAC4           0x00U
#define IM_NET_ETH_DEFAULT_MAC5           0x01U
#define IM_NET_ETH_MAC_UNICAST_MASK       0xFEU
#define IM_NET_ETH_MAC_LOCAL_BIT          0x02U
#define IM_NET_ETH_TX_DESC_COUNT          256U
#define IM_NET_ETH_RX_DESC_COUNT          256U
#define IM_NET_ETH_BUFFER_SIZE            1536U
#define IM_NET_ETH_DMA_PBL                8U
#define IM_NET_ETH_WORK_THREAD_STACK_SIZE 4096U
#define IM_NET_ETH_LINK_POLL_INTERVAL_MS  200U
#define IM_NET_ETH_IRQ_PRIORITY           1U
#define IM_NET_ETH_HOSTNAME               "eth"
#define IM_NET_ETH_PHY_MDC_CLOCK_RANGE    0x3U
#define IM_NET_ETH_EFUSE_CHIP_ID_SIZE     12U

#if !defined(CONFIG_MIDDLEWARE_NET_ADAPTER_ETH_STATIC_IP) && \
    !defined(CONFIG_MIDDLEWARE_NET_ADAPTER_ETH_DHCP)
#define CONFIG_MIDDLEWARE_NET_ADAPTER_ETH_STATIC_IP 1
#endif
#ifndef CONFIG_MIDDLEWARE_NET_ADAPTER_ETH_IPADDR
#define CONFIG_MIDDLEWARE_NET_ADAPTER_ETH_IPADDR "10.5.4.111"
#endif
#ifndef CONFIG_MIDDLEWARE_NET_ADAPTER_ETH_GWADDR
#define CONFIG_MIDDLEWARE_NET_ADAPTER_ETH_GWADDR "10.5.4.1"
#endif
#ifndef CONFIG_MIDDLEWARE_NET_ADAPTER_ETH_NETMASK
#define CONFIG_MIDDLEWARE_NET_ADAPTER_ETH_NETMASK "255.255.255.0"
#endif
#ifndef CONFIG_MIDDLEWARE_NET_ADAPTER_ETH_DNS1
#define CONFIG_MIDDLEWARE_NET_ADAPTER_ETH_DNS1 "223.5.5.5"
#endif
#ifndef CONFIG_MIDDLEWARE_NET_ADAPTER_ETH_DNS2
#define CONFIG_MIDDLEWARE_NET_ADAPTER_ETH_DNS2 "0.0.0.0"
#endif

typedef enum {
    IM_NET_ETH_WORK_THREAD_STOPPED = 0,
    IM_NET_ETH_WORK_THREAD_RUNNING,
    IM_NET_ETH_WORK_THREAD_EXIT_REQUESTED,
} im_net_eth_work_thread_state_t;

typedef struct im_net_eth_init_state {
    bool all_initialized;
    bool hal_initialized;
    bool phy_initialized;
    bool netif_added;
    bool irq_requested;
    bool dhcp_started;
    bool has_ipv4_addr;
    bool has_ipv6_addr;
} im_net_eth_init_state_t;

static hal_mac_dma_desc_t s_im_net_eth_tx_desc[IM_NET_ETH_TX_DESC_COUNT]
    __attribute__((aligned(HAL_MAC_DMA_ALIGN)));
static hal_mac_dma_desc_t s_im_net_eth_rx_desc[IM_NET_ETH_RX_DESC_COUNT]
    __attribute__((aligned(HAL_MAC_DMA_ALIGN)));
static uint8_t s_im_net_eth_tx_buffer[IM_NET_ETH_TX_DESC_COUNT][IM_NET_ETH_BUFFER_SIZE]
    __attribute__((aligned(HAL_MAC_DMA_ALIGN)));
static uint8_t s_im_net_eth_rx_buffer[IM_NET_ETH_RX_DESC_COUNT][IM_NET_ETH_BUFFER_SIZE]
    __attribute__((aligned(HAL_MAC_DMA_ALIGN)));

static im_net_eth_t s_im_net_eth;
static im_net_eth_init_state_t s_im_net_eth_init_state;
static bool s_im_net_eth_last_phy_link_state_valid;
static im_net_eth_work_thread_state_t s_eth_work_thread_state;
static im_net_eth_phy_config_t s_im_net_eth_phy_config;
static bool s_im_net_eth_phy_registered;

static void im_net_eth_init_state_reset(void)
{
    (void)memset(&s_im_net_eth_init_state, 0, sizeof(s_im_net_eth_init_state));
    s_im_net_eth_last_phy_link_state_valid = false;
}

static bool im_net_eth_buffer_is_all_zero(const uint8_t *buffer, uint32_t size)
{
    uint32_t i;

    if (buffer == NULL) {
        return true;
    }

    for (i = 0U; i < size; i++) {
        if (buffer[i] != 0U) {
            return false;
        }
    }

    return true;
}

static void im_net_eth_mac_addr_set_default(uint8_t mac[HAL_MAC_ADDRESS_SIZE])
{
    mac[0] = IM_NET_ETH_DEFAULT_MAC0;
    mac[1] = IM_NET_ETH_DEFAULT_MAC1;
    mac[2] = IM_NET_ETH_DEFAULT_MAC2;
    mac[3] = IM_NET_ETH_DEFAULT_MAC3;
    mac[4] = IM_NET_ETH_DEFAULT_MAC4;
    mac[5] = IM_NET_ETH_DEFAULT_MAC5;
}

static void im_net_eth_mac_addr_local_unicast_fix(uint8_t mac[HAL_MAC_ADDRESS_SIZE])
{
    mac[0] &= IM_NET_ETH_MAC_UNICAST_MASK;
    mac[0] |= IM_NET_ETH_MAC_LOCAL_BIT;
}

#if defined(CONFIG_DRIVER_EFUSE)
static error_code_t im_net_eth_mac_addr_efuse_read(uint8_t mac[HAL_MAC_ADDRESS_SIZE])
{
    const hal_efuse_handle_t handle = {
        .efusex = EFUSE,
        .is_initialized = true,
        .is_timing_ready = true,
    };
    uint8_t chip_id[IM_NET_ETH_EFUSE_CHIP_ID_SIZE] = {0};
    error_code_t ret;

    ret = hal_efuse_read_segment(&handle,
                                 HAL_EFUSE_SEGMENT_CHIP_ID,
                                 chip_id,
                                 sizeof(chip_id));
    if (ret != IM_OK) {
        return ret;
    }

    if (im_net_eth_buffer_is_all_zero(chip_id, sizeof(chip_id))) {
        return IM_ERR_NOT_READY;
    }

    mac[0] = chip_id[2];
    mac[1] = chip_id[3];
    mac[2] = chip_id[8];
    mac[3] = chip_id[9];
    mac[4] = chip_id[10];
    mac[5] = chip_id[11];
    return IM_OK;
}
#endif

#if defined(CONFIG_DRIVER_DTRNG)
static error_code_t im_net_eth_mac_addr_dtrng_read(uint8_t mac[HAL_MAC_ADDRESS_SIZE])
{
    uint32_t random = 0U;
    uint32_t i;
    error_code_t ret;

    for (i = 0U; i < HAL_MAC_ADDRESS_SIZE; i++) {
        if ((i % sizeof(random)) == 0U) {
            ret = hal_dtrng_random_get(DTRNG, &random);
            if (ret != IM_OK) {
                return ret;
            }
        }
        mac[i] = (uint8_t)(random >> (8U * (i % sizeof(random))));
    }

    return IM_OK;
}
#endif

static void im_net_eth_mac_addr_set(uint8_t mac[HAL_MAC_ADDRESS_SIZE])
{
    error_code_t ret = IM_ERR_NOT_READY;

    im_net_eth_mac_addr_set_default(mac);

#if defined(CONFIG_DRIVER_EFUSE)
    ret = im_net_eth_mac_addr_efuse_read(mac);
#endif

#if defined(CONFIG_DRIVER_DTRNG)
    if (ret != IM_OK) {
        ret = im_net_eth_mac_addr_dtrng_read(mac);
    }
#endif

    if ((ret != IM_OK) || im_net_eth_buffer_is_all_zero(mac, HAL_MAC_ADDRESS_SIZE)) {
        im_net_eth_mac_addr_set_default(mac);
    }

    im_net_eth_mac_addr_local_unicast_fix(mac);
}

static void im_net_eth_event_dispatch(im_net_eth_t *eth, uint32_t events)
{
    if ((eth != NULL) && (events != IM_NET_EVENT_NONE) &&
        (eth->event_callback != NULL)) {
        eth->event_callback(eth, events, eth->event_user_data);
    }
}

static void im_net_eth_event_pending_set(im_net_eth_t *eth, uint32_t events)
{
    irq_flags_t flags;

    if ((eth == NULL) || (events == IM_NET_EVENT_NONE)) {
        return;
    }

    local_irq_save(flags);
    eth->pending_events |= events;
    local_irq_restore(flags);
}

static uint32_t im_net_eth_event_pending_get(im_net_eth_t *eth)
{
    irq_flags_t flags;
    uint32_t events;

    if (eth == NULL) {
        return IM_NET_EVENT_NONE;
    }

    local_irq_save(flags);
    events = eth->pending_events;
    eth->pending_events = IM_NET_EVENT_NONE;
    local_irq_restore(flags);

    return events;
}

#if LWIP_IPV6
static const char *im_net_eth_ip6_state_name(uint8_t state)
{
    if (ip6_addr_ispreferred(state)) {
        return "preferred";
    }
    if (ip6_addr_isdeprecated(state)) {
        return "deprecated";
    }
    if (ip6_addr_isvalid(state)) {
        return "valid";
    }
    if (ip6_addr_istentative(state)) {
        return "tentative";
    }
    if (ip6_addr_isduplicated(state)) {
        return "duplicated";
    }

    return "invalid";
}

static im_net_ipv6_addr_state_t im_net_eth_ipv6_state_convert(uint8_t state)
{
    if (ip6_addr_ispreferred(state)) {
        return IM_NET_IPV6_ADDR_STATE_PREFERRED;
    }
    if (ip6_addr_isdeprecated(state)) {
        return IM_NET_IPV6_ADDR_STATE_DEPRECATED;
    }
    if (ip6_addr_isvalid(state)) {
        return IM_NET_IPV6_ADDR_STATE_VALID;
    }
    if (ip6_addr_istentative(state)) {
        return IM_NET_IPV6_ADDR_STATE_TENTATIVE;
    }
    if (ip6_addr_isduplicated(state)) {
        return IM_NET_IPV6_ADDR_STATE_DUPLICATED;
    }

    return IM_NET_IPV6_ADDR_STATE_INVALID;
}

static void im_net_eth_ip6_to_bytes(const ip6_addr_t *addr, uint8_t out_addr[IM_NET_IPV6_ADDR_SIZE])
{
    uint32_t i;

    if ((addr == NULL) || (out_addr == NULL)) {
        return;
    }

    for (i = 0U; i < 4U; i++) {
        uint32_t value = lwip_htonl(addr->addr[i]);

        out_addr[(i * 4U)] = (uint8_t)((value >> 24U) & 0xFFU);
        out_addr[(i * 4U) + 1U] = (uint8_t)((value >> 16U) & 0xFFU);
        out_addr[(i * 4U) + 2U] = (uint8_t)((value >> 8U) & 0xFFU);
        out_addr[(i * 4U) + 3U] = (uint8_t)(value & 0xFFU);
    }
}

#endif

static void im_net_eth_ip_info_log(const char *reason, const struct netif *netif)
{
#if LWIP_IPV6
    uint32_t i;
#endif

    if (netif == NULL) {
        return;
    }
    if (reason == NULL) {
        reason = "ip";
    }

    if (!ip4_addr_isany_val(*netif_ip4_addr(netif))) {
        char ip[IP4ADDR_STRLEN_MAX];
        char netmask[IP4ADDR_STRLEN_MAX];
        char gateway[IP4ADDR_STRLEN_MAX];

        (void)ip4addr_ntoa_r(netif_ip4_addr(netif), ip, sizeof(ip));
        (void)ip4addr_ntoa_r(netif_ip4_netmask(netif), netmask, sizeof(netmask));
        (void)ip4addr_ntoa_r(netif_ip4_gw(netif), gateway, sizeof(gateway));
        IM_LOGI("eth %s ipv4 ip=%s netmask=%s gw=%s",
                reason,
                ip,
                netmask,
                gateway);
    }

#if LWIP_IPV6
    for (i = 0U; i < LWIP_IPV6_NUM_ADDRESSES; i++) {
        uint8_t state = netif_ip6_addr_state(netif, i);
        char addr[IP6ADDR_STRLEN_MAX];

        if (ip6_addr_isinvalid(state) || ip6_addr_isany(netif_ip6_addr(netif, i))) {
            continue;
        }

        (void)ip6addr_ntoa_r(netif_ip6_addr(netif, i), addr, sizeof(addr));
        IM_LOGI("eth %s ipv6[%lu] addr=%s state=%s",
                reason,
                (unsigned long)i,
                addr,
                im_net_eth_ip6_state_name(state));
    }
#endif
}

static uint32_t im_net_eth_convert_hal_events(uint32_t hal_events)
{
    uint32_t events = IM_NET_EVENT_NONE;

    if ((hal_events & (HAL_MAC_EVENT_RX |
                       HAL_MAC_EVENT_RX_BUFFER_UNAVAILABLE)) != 0U) {
        events |= IM_NET_EVENT_RX;
    }
    if ((hal_events & HAL_MAC_EVENT_TX) != 0U) {
        events |= IM_NET_EVENT_TX;
    }

    if ((hal_events & (HAL_MAC_EVENT_TX_UNDERFLOW |
                       HAL_MAC_EVENT_RX_OVERFLOW |
                       HAL_MAC_EVENT_FATAL_BUS_ERROR |
                       HAL_MAC_EVENT_ABNORMAL)) != 0U) {
        events |= IM_NET_EVENT_ERROR;
    }

    return events;
}

static void im_net_eth_state_update(im_net_eth_t *eth)
{
    if (eth == NULL) {
        return;
    }

    if (!s_im_net_eth_init_state.netif_added) {
        eth->link_state = IM_NET_LINK_STATE_RESET;
    } else if (!netif_is_up(&eth->netif)) {
        eth->link_state = IM_NET_LINK_STATE_READY;
    } else if (!netif_is_link_up(&eth->netif)) {
        eth->link_state = IM_NET_LINK_STATE_LINK_DOWN;
    } else if (im_net_has_ip4_addr(&eth->netif)) {
        eth->link_state = IM_NET_LINK_STATE_GOT_IP;
    } else {
        eth->link_state = IM_NET_LINK_STATE_LINK_UP;
    }
}

static const char *im_net_eth_link_speed_name(mac_phy_speed_t speed)
{
    switch (speed) {
    case MAC_PHY_SPEED_10M:
        return "10M";
    case MAC_PHY_SPEED_100M:
        return "100M";
    default:
        return "unknown";
    }
}

static const char *im_net_eth_link_duplex_name(mac_phy_duplex_t duplex)
{
    switch (duplex) {
    case MAC_PHY_DUPLEX_HALF:
        return "half";
    case MAC_PHY_DUPLEX_FULL:
        return "full";
    default:
        return "unknown";
    }
}

static bool im_net_eth_link_config_is_equal(const mac_phy_link_state_t *pre,
                                            const mac_phy_link_state_t *cur)
{
    return (pre->autoneg_enabled == cur->autoneg_enabled) &&
           (pre->autoneg_complete == cur->autoneg_complete) &&
           (pre->speed == cur->speed) &&
           (pre->duplex == cur->duplex) &&
           (pre->flow_control == cur->flow_control);
}

static error_code_t im_net_eth_link_state_process(im_net_eth_t *eth, uint32_t *events)
{
    error_code_t ret;
    mac_phy_link_state_t link_state;
    bool link_config_changed;
    bool link_is_up;
    bool link_config_is_equal;
    bool old_link_up;

    IM_PARAM_CHECK(eth != NULL);

    old_link_up = netif_is_link_up(&eth->netif);
    ret = im_net_eth_phy_update_link(eth);
    if (ret == IM_ERR_NOT_READY) {
        ret = IM_OK;
    } else if (ret != IM_OK) {
        if (events != NULL) {
            *events |= IM_NET_EVENT_ERROR;
        }
        eth->link_state = IM_NET_LINK_STATE_ERROR;
        return ret;
    }

    ret = im_net_eth_phy_link_state_get(eth, &link_state);
    if (ret != IM_OK) {
        if (events != NULL) {
            *events |= IM_NET_EVENT_ERROR;
        }
        eth->link_state = IM_NET_LINK_STATE_ERROR;
        return ret;
    }

    link_is_up = old_link_up && link_state.link_up;
    link_config_is_equal = im_net_eth_link_config_is_equal(&eth->last_phy_link_state,
                                                           &link_state);
    link_config_changed = s_im_net_eth_last_phy_link_state_valid &&
                          link_is_up &&
                          !link_config_is_equal;

    if (link_state.link_up) {
        (void)netifapi_netif_set_link_up(&eth->netif);
    } else {
        (void)netifapi_netif_set_link_down(&eth->netif);
    }

    if (events != NULL) {
        if (!old_link_up && link_state.link_up) {
            *events |= IM_NET_EVENT_LINK_UP;
            IM_LOGI("eth link up speed=%s duplex=%s flow_control=0x%lx",
                    im_net_eth_link_speed_name(link_state.speed),
                    im_net_eth_link_duplex_name(link_state.duplex),
                    (unsigned long)link_state.flow_control);
        } else if (old_link_up && !link_state.link_up) {
            *events |= IM_NET_EVENT_LINK_DOWN;
            IM_LOGW("eth link down");
        } else if (link_config_changed) {
            IM_LOGI("eth link changed speed=%s duplex=%s flow_control=0x%lx autoneg=%u complete=%u",
                    im_net_eth_link_speed_name(link_state.speed),
                    im_net_eth_link_duplex_name(link_state.duplex),
                    (unsigned long)link_state.flow_control,
                    (unsigned int)link_state.autoneg_enabled,
                    (unsigned int)link_state.autoneg_complete);
        }
    }

    eth->last_phy_link_state = link_state;
    s_im_net_eth_last_phy_link_state_valid = true;
    im_netif_metric_update_default();
    im_net_eth_state_update(eth);
    return IM_OK;
}

static error_code_t im_net_eth_hal_send(im_net_eth_t *eth, const uint8_t *data, uint32_t len)
{
    error_code_t ret;

    IM_PARAM_CHECK(eth != NULL);

    ret = hal_mac_transmit(&eth->hal_handle, data, len, IM_NET_ETH_TX_TIMEOUT_MS);

    if (ret != IM_OK) {
        IM_LOGD("eth tx failed ret=%d len=%lu tx_index=%lu tx_clean_index=%lu pending=%lu",
                (int)ret,
                (unsigned long)len,
                (unsigned long)eth->hal_handle.tx_index,
                (unsigned long)eth->hal_handle.tx_clean_index,
                (unsigned long)eth->hal_handle.tx_pending_count);
    }

    return ret;
}

static err_t im_net_eth_linkoutput(struct netif *netif, struct pbuf *p)
{
    im_net_eth_t *eth;
    struct pbuf *q;
    const uint8_t *frame_data;
    uint8_t *linear_buffer = NULL;
    uint32_t copied = 0U;

    if ((netif == NULL) || (p == NULL) || (netif->state == NULL)) {
        return ERR_ARG;
    }

    eth = (im_net_eth_t *)netif->state;
    if (!netif_is_up(netif) || !netif_is_link_up(netif)) {
        return ERR_RTE;
    }
    if ((p->tot_len == 0U) ||
        (p->tot_len > eth->eth_config.hw_config.mac.tx_buffer_size)) {
        return ERR_BUF;
    }

    if ((p->next == NULL) && (p->len == p->tot_len)) {
        frame_data = (const uint8_t *)p->payload;
        copied = p->tot_len;
    } else {
        linear_buffer = (uint8_t *)malloc(p->tot_len);
        if (linear_buffer == NULL) {
            return ERR_MEM;
        }

        for (q = p; q != NULL; q = q->next) {
            if ((copied + q->len) > p->tot_len) {
                free(linear_buffer);
                return ERR_BUF;
            }
            (void)memcpy(&linear_buffer[copied], q->payload, q->len);
            copied += q->len;
        }
        frame_data = linear_buffer;
    }

    {
        error_code_t ret;

        ret = im_net_eth_hal_send(eth, frame_data, copied);
        if (ret != IM_OK) {
            if (linear_buffer != NULL) {
                free(linear_buffer);
            }
            return ERR_IF;
        }
    }

    if (linear_buffer != NULL) {
        free(linear_buffer);
    }

    return ERR_OK;
}

static err_t im_net_eth_netif_init(struct netif *netif)
{
    im_net_eth_t *eth;

    if ((netif == NULL) || (netif->state == NULL)) {
        return ERR_ARG;
    }

    eth = (im_net_eth_t *)netif->state;
    netif->name[0] = IM_NET_ETH_NAME0;
    netif->name[1] = IM_NET_ETH_NAME1;
    netif->output = etharp_output;
#if LWIP_IPV6
    netif->output_ip6 = ethip6_output;
#endif
    netif->linkoutput = im_net_eth_linkoutput;
    netif->mtu = (u16_t)eth->eth_config.hw_config.mac.mtu;
    netif->hwaddr_len = HAL_MAC_ADDRESS_SIZE;
    (void)memcpy(netif->hwaddr, eth->eth_config.hw_config.mac.mac_address,
                 HAL_MAC_ADDRESS_SIZE);
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET;

#if LWIP_IGMP
    netif->flags |= NETIF_FLAG_IGMP;
#endif
#if LWIP_IPV6 && LWIP_IPV6_MLD
    netif->flags |= NETIF_FLAG_MLD6;
#endif
#if LWIP_NETIF_HOSTNAME
    netif->hostname = eth->eth_config.net.hostname;
#endif

    return ERR_OK;
}

static error_code_t im_net_eth_ip_start(im_net_eth_t *eth)
{
    err_t err;

    if (eth->eth_config.net.ipv4.ip_mode == IM_NETIF_IP_MODE_DHCP) {
        err = netifapi_dhcp_start(&eth->netif);
        if (err != ERR_OK) {
            return IM_ERR_NOT_READY;
        }
        s_im_net_eth_init_state.dhcp_started = true;
    }

    return IM_OK;
}

static void im_net_eth_ip_stop(im_net_eth_t *eth)
{
    if ((eth != NULL) && s_im_net_eth_init_state.dhcp_started) {
        (void)netifapi_dhcp_release_and_stop(&eth->netif);
        s_im_net_eth_init_state.dhcp_started = false;
    }
}

static error_code_t im_net_eth_rx_process(im_net_eth_t *eth, uint32_t *events)
{
    uint8_t *rx_frame_buffer;
    uint32_t capacity;
    uint32_t count;

    IM_PARAM_CHECK(eth != NULL);

    rx_frame_buffer = eth->rx_frame_buffer;
    capacity = eth->rx_frame_buffer_size;
    if ((rx_frame_buffer == NULL) || (capacity == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    for (count = 0U; count < IM_NET_ETH_DRAIN_LIMIT; count++) {
        struct pbuf *p;
        struct pbuf *q;
        uint32_t frame_len = capacity;
        uint32_t copied = 0U;
        error_code_t ret;

        ret = hal_mac_receive(&eth->hal_handle, rx_frame_buffer, &frame_len,
                              IM_NET_ETH_RX_TIMEOUT_MS);
        if ((ret == IM_ERR_TIMEOUT) || (ret == IM_ERR_NOT_READY)) {
            return IM_OK;
        }
        if (ret != IM_OK) {
            if (events != NULL) {
                *events |= IM_NET_EVENT_ERROR;
            }
            return ret;
        }

        p = pbuf_alloc(PBUF_RAW, (u16_t)frame_len, PBUF_POOL);
        if (p == NULL) {
            p = pbuf_alloc(PBUF_RAW, (u16_t)frame_len, PBUF_RAM);
        }
        if (p == NULL) {
            if (events != NULL) {
                *events |= IM_NET_EVENT_ERROR;
            }
            return IM_ERR_BUSY;
        }

        for (q = p; q != NULL; q = q->next) {
            (void)memcpy(q->payload, &rx_frame_buffer[copied], q->len);
            copied += q->len;
        }

        if (eth->netif.input(p, &eth->netif) != ERR_OK) {
            pbuf_free(p);
            if (events != NULL) {
                *events |= IM_NET_EVENT_ERROR;
            }
            return IM_ERR_BUSY;
        }

        if (events != NULL) {
            *events |= IM_NET_EVENT_RX;
        }
    }

    return IM_OK;
}

static error_code_t im_net_eth_tx_process(im_net_eth_t *eth, uint32_t *events)
{
    error_code_t ret;

    IM_PARAM_CHECK(eth != NULL);
    IM_PARAM_CHECK(events != NULL);

    if ((*events & IM_NET_EVENT_TX) == 0U) {
        return IM_OK;
    }

    ret = hal_mac_tx_reclaim(&eth->hal_handle);
    if ((ret != IM_OK) && (ret != IM_ERR_BUSY)) {
        IM_LOGE("eth tx reclaim failed ret=%d", (int)ret);
        *events |= IM_NET_EVENT_ERROR;
        eth->link_state = IM_NET_LINK_STATE_ERROR;
        return ret;
    }

    return IM_OK;
}

static void im_net_eth_netif_config_set(im_net_config_t *config)
{
    if (config == NULL) {
        return;
    }

    (void)memset(config, 0, sizeof(*config));
    config->type = IM_NETIF_TYPE_ETHERNET;
    config->metric = IM_NETIF_METRIC_ETHERNET;
    config->set_default = true;
    config->hostname = IM_NET_ETH_HOSTNAME;
    config->ipv4.ip_mode = IM_NETIF_IP_MODE_DHCP;
    (void)im_net_ipv4_parse(CONFIG_MIDDLEWARE_NET_ADAPTER_ETH_DNS1,
                            &config->ipv4.dns1);
    (void)im_net_ipv4_parse(CONFIG_MIDDLEWARE_NET_ADAPTER_ETH_DNS2,
                            &config->ipv4.dns2);
#if defined(CONFIG_MIDDLEWARE_NET_ADAPTER_ETH_STATIC_IP)
    config->ipv4.ip_mode = IM_NETIF_IP_MODE_STATIC;
    (void)im_net_ipv4_parse(CONFIG_MIDDLEWARE_NET_ADAPTER_ETH_IPADDR,
                            &config->ipv4.addr);
    (void)im_net_ipv4_parse(CONFIG_MIDDLEWARE_NET_ADAPTER_ETH_GWADDR,
                            &config->ipv4.gateway);
    (void)im_net_ipv4_parse(CONFIG_MIDDLEWARE_NET_ADAPTER_ETH_NETMASK,
                            &config->ipv4.netmask);
#endif
}

static void im_net_eth_hw_config_set(im_net_eth_hw_config_t *config)
{
    if (config == NULL) {
        return;
    }

    (void)memset(config, 0, sizeof(*config));
    im_net_eth_mac_addr_set(config->mac.mac_address);
    config->mac.mtu = HAL_MAC_DEFAULT_MTU;
    config->mac.speed = HAL_MAC_SPEED_100M;
    config->mac.duplex = HAL_MAC_DUPLEX_FULL;
    config->mac.mdc_clock_range = IM_NET_ETH_PHY_MDC_CLOCK_RANGE;
    config->mac.tx_dma_pbl = IM_NET_ETH_DMA_PBL;
    config->mac.rx_dma_pbl = IM_NET_ETH_DMA_PBL;
    config->mac.rx_watchdog_enable = false;
    config->mac.rx_watchdog = 0U;
    config->mac.desc_type = HAL_MAC_DESC_NORMAL;
    config->mac.desc_mode = HAL_MAC_DESC_MODE_RING;
    config->mac.tx_desc = s_im_net_eth_tx_desc;
    config->mac.rx_desc = s_im_net_eth_rx_desc;
    config->mac.tx_desc_count = IM_NET_ETH_TX_DESC_COUNT;
    config->mac.rx_desc_count = IM_NET_ETH_RX_DESC_COUNT;
    config->mac.tx_buffer = &s_im_net_eth_tx_buffer[0][0];
    config->mac.rx_buffer = &s_im_net_eth_rx_buffer[0][0];
    config->mac.tx_buffer_size = IM_NET_ETH_BUFFER_SIZE;
    config->mac.rx_buffer_size = IM_NET_ETH_BUFFER_SIZE;
    if (s_im_net_eth_phy_registered) {
        config->phy = s_im_net_eth_phy_config;
    }
}

static bool im_net_eth_phy_config_is_valid(const im_net_eth_phy_config_t *config)
{
    if ((config == NULL) || (config->phy_device == NULL)) {
        return false;
    }

    if ((config->phy_addr != IM_NET_ETH_PHY_ADDR_AUTO) &&
        (config->phy_addr > MAC_PHY_ADDR_MAX)) {
        return false;
    }

    if ((config->flow_control & ~HAL_MAC_FLOW_CONTROL_RX_TX) != 0U) {
        return false;
    }

    return im_net_eth_phy_ops_is_valid(config->phy_device->ops);
}

static bool im_net_eth_hw_config_is_valid(const im_net_eth_hw_config_t *config)
{
    if (config == NULL) {
        return false;
    }

    return hal_mac_config_is_valid(&config->mac) &&
           im_net_eth_phy_config_is_valid(&config->phy);
}

static void im_net_eth_config_set(im_net_eth_config_t *config)
{
    if (config == NULL) {
        return;
    }

    (void)memset(config, 0, sizeof(*config));
    im_net_eth_hw_config_set(&config->hw_config);
    im_net_eth_netif_config_set(&config->net);
}

static error_code_t im_net_eth_lwip_init(im_net_eth_t *eth)
{
    const im_net_config_t *net_config;
    ip4_addr_t ipaddr;
    ip4_addr_t netmask;
    ip4_addr_t gateway;
    err_t err;
    error_code_t ret;

    IM_PARAM_CHECK(eth != NULL);

    net_config = &eth->eth_config.net;

    ret = im_net_lwip_core_init();
    if (ret != IM_OK) {
        return ret;
    }

    im_net_ip_config_set(net_config, &ipaddr, &netmask, &gateway);
    im_net_dns_config_set(net_config);

    err = netifapi_netif_add(&eth->netif, &ipaddr, &netmask, &gateway,
                             eth, im_net_eth_netif_init, tcpip_input);
    if (err != ERR_OK) {
        return IM_ERR_NOT_READY;
    }

    s_im_net_eth_init_state.netif_added = true;
    s_im_net_eth_init_state.has_ipv4_addr = im_net_has_ip4_addr(&eth->netif);
#if LWIP_IPV6
    err = netifapi_netif_common(&eth->netif, im_net_ipv6_linklocal_init, NULL);
    if (err != ERR_OK) {
        (void)netifapi_netif_remove(&eth->netif);
        s_im_net_eth_init_state.netif_added = false;
        return IM_ERR_NOT_READY;
    }
    s_im_net_eth_init_state.has_ipv6_addr = im_net_has_ip6_addr(&eth->netif);
#endif
    if ((net_config->ipv4.ip_mode == IM_NETIF_IP_MODE_STATIC) &&
        (s_im_net_eth_init_state.has_ipv4_addr || s_im_net_eth_init_state.has_ipv6_addr)) {
        im_net_eth_ip_info_log("static", &eth->netif);
    }
    (void)im_netif_metric_init();

    ret = im_netif_metric_set(&eth->netif, net_config->type, net_config->metric);
    if (ret != IM_OK) {
        (void)netifapi_netif_remove(&eth->netif);
        s_im_net_eth_init_state.netif_added = false;
        return ret;
    }

    if (net_config->set_default) {
        (void)netifapi_netif_set_default(&eth->netif);
    }

    return IM_OK;
}

static error_code_t im_net_eth_hw_deinit(im_net_eth_t *eth)
{
    error_code_t ret = IM_OK;
    error_code_t deinit_ret;

    if (eth == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (s_im_net_eth_init_state.hal_initialized) {
        deinit_ret = hal_mac_deinit(&eth->hal_handle);
        if (deinit_ret == IM_OK) {
            s_im_net_eth_init_state.phy_initialized = false;
            s_im_net_eth_init_state.hal_initialized = false;
        } else {
            ret = deinit_ret;
        }
    }

    return ret;
}

static error_code_t im_net_eth_hw_init(im_net_eth_t *eth)
{
    error_code_t ret;

    IM_PARAM_CHECK(eth != NULL);
    IM_PARAM_CHECK(im_net_eth_hw_config_is_valid(&eth->eth_config.hw_config));

    ret = hal_mac_handle_init(&eth->hal_handle);
    if (ret != IM_OK) {
        IM_LOGE("eth hal handle init failed ret=%d", (int)ret);
        return ret;
    }

    eth->hal_handle.config = eth->eth_config.hw_config.mac;

    ret = hal_mac_init(&eth->hal_handle);
    if (ret != IM_OK) {
        IM_LOGE("eth hal init failed ret=%d", (int)ret);
        goto fail;
    }
    s_im_net_eth_init_state.hal_initialized = true;

    ret = im_net_eth_phy_init(eth);
    if (ret != IM_OK) {
        goto fail;
    }
    s_im_net_eth_init_state.phy_initialized = true;

    return IM_OK;

fail:
    (void)im_net_eth_hw_deinit(eth);
    return ret;
}

static void im_net_eth_thread_stop(im_net_eth_t *eth)
{
    if (eth == NULL) {
        return;
    }

    if (eth->eth_thread == NULL) {
        s_eth_work_thread_state = IM_NET_ETH_WORK_THREAD_STOPPED;
        return;
    }

    s_eth_work_thread_state = IM_NET_ETH_WORK_THREAD_EXIT_REQUESTED;
    os_thread_waiter_wakeup(&eth->eth_waiter);
    (void)os_thread_join(eth->eth_thread, NULL);
    eth->eth_thread = NULL;
    s_eth_work_thread_state = IM_NET_ETH_WORK_THREAD_STOPPED;
}

static void im_net_eth_irq_release(im_net_eth_t *eth)
{
    if ((eth == NULL) || !s_im_net_eth_init_state.irq_requested) {
        return;
    }

    (void)sys_irq_disable((uint32_t)IRQ_GMAC);
    (void)sys_irq_release((uint32_t)IRQ_GMAC);
    s_im_net_eth_init_state.irq_requested = false;
}

static error_code_t im_net_eth_stop_internal(im_net_eth_t *eth)
{
    uint32_t events = IM_NET_EVENT_LINK_DOWN | IM_NET_EVENT_LOST_IPV4;
    error_code_t ret;

    IM_PARAM_CHECK(eth != NULL);
    IM_PARAM_CHECK(s_im_net_eth_init_state.netif_added);

    im_net_eth_thread_stop(eth);
    im_net_eth_irq_release(eth);
    im_net_eth_ip_stop(eth);
    (void)netifapi_netif_set_link_down(&eth->netif);
    (void)netifapi_netif_set_down(&eth->netif);
    ret = hal_mac_stop(&eth->hal_handle);
    if (ret != IM_OK) {
        eth->link_state = IM_NET_LINK_STATE_ERROR;
        im_net_eth_event_dispatch(eth, IM_NET_EVENT_ERROR);
        return ret;
    }

    if (s_im_net_eth_init_state.has_ipv6_addr) {
        events |= IM_NET_EVENT_LOST_IPV6;
    }

    eth->link_state = IM_NET_LINK_STATE_READY;
    s_im_net_eth_init_state.has_ipv4_addr = false;
    s_im_net_eth_init_state.has_ipv6_addr = false;
    im_netif_metric_update_default();
    im_net_eth_event_dispatch(eth, events);
    return IM_OK;
}

static error_code_t im_net_eth_process(im_net_eth_t *eth, bool poll_link)
{
    error_code_t ret;
    uint32_t events;

    IM_PARAM_CHECK(eth != NULL);
    IM_PARAM_CHECK(s_im_net_eth_init_state.netif_added);

    events = im_net_eth_event_pending_get(eth);

    /*
     * Sample the PHY only when the fixed poll tick elapsed. RX/TX still wake
     * the worker between ticks, but they must not rewrite the MAC link config.
     */
    if (poll_link) {
        ret = im_net_eth_link_state_process(eth, &events);
        if (ret != IM_OK) {
            goto out;
        }
    }

    ret = im_net_eth_tx_process(eth, &events);
    if (ret != IM_OK) {
        goto out;
    }

    ret = im_net_eth_rx_process(eth, &events);
    if (ret != IM_OK) {
        goto out;
    }

    im_net_ip_event_update(&eth->netif,
                           &s_im_net_eth_init_state.has_ipv4_addr,
                           &s_im_net_eth_init_state.has_ipv6_addr,
                           &events);
    if ((events & (IM_NET_EVENT_GOT_IPV4 | IM_NET_EVENT_GOT_IPV6)) != 0U) {
        im_net_eth_ip_info_log("got", &eth->netif);
    }
    im_net_eth_state_update(eth);

out:
    im_net_eth_event_dispatch(eth, events);
    return ret;
}

static uint32_t im_net_eth_irq_handler(im_net_eth_t *eth)
{
    uint32_t hal_events;
    uint32_t events;

    if (eth == NULL) {
        return IM_NET_EVENT_NONE;
    }

    hal_events = hal_mac_irq_handler(&eth->hal_handle);
    events = im_net_eth_convert_hal_events(hal_events);
    if ((events & IM_NET_EVENT_ERROR) != 0U) {
        eth->link_state = IM_NET_LINK_STATE_ERROR;
    }
    im_net_eth_event_pending_set(eth, events);

    return events;
}

static void im_net_eth_work_thread(void *data)
{
    im_net_eth_t *eth = (im_net_eth_t *)data;
    uint32_t last_link_poll_ms = sys_time_get_ms();

    while ((eth != NULL) && (s_eth_work_thread_state == IM_NET_ETH_WORK_THREAD_RUNNING)) {
        uint32_t now_ms = sys_time_get_ms();
        uint32_t elapsed_ms = (uint32_t)(now_ms - last_link_poll_ms);
        bool poll_link = elapsed_ms >= IM_NET_ETH_LINK_POLL_INTERVAL_MS;
        uint32_t wait_ms;

        if (poll_link) {
            last_link_poll_ms = now_ms;
        }

        (void)im_net_eth_process(eth, poll_link);

        /*
         * Sleep only until the next PHY sample is due. RX/TX interrupts wake
         * the worker earlier; those rounds skip the PHY and drain the ring.
         */
        elapsed_ms = (uint32_t)(sys_time_get_ms() - last_link_poll_ms);
        wait_ms = (elapsed_ms >= IM_NET_ETH_LINK_POLL_INTERVAL_MS) ?
                  1U : (IM_NET_ETH_LINK_POLL_INTERVAL_MS - elapsed_ms);
        (void)os_thread_waiter_wait_timeout(&eth->eth_waiter, wait_ms);
    }

    s_eth_work_thread_state = IM_NET_ETH_WORK_THREAD_STOPPED;
}

static void im_net_eth_irq_callback(uint32_t irq_id, void *user_ctx)
{
    im_net_eth_t *eth = (im_net_eth_t *)user_ctx;
    uint32_t events;

    (void)irq_id;

    events = im_net_eth_irq_handler(eth);
    if ((eth != NULL) && ((events & IM_NET_ETH_SERVICE_WAKE_EVENTS) != IM_NET_EVENT_NONE)) {
        os_thread_waiter_wakeup(&eth->eth_waiter);
    }
}

static error_code_t im_net_eth_request_irq(im_net_eth_t *eth)
{
    error_code_t ret;

    IM_PARAM_CHECK(eth != NULL);

    if (s_im_net_eth_init_state.irq_requested) {
        return IM_OK;
    }

    ret = sys_irq_request((uint32_t)IRQ_GMAC, im_net_eth_irq_callback, "im_net_eth", eth);
    if (ret != IM_OK) {
        return ret;
    }

    ret = sys_irq_set_priority((uint32_t)IRQ_GMAC, (hal_plic_priority_t)IM_NET_ETH_IRQ_PRIORITY);
    if (ret != IM_OK) {
        (void)sys_irq_release((uint32_t)IRQ_GMAC);
        return ret;
    }

    ret = sys_irq_enable((uint32_t)IRQ_GMAC);
    if (ret != IM_OK) {
        (void)sys_irq_release((uint32_t)IRQ_GMAC);
        return ret;
    }

    s_im_net_eth_init_state.irq_requested = true;
    return IM_OK;
}

static error_code_t im_net_eth_work_thread_start(im_net_eth_t *eth)
{
    IM_PARAM_CHECK(eth != NULL);

    if (eth->eth_thread != NULL) {
        return IM_OK;
    }

    os_thread_waiter_init(&eth->eth_waiter);
    s_eth_work_thread_state = IM_NET_ETH_WORK_THREAD_RUNNING;
    eth->eth_thread = os_thread_create("eth", IM_NET_ETH_WORK_THREAD_STACK_SIZE,
                                    im_net_eth_work_thread, eth);
    if (eth->eth_thread == NULL) {
        s_eth_work_thread_state = IM_NET_ETH_WORK_THREAD_STOPPED;
        return IM_ERR_BUSY;
    }

    os_thread_set_priority(eth->eth_thread, OS_priority_high);

    return IM_OK;
}

error_code_t im_net_eth_register_phy(const im_net_eth_phy_config_t *config)
{
    IM_PARAM_CHECK(config != NULL);

    if (s_im_net_eth_init_state.all_initialized) {
        return IM_ERR_BUSY;
    }

    if (!im_net_eth_phy_config_is_valid(config)) {
        return IM_ERR_INVALID_PARAM;
    }

    s_im_net_eth_phy_config = *config;
    s_im_net_eth_phy_registered = true;
    return IM_OK;
}

error_code_t im_net_eth_register_callback(im_net_eth_event_callback_t callback,
                                          void *user_data)
{
    if (!s_im_net_eth_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    s_im_net_eth.event_callback = callback;
    s_im_net_eth.event_user_data = user_data;
    return IM_OK;
}

error_code_t im_net_eth_mac_addr_get(uint8_t *addr_out, uint32_t addr_size)
{
    IM_PARAM_CHECK(addr_out != NULL);
    IM_PARAM_CHECK(addr_size >= HAL_MAC_ADDRESS_SIZE);

    if (!s_im_net_eth_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    (void)memcpy(addr_out,
                 s_im_net_eth.eth_config.hw_config.mac.mac_address,
                 HAL_MAC_ADDRESS_SIZE);
    return IM_OK;
}

error_code_t im_net_eth_ip_get(im_net_ipv4_addr_t *info_out)
{
    const im_net_eth_t *eth;

    IM_PARAM_CHECK(info_out != NULL);

    if (!s_im_net_eth_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    eth = &s_im_net_eth;
    info_out->ip_mode = eth->eth_config.net.ipv4.ip_mode;
    info_out->addr = im_net_ip4_to_u32(netif_ip4_addr(&eth->netif));
    info_out->netmask = im_net_ip4_to_u32(netif_ip4_netmask(&eth->netif));
    info_out->gateway = im_net_ip4_to_u32(netif_ip4_gw(&eth->netif));
    info_out->dns1 = eth->eth_config.net.ipv4.dns1;
    info_out->dns2 = eth->eth_config.net.ipv4.dns2;

    return IM_OK;
}

error_code_t im_net_eth_ipv6_addr_get(im_net_ipv6_addr_t *addr_out,
                                      uint32_t addr_count,
                                      uint32_t *actual_count_out)
{
#if LWIP_IPV6
    const struct netif *netif;
    uint32_t copied = 0U;
    uint32_t i;

    IM_PARAM_CHECK(addr_out != NULL);
    IM_PARAM_CHECK(actual_count_out != NULL);
    IM_PARAM_CHECK(addr_count > 0U);

    if (!s_im_net_eth_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    netif = &s_im_net_eth.netif;
    for (i = 0U; (i < LWIP_IPV6_NUM_ADDRESSES) && (copied < addr_count); i++) {
        uint8_t state = netif_ip6_addr_state(netif, i);

        if (ip6_addr_isinvalid(state)) {
            continue;
        }

        im_net_eth_ip6_to_bytes(netif_ip6_addr(netif, i), addr_out[copied].addr);
        addr_out[copied].index = (uint8_t)i;
        addr_out[copied].state = im_net_eth_ipv6_state_convert(state);
        copied++;
    }

    *actual_count_out = copied;
    return IM_OK;
#else
    (void)addr_out;
    (void)addr_count;
    (void)actual_count_out;
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t im_net_eth_link_state_get(im_net_eth_link_info_t *info_out)
{
    const mac_phy_link_state_t *phy_state;

    IM_PARAM_CHECK(info_out != NULL);

    if (!s_im_net_eth_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    phy_state = &s_im_net_eth.phy_link_state;
    info_out->state = s_im_net_eth.link_state;
    info_out->link_up = phy_state->link_up;
    info_out->autoneg_enabled = phy_state->autoneg_enabled;
    info_out->autoneg_complete = phy_state->autoneg_complete;
    info_out->speed = phy_state->link_up ?
        (hal_mac_speed_t)phy_state->speed :
        HAL_MAC_SPEED_UNKNOWN;
    info_out->duplex = phy_state->link_up ?
        (hal_mac_duplex_t)phy_state->duplex :
        HAL_MAC_DUPLEX_UNKNOWN;
    info_out->flow_control = phy_state->link_up ?
        (hal_mac_flow_control_t)phy_state->flow_control :
        HAL_MAC_FLOW_CONTROL_NONE;

    return IM_OK;
}

error_code_t im_net_eth_phy_addr_get(uint8_t *addr_out)
{
    uint8_t phy_addr;

    IM_PARAM_CHECK(addr_out != NULL);

    if (!s_im_net_eth_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    phy_addr = s_im_net_eth.eth_config.hw_config.phy.phy_addr;
    if (phy_addr > MAC_PHY_ADDR_MAX) {
        return IM_ERR_INVALID_PARAM;
    }

    *addr_out = phy_addr;
    return IM_OK;
}

error_code_t im_net_eth_phy_read(uint8_t reg_addr, uint16_t *data_out)
{
    const im_net_eth_phy_config_t *phy;

    IM_PARAM_CHECK(data_out != NULL);

    if (!s_im_net_eth_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    phy = &s_im_net_eth.eth_config.hw_config.phy;
    IM_PARAM_CHECK(s_im_net_eth_init_state.phy_initialized);
    IM_PARAM_CHECK(phy->phy_addr <= MAC_PHY_ADDR_MAX);

    return hal_mac_mdio_read(&s_im_net_eth.hal_handle,
                             phy->phy_addr,
                             reg_addr,
                             data_out,
                             phy->mdio_timeout_ms);
}

error_code_t im_net_eth_phy_write(uint8_t reg_addr, uint16_t data)
{
    const im_net_eth_phy_config_t *phy;

    if (!s_im_net_eth_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    phy = &s_im_net_eth.eth_config.hw_config.phy;
    IM_PARAM_CHECK(s_im_net_eth_init_state.phy_initialized);
    IM_PARAM_CHECK(phy->phy_addr <= MAC_PHY_ADDR_MAX);

    return hal_mac_mdio_write(&s_im_net_eth.hal_handle,
                              phy->phy_addr,
                              reg_addr,
                              data,
                              phy->mdio_timeout_ms);
}

error_code_t im_net_eth_init(void)
{
    im_net_eth_t *eth = &s_im_net_eth;
    hal_mac_config_t *mac_config;
    im_net_config_t *net_config;
    error_code_t ret;

    if (s_im_net_eth_init_state.all_initialized) {
        return IM_OK;
    }

    (void)memset(eth, 0, sizeof(*eth));
    im_net_eth_init_state_reset();

    im_net_eth_config_set(&eth->eth_config);
    eth->link_state = IM_NET_LINK_STATE_RESET;
    if (!s_im_net_eth_phy_registered) {
        IM_LOGE("eth phy is not registered");
        eth->link_state = IM_NET_LINK_STATE_ERROR;
        return IM_ERR_NOT_READY;
    }

    mac_config = &eth->eth_config.hw_config.mac;
    net_config = &eth->eth_config.net;
    IM_PARAM_CHECK(mac_config->rx_buffer_size > 0U);
    IM_PARAM_CHECK(mac_config->tx_buffer_size > 0U);
    IM_PARAM_CHECK(net_config->type == IM_NETIF_TYPE_ETHERNET);
    IM_PARAM_CHECK(net_config->ipv4.ip_mode <= IM_NETIF_IP_MODE_AUTOIP);

    eth->rx_frame_buffer_size = mac_config->rx_buffer_size;
    eth->rx_frame_buffer = (uint8_t *)malloc(eth->rx_frame_buffer_size);
    if (eth->rx_frame_buffer == NULL) {
        ret = IM_ERR_BUSY;
        goto fail;
    }

    ret = im_net_eth_hw_init(eth);
    if (ret != IM_OK) {
        goto fail;
    }

    ret = im_net_eth_lwip_init(eth);
    if (ret != IM_OK) {
        goto fail;
    }

    eth->link_state = IM_NET_LINK_STATE_READY;
    s_im_net_eth_init_state.all_initialized = true;
    return IM_OK;

fail:
    if (s_im_net_eth_init_state.netif_added) {
        (void)im_netif_metric_clear(&eth->netif);
        (void)netifapi_netif_remove(&eth->netif);
        s_im_net_eth_init_state.netif_added = false;
    }

    if (s_im_net_eth_init_state.hal_initialized) {
        (void)im_net_eth_hw_deinit(eth);
    }

    if (eth->rx_frame_buffer != NULL) {
        free(eth->rx_frame_buffer);
        eth->rx_frame_buffer = NULL;
        eth->rx_frame_buffer_size = 0U;
    }

    eth->link_state = IM_NET_LINK_STATE_ERROR;
    return ret;
}

error_code_t im_net_eth_deinit(void)
{
    im_net_eth_t *eth;
    error_code_t ret;

    if (!s_im_net_eth_init_state.all_initialized) {
        return IM_OK;
    }

    eth = &s_im_net_eth;
    ret = im_net_eth_stop();
    if (ret != IM_OK) {
        return ret;
    }

    if (s_im_net_eth_init_state.netif_added) {
        (void)im_netif_metric_clear(&eth->netif);
        (void)netifapi_netif_remove(&eth->netif);
        s_im_net_eth_init_state.netif_added = false;
    }

    ret = IM_OK;
    if (s_im_net_eth_init_state.hal_initialized) {
        ret = im_net_eth_hw_deinit(eth);
    }
    if (eth->rx_frame_buffer != NULL) {
        free(eth->rx_frame_buffer);
        eth->rx_frame_buffer = NULL;
        eth->rx_frame_buffer_size = 0U;
    }
    if (ret == IM_OK) {
        eth->link_state = IM_NET_LINK_STATE_RESET;
        im_net_eth_init_state_reset();
    } else {
        eth->link_state = IM_NET_LINK_STATE_ERROR;
        im_net_eth_event_dispatch(eth, IM_NET_EVENT_ERROR);
    }

    im_netif_metric_update_default();
    return ret;
}

error_code_t im_net_eth_start(void)
{
    im_net_eth_t *eth;
    error_code_t ret;
    uint32_t events = IM_NET_EVENT_NONE;

    if (!s_im_net_eth_init_state.all_initialized) {
        ret = im_net_eth_init();
        if (ret != IM_OK) {
            return ret;
        }
    }

    if (im_net_state_is_started(s_im_net_eth.link_state)) {
        return IM_OK;
    }

    if (s_im_net_eth.link_state != IM_NET_LINK_STATE_READY) {
        return IM_ERR_NOT_READY;
    }

    eth = &s_im_net_eth;
    IM_PARAM_CHECK(s_im_net_eth_init_state.netif_added);

    ret = hal_mac_start(&eth->hal_handle);
    if (ret != IM_OK) {
        eth->link_state = IM_NET_LINK_STATE_ERROR;
        im_net_eth_event_dispatch(eth, IM_NET_EVENT_ERROR);
        return ret;
    }

    if (netifapi_netif_set_up(&eth->netif) != ERR_OK) {
        ret = IM_ERR_NOT_READY;
        events |= IM_NET_EVENT_ERROR;
        goto rollback;
    }

    ret = im_net_eth_link_state_process(eth, &events);
    if (ret != IM_OK) {
        goto rollback;
    }

    ret = im_net_eth_ip_start(eth);
    if (ret != IM_OK) {
        events |= IM_NET_EVENT_ERROR;
        goto rollback;
    }

    eth->link_state = IM_NET_LINK_STATE_STARTED;
    im_net_eth_state_update(eth);
    im_net_ip_event_update(&eth->netif,
                           &s_im_net_eth_init_state.has_ipv4_addr,
                           &s_im_net_eth_init_state.has_ipv6_addr,
                           &events);
    if ((events & (IM_NET_EVENT_GOT_IPV4 | IM_NET_EVENT_GOT_IPV6)) != 0U) {
        im_net_eth_ip_info_log("got", &eth->netif);
    }
    im_net_eth_event_dispatch(eth, events);
    events = IM_NET_EVENT_NONE;

    ret = im_net_eth_request_irq(eth);
    if (ret != IM_OK) {
        events |= IM_NET_EVENT_ERROR;
        goto rollback;
    }

    ret = im_net_eth_work_thread_start(eth);
    if (ret != IM_OK) {
        events |= IM_NET_EVENT_ERROR;
        goto rollback;
    }

    os_thread_waiter_wakeup(&eth->eth_waiter);
    return IM_OK;

rollback:
    if ((events & IM_NET_EVENT_ERROR) == 0U) {
        events |= IM_NET_EVENT_ERROR;
    }
    im_net_eth_event_dispatch(eth, events);
    (void)im_net_eth_stop_internal(eth);
    return ret;
}

error_code_t im_net_eth_stop(void)
{
    if (!s_im_net_eth_init_state.all_initialized) {
        return IM_OK;
    }

    if (s_im_net_eth.link_state == IM_NET_LINK_STATE_READY) {
        return IM_OK;
    }

    return im_net_eth_stop_internal(&s_im_net_eth);
}
