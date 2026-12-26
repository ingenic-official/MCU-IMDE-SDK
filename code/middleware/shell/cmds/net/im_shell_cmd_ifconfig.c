/**
 * @file im_shell_cmd_ifconfig.c
 * @brief Network interface shell command — show status and configure at runtime.
 *
 * Combines the former net_info and net_config commands into a single ifconfig
 * command. Without arguments it lists every lwIP interface; with an interface
 * name it shows just that interface. Runtime changes use lwIP netifapi calls
 * (thread-safe against the tcpip thread) and are volatile: after a reset each
 * adapter falls back to its compiled-in configuration.
 */

#include "../../im_shell_internal.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "im_net_common.h"
#include "lwip/dhcp.h"
#include "lwip/dns.h"
#include "lwip/ip4_addr.h"
#include "lwip/ip6_addr.h"
#include "lwip/ip_addr.h"
#include "lwip/netif.h"
#include "lwip/netifapi.h"
#include "lwip/opt.h"
#include "lwip/prot/dhcp.h"

#define IM_SHELL_IFCONFIG_NAME_SIZE 16U

/* --------------------------------------------------------------------------
 *  Help text
 * -------------------------------------------------------------------------- */

static void im_shell_cmd_ifconfig_help(void)
{
    im_shell_printf("usage: ifconfig\r\n");
    im_shell_printf("       ifconfig <ifname>\r\n");
    im_shell_printf("       ifconfig <ifname> <ip> <netmask> <gw>\r\n");
    im_shell_printf("       ifconfig <ifname> up|down\r\n");
    im_shell_printf("       ifconfig default <ifname>\r\n");
    im_shell_printf("       ifconfig help\r\n");
}

/* --------------------------------------------------------------------------
 *  Status output
 * -------------------------------------------------------------------------- */

static bool im_shell_cmd_ifconfig_format_name(const struct netif *netif,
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

static const char *im_shell_cmd_ifconfig_bool_name(bool value)
{
    return value ? "yes" : "no";
}

static void im_shell_cmd_ifconfig_print_flags(uint8_t flags)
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

static void im_shell_cmd_ifconfig_print_hwaddr(const struct netif *netif)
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
static void im_shell_cmd_ifconfig_print_ipv4(const struct netif *netif)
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
static const char *im_shell_cmd_ifconfig_ip6_state_name(uint8_t state)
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

static void im_shell_cmd_ifconfig_print_ipv6(const struct netif *netif)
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
                        im_shell_cmd_ifconfig_ip6_state_name(state));
        printed = true;
    }

    if (!printed) {
        im_shell_printf("  ipv6   : none\r\n");
    }
}
#endif

#if LWIP_DNS
static void im_shell_cmd_ifconfig_print_dns(void)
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
static void im_shell_cmd_ifconfig_print_dns(void)
{
    im_shell_printf("dns    : disabled\r\n");
}
#endif

static void im_shell_cmd_ifconfig_print_netif(struct netif *netif)
{
    char name[IM_SHELL_IFCONFIG_NAME_SIZE];

    if (!im_shell_cmd_ifconfig_format_name(netif, name, sizeof(name))) {
        im_shell_printf("ifconfig: netif name truncated\r\n");
        return;
    }
    im_shell_printf("%s%s\r\n",
                    name,
                    (netif == netif_default) ? " (default)" : "");
    im_shell_printf("  state  : up=%s link=%s mtu=%lu\r\n",
                    im_shell_cmd_ifconfig_bool_name(netif_is_up(netif) != 0U),
                    im_shell_cmd_ifconfig_bool_name(netif_is_link_up(netif) != 0U),
                    (unsigned long)netif->mtu);
    im_shell_cmd_ifconfig_print_hwaddr(netif);
    im_shell_cmd_ifconfig_print_flags(netif->flags);

#if LWIP_IPV4
    im_shell_cmd_ifconfig_print_ipv4(netif);
#endif
#if LWIP_IPV6
    im_shell_cmd_ifconfig_print_ipv6(netif);
#endif
}

/* --------------------------------------------------------------------------
 *  Helpers
 * -------------------------------------------------------------------------- */

static struct netif *im_shell_cmd_ifconfig_find_netif(const char *ifname)
{
    struct netif *netif;

    if (ifname == NULL) {
        return NULL;
    }

    netif = netif_find(ifname);
    if (netif == NULL) {
        im_shell_printf("ifconfig: unknown interface \"%s\" (use \"ifconfig\" to list)\r\n",
                        ifname);
    }

    return netif;
}

#if LWIP_DHCP
static bool im_shell_cmd_ifconfig_dhcp_running(struct netif *netif)
{
    const struct dhcp *dhcp = netif_dhcp_data(netif);

    /* The client data entry survives dhcp_release_and_stop(), so a non-NULL
     * pointer alone does not mean DHCP is still active. */
    return (dhcp != NULL) && (dhcp->state != DHCP_STATE_OFF);
}
#endif

static bool im_shell_cmd_ifconfig_parse_addr(const char *text, ip4_addr_t *addr_out)
{
    uint32_t value;

    if ((text == NULL) || (addr_out == NULL)) {
        return false;
    }

    if (im_net_ipv4_parse(text, &value) != IM_OK) {
        im_shell_printf("ifconfig: invalid IPv4 address \"%s\"\r\n", text);
        return false;
    }

    im_net_ip4_from_u32(addr_out, value);
    return true;
}

/* --------------------------------------------------------------------------
 *  Actions
 * -------------------------------------------------------------------------- */

static int im_shell_cmd_ifconfig_show(const char *ifname)
{
    struct netif *netif;

    netif = im_shell_cmd_ifconfig_find_netif(ifname);
    if (netif == NULL) {
        return -1;
    }

    im_shell_cmd_ifconfig_print_netif(netif);
    return 0;
}

static int im_shell_cmd_ifconfig_set_ip(int argc, char *argv[])
{
    char ip_str[IP4ADDR_STRLEN_MAX];
    char netmask_str[IP4ADDR_STRLEN_MAX];
    char gw_str[IP4ADDR_STRLEN_MAX];
    ip4_addr_t ip_addr;
    ip4_addr_t netmask_addr;
    ip4_addr_t gw_addr;
    struct netif *netif;
    err_t err;

    if (argc != 5) {
        im_shell_printf("ifconfig: usage: ifconfig <ifname> <ip> <netmask> <gw>\r\n");
        return -1;
    }

    netif = im_shell_cmd_ifconfig_find_netif(argv[1]);
    if (netif == NULL) {
        return -1;
    }

    if (!im_shell_cmd_ifconfig_parse_addr(argv[2], &ip_addr) ||
        !im_shell_cmd_ifconfig_parse_addr(argv[3], &netmask_addr) ||
        !im_shell_cmd_ifconfig_parse_addr(argv[4], &gw_addr)) {
        return -1;
    }

#if LWIP_DHCP
    /* Stop DHCP first: dhcp_release_and_stop() clears the DHCP-supplied
     * address, which would overwrite the static address applied below. */
    if (im_shell_cmd_ifconfig_dhcp_running(netif)) {
        if (netifapi_dhcp_release_and_stop(netif) != ERR_OK) {
            im_shell_printf("ifconfig: dhcp stop failed on %s\r\n", argv[1]);
            return -1;
        }
        im_shell_printf("ifconfig: dhcp stopped on %s\r\n", argv[1]);
    }
#endif

    err = netifapi_netif_set_addr(netif, &ip_addr, &netmask_addr, &gw_addr);
    if (err != ERR_OK) {
        im_shell_printf("ifconfig: set address failed (err=%d)\r\n", (int)err);
        return -1;
    }

    (void)ip4addr_ntoa_r(&ip_addr, ip_str, sizeof(ip_str));
    (void)ip4addr_ntoa_r(&netmask_addr, netmask_str, sizeof(netmask_str));
    (void)ip4addr_ntoa_r(&gw_addr, gw_str, sizeof(gw_str));
    im_shell_printf("ifconfig: %s ipv4 ip=%s netmask=%s gw=%s\r\n",
                    argv[1],
                    ip_str,
                    netmask_str,
                    gw_str);
    return 0;
}

static int im_shell_cmd_ifconfig_set_up(int argc, char *argv[])
{
    struct netif *netif;

    if (argc != 3) {
        im_shell_printf("ifconfig: usage: ifconfig <ifname> up\r\n");
        return -1;
    }

    netif = im_shell_cmd_ifconfig_find_netif(argv[1]);
    if (netif == NULL) {
        return -1;
    }

    if (netifapi_netif_set_up(netif) != ERR_OK) {
        im_shell_printf("ifconfig: set %s up failed\r\n", argv[1]);
        return -1;
    }

    im_shell_printf("ifconfig: %s up\r\n", argv[1]);
    return 0;
}

static int im_shell_cmd_ifconfig_set_down(int argc, char *argv[])
{
    struct netif *netif;

    if (argc != 3) {
        im_shell_printf("ifconfig: usage: ifconfig <ifname> down\r\n");
        return -1;
    }

    netif = im_shell_cmd_ifconfig_find_netif(argv[1]);
    if (netif == NULL) {
        return -1;
    }

    /* Administrative down only: the adapter worker thread and any DHCP state
     * are left untouched. */
    if (netifapi_netif_set_down(netif) != ERR_OK) {
        im_shell_printf("ifconfig: set %s down failed\r\n", argv[1]);
        return -1;
    }

    im_shell_printf("ifconfig: %s down\r\n", argv[1]);
    return 0;
}

static int im_shell_cmd_ifconfig_set_default(int argc, char *argv[])
{
    struct netif *netif;

    if (argc != 3) {
        im_shell_printf("ifconfig: usage: ifconfig default <ifname>\r\n");
        return -1;
    }

    netif = im_shell_cmd_ifconfig_find_netif(argv[2]);
    if (netif == NULL) {
        return -1;
    }

    if (netifapi_netif_set_default(netif) != ERR_OK) {
        im_shell_printf("ifconfig: set default interface failed\r\n");
        return -1;
    }

    im_shell_printf("ifconfig: %s is now the default interface\r\n", argv[2]);
    return 0;
}

/* --------------------------------------------------------------------------
 *  Command handler
 * -------------------------------------------------------------------------- */

static int im_shell_cmd_ifconfig_handler(int argc, char *argv[], void *user_ctx)
{
    struct netif *netif;
    uint32_t count = 0U;

    (void)user_ctx;

    /* --- no argument: list every interface --- */
    if (argc == 1) {
        NETIF_FOREACH(netif) {
            im_shell_cmd_ifconfig_print_netif(netif);
            count++;
        }

        im_shell_cmd_ifconfig_print_dns();

        if (count == 0U) {
            im_shell_printf("no network interface\r\n");
        }
        return 0;
    }

    /* --- help --- */
    if (strcmp(argv[1], "help") == 0) {
        im_shell_cmd_ifconfig_help();
        return 0;
    }

    /* --- default <ifname> --- */
    if (strcmp(argv[1], "default") == 0) {
        return im_shell_cmd_ifconfig_set_default(argc, argv);
    }

    /* --- <ifname> only: show one interface --- */
    if (argc == 2) {
        return im_shell_cmd_ifconfig_show(argv[1]);
    }

    /* --- <ifname> up|down --- */
    if (strcmp(argv[2], "up") == 0) {
        return im_shell_cmd_ifconfig_set_up(argc, argv);
    }
    if (strcmp(argv[2], "down") == 0) {
        return im_shell_cmd_ifconfig_set_down(argc, argv);
    }

    /* --- <ifname> <ip> <netmask> <gw> --- */
    if (argc == 5) {
        return im_shell_cmd_ifconfig_set_ip(argc, argv);
    }

    /* --- unknown --- */
    im_shell_printf("ifconfig: invalid arguments (use \"ifconfig help\")\r\n");
    return -1;
}

/* --------------------------------------------------------------------------
 *  Command descriptor and registration
 * -------------------------------------------------------------------------- */

static const im_shell_command_t s_shell_ifconfig_command = {
    .name     = "ifconfig",
    .usage    = "ifconfig [<ifname> [<ip> <netmask> <gw> | up|down]] | default <ifname>",
    .help     = "show network interfaces or configure them at runtime",
    .handler  = im_shell_cmd_ifconfig_handler,
    .user_ctx = NULL,
};

/**
 * @brief Register the ifconfig shell command.
 *
 * This function registers the built-in ifconfig command with the shell command
 * registry. It is called during im_shell_register_builtin_commands().
 *
 * @return IM_OK on success, otherwise an error code returned by
 *         im_shell_register_command().
 */
error_code_t im_shell_cmd_ifconfig_register(void)
{
    return im_shell_register_command(&s_shell_ifconfig_command);
}
