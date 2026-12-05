/**
 * @file im_shell_cmd_net_config.c
 * @brief Network configuration shell command — runtime interface configuration.
 *
 * Uses lwIP netifapi calls (thread-safe against the tcpip thread) to configure
 * network interfaces at runtime. Changes are volatile: after a reset each
 * adapter falls back to its compiled-in configuration.
 */

#include "../../im_shell_internal.h"

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "im_net_common.h"
#include "lwip/dhcp.h"
#include "lwip/ip4_addr.h"
#include "lwip/netif.h"
#include "lwip/netifapi.h"
#include "lwip/opt.h"
#include "lwip/prot/dhcp.h"

/* --------------------------------------------------------------------------
 *  Help text
 * -------------------------------------------------------------------------- */

static void im_shell_cmd_net_config_help(void)
{
    im_shell_printf("usage: net_config <action> <ifname> [args...]\r\n");
    im_shell_printf("actions:\r\n");
    im_shell_printf("  ip <ifname> <ip> <netmask> <gw>   set a static IPv4 address\r\n");
    im_shell_printf("  up <ifname>                       bring an interface up\r\n");
    im_shell_printf("  down <ifname>                     take an interface down\r\n");
    im_shell_printf("  default <ifname>                  set the default route interface\r\n");
    im_shell_printf("  help                              show this help\r\n");
}

/* --------------------------------------------------------------------------
 *  Helpers
 * -------------------------------------------------------------------------- */

static struct netif *im_shell_cmd_net_config_find_netif(const char *ifname)
{
    struct netif *netif;

    if (ifname == NULL) {
        return NULL;
    }

    netif = netif_find(ifname);
    if (netif == NULL) {
        im_shell_printf("net_config: unknown interface \"%s\" (use \"net_info\" to list)\r\n",
                        ifname);
    }

    return netif;
}

#if LWIP_DHCP
static bool im_shell_cmd_net_config_dhcp_running(struct netif *netif)
{
    const struct dhcp *dhcp = netif_dhcp_data(netif);

    /* The client data entry survives dhcp_release_and_stop(), so a non-NULL
     * pointer alone does not mean DHCP is still active. */
    return (dhcp != NULL) && (dhcp->state != DHCP_STATE_OFF);
}
#endif

static bool im_shell_cmd_net_config_parse_addr(const char *text, ip4_addr_t *addr_out)
{
    uint32_t value;

    if ((text == NULL) || (addr_out == NULL)) {
        return false;
    }

    if (im_net_ipv4_parse(text, &value) != IM_OK) {
        im_shell_printf("net_config: invalid IPv4 address \"%s\"\r\n", text);
        return false;
    }

    im_net_ip4_from_u32(addr_out, value);
    return true;
}

/* --------------------------------------------------------------------------
 *  Actions
 * -------------------------------------------------------------------------- */

static int im_shell_cmd_net_config_ip(int argc, char *argv[])
{
    char ip_str[IP4ADDR_STRLEN_MAX];
    char netmask_str[IP4ADDR_STRLEN_MAX];
    char gw_str[IP4ADDR_STRLEN_MAX];
    ip4_addr_t ip_addr;
    ip4_addr_t netmask_addr;
    ip4_addr_t gw_addr;
    struct netif *netif;
    err_t err;

    if (argc != 6) {
        im_shell_printf("net_config: usage: net_config ip <ifname> <ip> <netmask> <gw>\r\n");
        return -1;
    }

    netif = im_shell_cmd_net_config_find_netif(argv[2]);
    if (netif == NULL) {
        return -1;
    }

    if (!im_shell_cmd_net_config_parse_addr(argv[3], &ip_addr) ||
        !im_shell_cmd_net_config_parse_addr(argv[4], &netmask_addr) ||
        !im_shell_cmd_net_config_parse_addr(argv[5], &gw_addr)) {
        return -1;
    }

#if LWIP_DHCP
    /* Stop DHCP first: dhcp_release_and_stop() clears the DHCP-supplied
     * address, which would overwrite the static address applied below. */
    if (im_shell_cmd_net_config_dhcp_running(netif)) {
        if (netifapi_dhcp_release_and_stop(netif) != ERR_OK) {
            im_shell_printf("net_config: dhcp stop failed on %s\r\n", argv[2]);
            return -1;
        }
        im_shell_printf("net_config: dhcp stopped on %s\r\n", argv[2]);
    }
#endif

    err = netifapi_netif_set_addr(netif, &ip_addr, &netmask_addr, &gw_addr);
    if (err != ERR_OK) {
        im_shell_printf("net_config: set address failed (err=%d)\r\n", (int)err);
        return -1;
    }

    (void)ip4addr_ntoa_r(&ip_addr, ip_str, sizeof(ip_str));
    (void)ip4addr_ntoa_r(&netmask_addr, netmask_str, sizeof(netmask_str));
    (void)ip4addr_ntoa_r(&gw_addr, gw_str, sizeof(gw_str));
    im_shell_printf("net_config: %s ipv4 ip=%s netmask=%s gw=%s\r\n",
                    argv[2],
                    ip_str,
                    netmask_str,
                    gw_str);
    return 0;
}

static int im_shell_cmd_net_config_up(int argc, char *argv[])
{
    struct netif *netif;

    if (argc != 3) {
        im_shell_printf("net_config: usage: net_config up <ifname>\r\n");
        return -1;
    }

    netif = im_shell_cmd_net_config_find_netif(argv[2]);
    if (netif == NULL) {
        return -1;
    }

    if (netifapi_netif_set_up(netif) != ERR_OK) {
        im_shell_printf("net_config: set %s up failed\r\n", argv[2]);
        return -1;
    }

    im_shell_printf("net_config: %s up\r\n", argv[2]);
    return 0;
}

static int im_shell_cmd_net_config_down(int argc, char *argv[])
{
    struct netif *netif;

    if (argc != 3) {
        im_shell_printf("net_config: usage: net_config down <ifname>\r\n");
        return -1;
    }

    netif = im_shell_cmd_net_config_find_netif(argv[2]);
    if (netif == NULL) {
        return -1;
    }

    /* Administrative down only: the adapter worker thread and any DHCP state
     * are left untouched. */
    if (netifapi_netif_set_down(netif) != ERR_OK) {
        im_shell_printf("net_config: set %s down failed\r\n", argv[2]);
        return -1;
    }

    im_shell_printf("net_config: %s down\r\n", argv[2]);
    return 0;
}

static int im_shell_cmd_net_config_default(int argc, char *argv[])
{
    struct netif *netif;

    if (argc != 3) {
        im_shell_printf("net_config: usage: net_config default <ifname>\r\n");
        return -1;
    }

    netif = im_shell_cmd_net_config_find_netif(argv[2]);
    if (netif == NULL) {
        return -1;
    }

    if (netifapi_netif_set_default(netif) != ERR_OK) {
        im_shell_printf("net_config: set default interface failed\r\n");
        return -1;
    }

    im_shell_printf("net_config: %s is now the default interface\r\n", argv[2]);
    return 0;
}

/* --------------------------------------------------------------------------
 *  Command handler
 * -------------------------------------------------------------------------- */

static int im_shell_cmd_net_config_handler(int argc, char *argv[], void *user_ctx)
{
    (void)user_ctx;

    if (argc < 2) {
        im_shell_cmd_net_config_help();
        return 0;
    }

    /* --- ip --- */
    if (strcmp(argv[1], "ip") == 0) {
        return im_shell_cmd_net_config_ip(argc, argv);
    }

    /* --- up --- */
    if (strcmp(argv[1], "up") == 0) {
        return im_shell_cmd_net_config_up(argc, argv);
    }

    /* --- down --- */
    if (strcmp(argv[1], "down") == 0) {
        return im_shell_cmd_net_config_down(argc, argv);
    }

    /* --- default --- */
    if (strcmp(argv[1], "default") == 0) {
        return im_shell_cmd_net_config_default(argc, argv);
    }

    /* --- help --- */
    if (strcmp(argv[1], "help") == 0) {
        im_shell_cmd_net_config_help();
        return 0;
    }

    /* --- unknown --- */
    im_shell_printf("net_config: unknown action \"%s\" (use \"net_config help\")\r\n",
                    argv[1]);
    return -1;
}

/* --------------------------------------------------------------------------
 *  Command descriptor and registration
 * -------------------------------------------------------------------------- */

static const im_shell_command_t s_shell_net_config_command = {
    .name     = "net_config",
    .usage    = "net_config <action> <ifname> [args...]",
    .help     = "runtime network interface configuration (ip, up, down, default)",
    .handler  = im_shell_cmd_net_config_handler,
    .user_ctx = NULL,
};

/**
 * @brief Register the net_config shell command.
 *
 * This function registers the built-in net_config command with the shell
 * command registry. It is called during im_shell_register_builtin_commands().
 *
 * @return IM_OK on success, otherwise an error code returned by
 *         im_shell_register_command().
 */
error_code_t im_shell_cmd_net_config_register(void)
{
    return im_shell_register_command(&s_shell_net_config_command);
}
