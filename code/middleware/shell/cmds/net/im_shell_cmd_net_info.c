#include "../../im_shell_internal.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "lwip/dns.h"
#include "lwip/ip4_addr.h"
#include "lwip/ip6_addr.h"
#include "lwip/ip_addr.h"
#include "lwip/netif.h"
#include "lwip/opt.h"
#include "lwip/tcpip.h"

#define IM_SHELL_NET_INFO_NAME_SIZE 16U

static void im_shell_cmd_net_info_help(void)
{
    im_shell_printf("usage: net_info\r\n");
}

static bool im_shell_cmd_net_info_format_name(const struct netif *netif,
                                              char *name,
                                              uint32_t name_size)
{
    int ret;

    if ((netif == NULL) || (name == NULL) || (name_size == 0U)) {
        return false;
    }

    ret = snprintf(name,
                   name_size,
                   "%c%c%lu",
                   netif->name[0],
                   netif->name[1],
                   (unsigned long)netif->num);

    return (ret >= 0) && ((uint32_t)ret < name_size);
}

static const char *im_shell_cmd_net_info_bool_name(bool value)
{
    return value ? "yes" : "no";
}

static void im_shell_cmd_net_info_print_flags(uint8_t flags)
{
    im_shell_printf("  flags  : 0x%02lx", (unsigned long)flags);

    if ((flags & NETIF_FLAG_UP) != 0U) {
        im_shell_printf(" UP");
    }
    if ((flags & NETIF_FLAG_LINK_UP) != 0U) {
        im_shell_printf(" LINK_UP");
    }
    if ((flags & NETIF_FLAG_BROADCAST) != 0U) {
        im_shell_printf(" BROADCAST");
    }
    if ((flags & NETIF_FLAG_ETHARP) != 0U) {
        im_shell_printf(" ETHARP");
    }
    if ((flags & NETIF_FLAG_ETHERNET) != 0U) {
        im_shell_printf(" ETHERNET");
    }
    if ((flags & NETIF_FLAG_IGMP) != 0U) {
        im_shell_printf(" IGMP");
    }
    if ((flags & NETIF_FLAG_MLD6) != 0U) {
        im_shell_printf(" MLD6");
    }

    im_shell_printf("\r\n");
}

static void im_shell_cmd_net_info_print_hwaddr(const struct netif *netif)
{
    uint8_t i;

    im_shell_printf("  mac    : ");
    if (netif->hwaddr_len == 0U) {
        im_shell_printf("none\r\n");
        return;
    }

    for (i = 0U; i < netif->hwaddr_len; i++) {
        if (i > 0U) {
            im_shell_printf(":");
        }
        im_shell_printf("%02lx", (unsigned long)netif->hwaddr[i]);
    }
    im_shell_printf("\r\n");
}

#if LWIP_IPV4
static void im_shell_cmd_net_info_print_ipv4(const struct netif *netif)
{
    char ip[IP4ADDR_STRLEN_MAX];
    char netmask[IP4ADDR_STRLEN_MAX];
    char gateway[IP4ADDR_STRLEN_MAX];

    (void)ip4addr_ntoa_r(netif_ip4_addr(netif), ip, sizeof(ip));
    (void)ip4addr_ntoa_r(netif_ip4_netmask(netif), netmask, sizeof(netmask));
    (void)ip4addr_ntoa_r(netif_ip4_gw(netif), gateway, sizeof(gateway));

    im_shell_printf("  ipv4   : ip=%s netmask=%s gw=%s\r\n",
                    ip,
                    netmask,
                    gateway);
}
#endif

#if LWIP_IPV6
static const char *im_shell_cmd_net_info_ip6_state_name(uint8_t state)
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

static void im_shell_cmd_net_info_print_ipv6(const struct netif *netif)
{
    uint32_t i;
    bool printed = false;

    for (i = 0U; i < LWIP_IPV6_NUM_ADDRESSES; i++) {
        uint8_t state = netif_ip6_addr_state(netif, i);
        char addr[IP6ADDR_STRLEN_MAX];

        if (ip6_addr_isinvalid(state)) {
            continue;
        }

        (void)ip6addr_ntoa_r(netif_ip6_addr(netif, i), addr, sizeof(addr));
        im_shell_printf("  ipv6[%lu]: %s %s\r\n",
                        (unsigned long)i,
                        addr,
                        im_shell_cmd_net_info_ip6_state_name(state));
        printed = true;
    }

    if (!printed) {
        im_shell_printf("  ipv6   : none\r\n");
    }
}
#endif

#if LWIP_DNS
static void im_shell_cmd_net_info_print_dns(void)
{
    uint32_t index;
    bool printed = false;

    for (index = 0U; index < DNS_MAX_SERVERS; index++) {
        const ip_addr_t *dns_addr = dns_getserver((u8_t)index);
        char addr[IPADDR_STRLEN_MAX];

        if ((dns_addr == NULL) || ip_addr_isany(dns_addr)) {
            continue;
        }

        (void)ipaddr_ntoa_r(dns_addr, addr, sizeof(addr));
        im_shell_printf("dns[%lu] : %s\r\n",
                        (unsigned long)index,
                        addr);
        printed = true;
    }

    if (!printed) {
        im_shell_printf("dns    : none\r\n");
    }
}
#else
static void im_shell_cmd_net_info_print_dns(void)
{
    im_shell_printf("dns    : disabled\r\n");
}
#endif

static uint32_t im_shell_cmd_net_info_print(void)
{
    struct netif *netif;
    uint32_t count = 0U;

    NETIF_FOREACH(netif) {
        char name[IM_SHELL_NET_INFO_NAME_SIZE];

        if (!im_shell_cmd_net_info_format_name(netif, name, sizeof(name))) {
            im_shell_printf("net_info: netif name truncated\r\n");
        }
        im_shell_printf("%s%s\r\n",
                        name,
                        (netif == netif_default) ? " (default)" : "");
        im_shell_printf("  state  : up=%s link=%s mtu=%lu\r\n",
                        im_shell_cmd_net_info_bool_name(netif_is_up(netif) != 0U),
                        im_shell_cmd_net_info_bool_name(netif_is_link_up(netif) != 0U),
                        (unsigned long)netif->mtu);
        im_shell_cmd_net_info_print_hwaddr(netif);
        im_shell_cmd_net_info_print_flags(netif->flags);

#if LWIP_IPV4
        im_shell_cmd_net_info_print_ipv4(netif);
#endif
#if LWIP_IPV6
        im_shell_cmd_net_info_print_ipv6(netif);
#endif

        count++;
    }

    im_shell_cmd_net_info_print_dns();
    return count;
}

static int im_shell_cmd_net_info_handler(int argc, char *argv[], void *user_ctx)
{
    uint32_t count;

    (void)argv;
    (void)user_ctx;

    if (argc != 1) {
        im_shell_cmd_net_info_help();
        return -1;
    }

    count = im_shell_cmd_net_info_print();

    if (count == 0U) {
        im_shell_printf("no network interface\r\n");
    }

    return 0;
}

static const im_shell_command_t s_shell_net_info_command = {
    .name = "net_info",
    .usage = "net_info",
    .help = "show lwIP network interfaces and IP configuration",
    .handler = im_shell_cmd_net_info_handler,
    .user_ctx = NULL,
};

/**
 * @brief Register the net_info shell command.
 *
 * This function registers the built-in net_info command with the shell command
 * registry. It is intended to be called during shell command initialization,
 * before normal command processing starts.
 *
 * @return IM_OK on success, otherwise an error code returned by
 *         im_shell_register_command().
 *
 * @note Do not call this function from interrupt context. Calling it more than
 *       once attempts to register the same command again and follows
 *       im_shell_register_command() duplicate-registration behavior.
 */
error_code_t im_shell_cmd_net_info_register(void)
{
    return im_shell_register_command(&s_shell_net_info_command);
}
