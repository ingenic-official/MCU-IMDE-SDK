/**
 * @file im_net_common.c
 * @brief Common lwIP helpers shared by network adapters.
 */
#include "im_net_common.h"

#include "im_check.h"
#include "im_log.h"
#include "lwip/dns.h"
#include "lwip/tcpip.h"
#include "os/os.h"
#include "os/thread_waiter.h"

#if defined(CONFIG_MIDDLEWARE_NET_LWIP_TELNET_AUTOSTART)
#include "telnet/im_telnet.h"
#endif

#if LWIP_IPV6
#include "lwip/ethip6.h"
#endif

#define IM_NET_LWIP_INIT_TIMEOUT_MS 5000U

static bool s_lwip_initialized;
static thread_waiter_t s_lwip_init_waiter;
static DEFINE_MUTEX(s_lwip_init_lock);

static void im_net_lwip_init_done(void *arg)
{
    thread_waiter_t *waiter = (thread_waiter_t *)arg;

    if (waiter != NULL) {
        os_thread_waiter_wakeup(waiter);
    }
}

error_code_t im_net_ipv4_parse(const char *text, uint32_t *addr_out)
{
    uint32_t value = 0U;
    uint32_t octet = 0U;
    uint32_t octet_count = 0U;
    const char *cursor;

    IM_PARAM_CHECK(text != NULL);
    IM_PARAM_CHECK(addr_out != NULL);

    cursor = text;
    while (*cursor != '\0') {
        if ((*cursor >= '0') && (*cursor <= '9')) {
            octet = (octet * 10U) + (uint32_t)(*cursor - '0');
            if (octet > 255U) {
                return IM_ERR_INVALID_PARAM;
            }
        } else if (*cursor == '.') {
            if (octet_count >= 3U) {
                return IM_ERR_INVALID_PARAM;
            }
            value = (value << 8U) | octet;
            octet = 0U;
            octet_count++;
        } else {
            return IM_ERR_INVALID_PARAM;
        }
        cursor++;
    }

    if (octet_count != 3U) {
        return IM_ERR_INVALID_PARAM;
    }

    *addr_out = (value << 8U) | octet;
    return IM_OK;
}

void im_net_ip4_from_u32(ip4_addr_t *addr, uint32_t value)
{
    IP4_ADDR(addr,
             (uint8_t)((value >> 24U) & 0xFFU),
             (uint8_t)((value >> 16U) & 0xFFU),
             (uint8_t)((value >> 8U) & 0xFFU),
             (uint8_t)(value & 0xFFU));
}

uint32_t im_net_ip4_to_u32(const ip4_addr_t *addr)
{
    if (addr == NULL) {
        return 0U;
    }

    return ((uint32_t)ip4_addr1(addr) << 24U) |
           ((uint32_t)ip4_addr2(addr) << 16U) |
           ((uint32_t)ip4_addr3(addr) << 8U) |
           (uint32_t)ip4_addr4(addr);
}

bool im_net_has_ip4_addr(const struct netif *netif)
{
    const ip4_addr_t *ipaddr;
    const ip4_addr_t *netmask;
    const ip4_addr_t *gateway;

    if (netif == NULL) {
        return false;
    }

    ipaddr = netif_ip4_addr(netif);
    netmask = netif_ip4_netmask(netif);
    gateway = netif_ip4_gw(netif);

    return !ip4_addr_isany_val(*ipaddr) &&
           !ip4_addr_isany_val(*netmask) &&
           !ip4_addr_isany_val(*gateway) &&
           ip4_addr_netmask_valid(netmask->addr);
}

bool im_net_has_ip6_addr(const struct netif *netif)
{
#if LWIP_IPV6
    uint32_t i;

    if (netif == NULL) {
        return false;
    }

    for (i = 0U; i < LWIP_IPV6_NUM_ADDRESSES; i++) {
        if (ip6_addr_isvalid(netif_ip6_addr_state(netif, i))) {
            return true;
        }
    }
#else
    (void)netif;
#endif

    return false;
}

void im_net_ipv6_linklocal_init(struct netif *netif)
{
#if LWIP_IPV6
    if (netif == NULL) {
        return;
    }

    netif_create_ip6_linklocal_address(netif, 1);
#if LWIP_IPV6_AUTOCONFIG
    netif_set_ip6_autoconfig_enabled(netif, 1);
#endif
#else
    (void)netif;
#endif
}

void im_net_dns_config_set(const im_net_config_t *config)
{
    ip_addr_t dns_addr;

    if (config == NULL) {
        return;
    }

    LOCK_TCPIP_CORE();
    if (config->ipv4.dns1 != 0U) {
        ip_addr_set_ip4_u32_val(dns_addr, config->ipv4.dns1);
        dns_setserver(0, &dns_addr);
    } else {
        dns_setserver(0, NULL);
    }

    if (config->ipv4.dns2 != 0U) {
        ip_addr_set_ip4_u32_val(dns_addr, config->ipv4.dns2);
        dns_setserver(1, &dns_addr);
    } else {
        dns_setserver(1, NULL);
    }
    UNLOCK_TCPIP_CORE();
}

void im_net_ip_config_set(const im_net_config_t *config,
                          ip4_addr_t *ipaddr,
                          ip4_addr_t *netmask,
                          ip4_addr_t *gateway)
{
    if ((config != NULL) &&
        (config->ipv4.ip_mode == IM_NETIF_IP_MODE_STATIC)) {
        im_net_ip4_from_u32(ipaddr, config->ipv4.addr);
        im_net_ip4_from_u32(netmask, config->ipv4.netmask);
        im_net_ip4_from_u32(gateway, config->ipv4.gateway);
    } else {
        ip4_addr_set_zero(ipaddr);
        ip4_addr_set_zero(netmask);
        ip4_addr_set_zero(gateway);
    }
}

void im_net_ip_event_update(const struct netif *netif,
                            bool *has_ipv4_addr,
                            bool *has_ipv6_addr,
                            uint32_t *events)
{
    bool has_ipv4;
    bool has_ipv6;

    if ((netif == NULL) || (has_ipv4_addr == NULL) ||
        (has_ipv6_addr == NULL) || (events == NULL)) {
        return;
    }

    has_ipv4 = im_net_has_ip4_addr(netif);
    if (has_ipv4 != *has_ipv4_addr) {
        *events |= has_ipv4 ? IM_NET_EVENT_GOT_IPV4 : IM_NET_EVENT_LOST_IPV4;
        *has_ipv4_addr = has_ipv4;
    }

    has_ipv6 = im_net_has_ip6_addr(netif);
    if (has_ipv6 != *has_ipv6_addr) {
        *events |= has_ipv6 ? IM_NET_EVENT_GOT_IPV6 : IM_NET_EVENT_LOST_IPV6;
        *has_ipv6_addr = has_ipv6;
    }
}

bool im_net_state_is_started(im_net_link_state_t state)
{
    return (state == IM_NET_LINK_STATE_STARTED) ||
           (state == IM_NET_LINK_STATE_LINK_DOWN) ||
           (state == IM_NET_LINK_STATE_LINK_UP) ||
           (state == IM_NET_LINK_STATE_GOT_IP);
}

bool im_net_lwip_is_initialized(void)
{
    return s_lwip_initialized;
}

error_code_t im_net_lwip_core_init(void)
{
    error_code_t ret = IM_OK;

    /* Serialize first-time initialization: adapters and middleware (for example
       a telnet autostart) may call this concurrently. Later callers block here
       and then observe s_lwip_initialized. */
    os_mutex_lock(&s_lwip_init_lock);

    if (!s_lwip_initialized) {
        os_thread_waiter_init(&s_lwip_init_waiter);
        if (s_lwip_init_waiter.native_handle == NULL) {
            ret = IM_ERR_NO_MEMORY;
        } else {
            tcpip_init(im_net_lwip_init_done, &s_lwip_init_waiter);
            if (os_thread_waiter_wait_timeout(&s_lwip_init_waiter,
                                           IM_NET_LWIP_INIT_TIMEOUT_MS) != 0) {
                IM_LOGE("lwIP core init timeout");
                ret = IM_ERR_TIMEOUT;
            } else {
                s_lwip_initialized = true;
            }
        }
    }

    os_mutex_unlock(&s_lwip_init_lock);

#if defined(CONFIG_MIDDLEWARE_NET_LWIP_TELNET_AUTOSTART)
    /* The TCP/IP stack is usable now: let network services that are configured
       to listen at boot start (im_telnet_start() only binds a port, so this
       works before a netif is up). */
    if (s_lwip_initialized) {
        im_telnet_core_ready();
    }
#endif

    return ret;
}
