/**
 * @file im_shell_cmd_usb.c
 * @brief USB diagnostic commands backed by the USB middleware.
 */
#include "../../im_shell_internal.h"

#include <stdint.h>
#include <os.h>
#include <os/mutex.h>
#include <string.h>
#include "usb/common.h"
#include "usb/usb.h"
#include <usb/host_cdc_ncm.h>

#ifdef CONFIG_USB_DUAL_ROLE
#include <hal_usb_phy.h>
#include "usb/platform.h"
#ifdef CONFIG_USB_GADGET_SERIAL
#include "usb/gadget_serial.h"
#endif
#endif

#ifdef CONFIG_USB_GADGET_NCM
#include <usb/gadget_ncm.h>
#include "lwip/netif.h"
#include "lwip/inet.h"
#include "lwip/ip6_addr.h"
#endif

#ifdef CONFIG_USB_GADGET_NCM
static void cmd_ncm_dev_usage(void)
{
    im_shell_printf("Usage:\r\n");
    im_shell_printf("  ncm_dev info\r\n");
    im_shell_printf("  ncm_dev link up/down\r\n");
    im_shell_printf("  ncm_dev ip <ipaddr> <netmask> <gateway>\r\n");
    im_shell_printf("  ncm_dev ip6 <ipv6> <prefix_len>\r\n");
    im_shell_printf("  ncm_dev ip6 clear\r\n");
    im_shell_printf("Example:\r\n");
    im_shell_printf("  ncm_dev ip 192.168.7.2 255.255.255.0 192.168.7.2\r\n");
    im_shell_printf("  ncm_dev ip6 fd12:3456:789a:7::2 64\r\n");
}

#if LWIP_IPV6
static const char *cmd_ncm_dev_ip6_state_name(u8_t state)
{
    if (state == IP6_ADDR_INVALID)
        return "INVALID";
    if (state & IP6_ADDR_TENTATIVE)
        return "TENTATIVE";
    if (state == IP6_ADDR_PREFERRED)
        return "PREFERRED";
    if (state == IP6_ADDR_DEPRECATED)
        return "DEPRECATED";
    if (state == IP6_ADDR_DUPLICATED)
        return "DUPLICATED";
    if (state & IP6_ADDR_VALID)
        return "VALID";

    return "UNKNOWN";
}
#endif
#endif

#ifdef CONFIG_USB_DUAL_ROLE
#define USB_ROLE_SWITCH_TIMEOUT_MS 1000
#define USB_ROLE_SWITCH_POLL_MS 5

static DEFINE_MUTEX(s_usb_role_sample_lock);

#ifdef CONFIG_USB_HOST_FAST_ENUM
static void usb_role_fast_host_drain(void)
{
    if (usb_core_is_host_mode())
        usb_host_fast_disconnect_all_devices();
}
#else
static void usb_role_fast_host_drain(void)
{
}
#endif

#ifdef CONFIG_USB_GADGET_SERIAL
static thread_ptr_t s_usb_role_echo_thread;
static int s_usb_role_echo_running;
static int s_usb_role_serial_started;
static unsigned char s_usb_role_echo_buf[512];
static const char s_usb_role_ready_msg[] = "usb serial ready\r\n";

static const struct gadget_id s_usb_role_serial_id = {
    .vendor_id = 0x0525,
    .product_id = 0xa4a7,
};

static const struct usb_cdc_serial_param s_usb_role_serial_param = {
    .dwDTERate = 115200,
    .bCharFormat = USB_CDC_1_STOP_BITS,
    .bParityType = USB_CDC_NO_PARITY,
    .bDataBits = 8,
};
#endif

static const char *usb_otg_mode_name(enum otg_phy_mode mode)
{
    switch (mode) {
    case OTG_PHY_MODE_OTG:
        return "otg";
    case OTG_PHY_MODE_PERIPHERAL:
        return "device";
    case OTG_PHY_MODE_HOST:
        return "host";
    default:
        return "unknown";
    }
}

static int usb_otg_mode_is_active(enum otg_phy_mode mode)
{
    switch (mode) {
    case OTG_PHY_MODE_HOST:
        return usb_core_is_host_mode();
    case OTG_PHY_MODE_PERIPHERAL:
        return usb_core_is_device_mode();
    default:
        return 0;
    }
}

static enum otg_phy_mode usb_otg_current_mode(void)
{
    if (usb_core_is_host_mode())
        return OTG_PHY_MODE_HOST;

    if (usb_core_is_device_mode())
        return OTG_PHY_MODE_PERIPHERAL;

    return OTG_PHY_MODE_OTG;
}

static int usb_role_wait_mode(enum otg_phy_mode mode)
{
    unsigned int waited_ms = 0;

    while (waited_ms <= USB_ROLE_SWITCH_TIMEOUT_MS) {
        if (usb_otg_mode_is_active(mode))
            return 0;

        os_msleep(USB_ROLE_SWITCH_POLL_MS);
        waited_ms += USB_ROLE_SWITCH_POLL_MS;
    }

    return -ETIMEDOUT;
}

static int usb_role_switch_locked(enum otg_phy_mode mode)
{
    int ret;

    if (mode != OTG_PHY_MODE_HOST && mode != OTG_PHY_MODE_PERIPHERAL)
        return -EINVAL;

    if (usb_otg_mode_is_active(mode)) {
        im_shell_printf("usb_role: already %s\r\n", usb_otg_mode_name(mode));
        return 0;
    }

    ret = hal_usb_phy_set_mode(mode);
    if (ret) {
        im_shell_printf("usb_role: switch %s failed %d\r\n", usb_otg_mode_name(mode), ret);
        return ret;
    }

    ret = usb_role_wait_mode(mode);
    if (ret) {
        im_shell_printf("usb_role: switch %s timeout, current=%s\r\n",
               usb_otg_mode_name(mode),
               usb_otg_mode_name(usb_otg_current_mode()));
        return ret;
    }

    im_shell_printf("usb_role: switched to %s\r\n", usb_otg_mode_name(mode));

    return 0;
}

#ifdef CONFIG_USB_GADGET_SERIAL
static void usb_role_serial_connect_callback(int connect)
{
    im_shell_printf("usb_role: serial connect %d\r\n", connect);
}

static void usb_role_serial_param_callback(struct usb_cdc_serial_param *p)
{
    im_shell_printf("usb_role: serial param %u %u %u %u\r\n",
           p->dwDTERate, p->bCharFormat, p->bParityType, p->bDataBits);
}

static void usb_role_serial_echo_thread(void *data)
{
    int len;
    int ret;
    int i;

    (void)data;

    while (s_usb_role_echo_running) {
        ret = gadget_serial_wait_connect(200);
        if (!s_usb_role_echo_running)
            break;

        if (ret)
            continue;

        gadget_serial_write((const uint8_t *)s_usb_role_ready_msg,
                            sizeof(s_usb_role_ready_msg) - 1, 1, 1000);

        while (s_usb_role_echo_running && gadget_serial_get_connect_status() == 1) {
            len = gadget_serial_read(s_usb_role_echo_buf, sizeof(s_usb_role_echo_buf), 1, 500);
            if (len > 0) {
                im_shell_printf("usb_role: rx %d bytes: ", len);
                for (i = 0; i < len; i++) {
                    if (s_usb_role_echo_buf[i] >= 0x20 && s_usb_role_echo_buf[i] <= 0x7e)
                        im_shell_printf("%c", s_usb_role_echo_buf[i]);
                    else
                        im_shell_printf("\\x%02x", s_usb_role_echo_buf[i]);
                }
                im_shell_printf("\r\n");

                gadget_serial_write(s_usb_role_echo_buf, len, 1, 1000);
            } else if (len != -ETIMEDOUT) {
                im_shell_printf("usb_role: serial read ret %d\r\n", len);
                msleep(20);
            }
        }
    }

    os_thread_delete(NULL);
}

static int usb_role_serial_send_locked(int argc, char **argv, int first_arg)
{
    int i;
    int ret;
    const char space = ' ';
    const char crlf[] = "\r\n";

    if (!s_usb_role_serial_started) {
        im_shell_printf("usb_role: serial is not started\r\n");
        return -ENODEV;
    }

    if (gadget_serial_get_connect_status() != 1) {
        im_shell_printf("usb_role: serial is not connected\r\n");
        return -ENOLINK;
    }

    for (i = first_arg; i < argc; i++) {
        if (i != first_arg)
            gadget_serial_write((const uint8_t *)&space, 1, 1, 1000);

        ret = gadget_serial_write((const uint8_t *)argv[i], strlen(argv[i]), 1, 1000);
        if (ret < 0) {
            im_shell_printf("usb_role: serial send failed %d\r\n", ret);
            return ret;
        }
    }

    gadget_serial_write((const uint8_t *)crlf, sizeof(crlf) - 1, 1, 1000);

    return 0;
}

static int usb_role_serial_start_locked(void)
{
    int ret;

    if (s_usb_role_serial_started)
        return 0;

    ret = usb_role_switch_locked(OTG_PHY_MODE_PERIPHERAL);
    if (ret)
        return ret;

    ret = gadget_serial_init(&s_usb_role_serial_id, &s_usb_role_serial_param,
                             usb_role_serial_connect_callback,
                             usb_role_serial_param_callback);
    if (ret) {
        im_shell_printf("usb_role: gadget_serial_init failed %d\r\n", ret);
        return ret;
    }

    s_usb_role_echo_running = 1;
    s_usb_role_echo_thread = os_thread_create("usb role serial echo", 8192,
                                         usb_role_serial_echo_thread, NULL);
    if (!s_usb_role_echo_thread) {
        s_usb_role_echo_running = 0;
        gadget_serial_cleanup();
        im_shell_printf("usb_role: create echo thread failed\r\n");
        return -ENOMEM;
    }

    s_usb_role_serial_started = 1;
    im_shell_printf("usb_role: serial started\r\n");

    return 0;
}

static int usb_role_serial_stop_locked(void)
{
    if (!s_usb_role_serial_started)
        return -EINVAL;

    s_usb_role_echo_running = 0;
    if (s_usb_role_echo_thread) {
        os_thread_join(s_usb_role_echo_thread, NULL);
        s_usb_role_echo_thread = NULL;
    }

    gadget_serial_cleanup();
    s_usb_role_serial_started = 0;
    im_shell_printf("usb_role: serial stopped\r\n");

    return 0;
}
#else
static int usb_role_serial_start_locked(void)
{
    im_shell_printf("usb_role: gadget serial is not enabled\r\n");
    return -EOPNOTSUPP;
}

static int usb_role_serial_stop_locked(void)
{
    return 0;
}

static int usb_role_serial_send_locked(int argc, char **argv, int first_arg)
{
    (void)argc;
    (void)argv;
    (void)first_arg;

    im_shell_printf("usb_role: gadget serial is not enabled\r\n");
    return -EOPNOTSUPP;
}
#endif

static void usb_role_print_usage(void)
{
    im_shell_printf("usage:\r\n");
    im_shell_printf("  usb_role status\r\n");
    im_shell_printf("  usb_role device [start]\r\n");
    im_shell_printf("  usb_role host\r\n");
#ifdef CONFIG_USB_GADGET_SERIAL
    im_shell_printf("  usb_role serial_start\r\n");
    im_shell_printf("  usb_role serial_stop\r\n");
    im_shell_printf("  usb_role serial_send <text>\r\n");
#endif
}

static int im_shell_usb_role_handler(int argc, char *argv[], void *user_ctx)
{
    int ret = 0;

    (void)user_ctx;

    if (argc < 2) {
        usb_role_print_usage();
        return 0;
    }

    os_mutex_lock(&s_usb_role_sample_lock);

    if (!strcmp(argv[1], "status")) {
        im_shell_printf("usb_role: mode=%s", usb_otg_mode_name(usb_otg_current_mode()));
#ifdef CONFIG_USB_GADGET_SERIAL
        im_shell_printf(" serial=%s", s_usb_role_serial_started ? "started" : "stopped");
#endif
        im_shell_printf("\r\n");
        goto out;
    }

    if (!strcmp(argv[1], "device")) {
        usb_role_fast_host_drain();
        ret = usb_role_switch_locked(OTG_PHY_MODE_PERIPHERAL);
        if (!ret && argc > 2 && !strcmp(argv[2], "start"))
            ret = usb_role_serial_start_locked();
        goto out;
    }

    if (!strcmp(argv[1], "host")) {
        (void)usb_role_serial_stop_locked();
        ret = usb_role_switch_locked(OTG_PHY_MODE_HOST);
        goto out;
    }

    if (!strcmp(argv[1], "serial_start")) {
        ret = usb_role_serial_start_locked();
        goto out;
    }

    if (!strcmp(argv[1], "serial_stop")) {
        ret = usb_role_serial_stop_locked();
        goto out;
    }

    if (!strcmp(argv[1], "serial_send")) {
        if (argc < 3)
            usb_role_print_usage();
        else
            ret = usb_role_serial_send_locked(argc, argv, 2);
        goto out;
    }

    usb_role_print_usage();

out:
    os_mutex_unlock(&s_usb_role_sample_lock);
    return ret;
}
#endif

#ifdef CONFIG_USB_GADGET_NCM
static void cmd_ncm_dev_info(void)
{
    struct netif *netif;
    char ip[IP4ADDR_STRLEN_MAX];
    char mask[IP4ADDR_STRLEN_MAX];
    char gw[IP4ADDR_STRLEN_MAX];
    int i;

    netif = gadget_ncm_get_netif();
    if (!netif) {
        im_shell_printf("ncm_dev: no active netif\r\n");
        return;
    }

    im_shell_printf("ncm_dev: netif %c%c%d%s %s %s mtu=%d\r\n",
           netif->name[0], netif->name[1], netif->num,
           netif == netif_default ? " default" : "",
           netif_is_up(netif) ? "UP" : "DOWN",
           netif_is_link_up(netif) ? "LINK_UP" : "LINK_DOWN",
           netif->mtu);

    ip4addr_ntoa_r(netif_ip4_addr(netif), ip, sizeof(ip));
    ip4addr_ntoa_r(netif_ip4_netmask(netif), mask, sizeof(mask));
    ip4addr_ntoa_r(netif_ip4_gw(netif), gw, sizeof(gw));
    im_shell_printf("ncm_dev: ipv4 ip=%s mask=%s gw=%s\r\n", ip, mask, gw);

    im_shell_printf("ncm_dev: mac=");
    for (i = 0; i < netif->hwaddr_len; i++)
        im_shell_printf("%s%02x", i ? ":" : "", netif->hwaddr[i]);
    im_shell_printf("\r\n");

#if LWIP_IPV6
    for (i = 0; i < LWIP_IPV6_NUM_ADDRESSES; i++) {
        u8_t state = netif_ip6_addr_state(netif, i);

        im_shell_printf("ncm_dev: ipv6[%d] state=%d(%s) addr=%s\r\n",
               i, state, cmd_ncm_dev_ip6_state_name(state),
               ip6addr_ntoa(netif_ip6_addr(netif, i)));
    }
#endif
}

static int im_shell_usb_gadget_ncm_handler(int argc, char *argv[], void *user_ctx)
{
    int ret = 0;

    (void)user_ctx;

    if (argc < 2) {
        cmd_ncm_dev_usage();
        return 0;
    }

    if (!strcmp(argv[1], "info")) {
        cmd_ncm_dev_info();
        return 0;
    }

    if (!strcmp(argv[1], "link")) {
        if (argc == 3 && !strcmp(argv[2], "up"))
            ret = gadget_ncm_set_link(true);

        else if (argc == 3 && !strcmp(argv[2], "down"))
            ret = gadget_ncm_set_link(false);

        else {
            cmd_ncm_dev_usage();
            return 0;
        }

        if (ret) {
            im_shell_printf("ncm_dev: set link status failed %d\r\n", ret);
            return ret;
        }

        im_shell_printf("ncm_dev: Link Status: %s\r\n", argv[2]);
        return 0;
    }

    if (!strcmp(argv[1], "ip")) {
        if (argc != 5) {
            cmd_ncm_dev_usage();
            return 0;
        }

        ret = gadget_ncm_set_ipv4(argv[2], argv[3], argv[4]);
        if (ret) {
            im_shell_printf("ncm_dev: set ip failed %d\r\n", ret);
            return ret;
        }

        im_shell_printf("ncm_dev: ip=%s netmask=%s gateway=%s\r\n",
               argv[2], argv[3], argv[4]);
        return 0;
    }

    if (!strcmp(argv[1], "ip6")) {
        int prefix_len;

        if (argc == 3 && !strcmp(argv[2], "clear")) {
            ret = gadget_ncm_clear_ipv6();
            if (ret) {
                im_shell_printf("ncm_dev: clear ip6 failed %d\r\n", ret);
                return ret;
            }

            im_shell_printf("ncm_dev: ip6 clear\r\n");
            return 0;
        }

        if (argc != 4) {
            cmd_ncm_dev_usage();
            return 0;
        }

        prefix_len = atoi(argv[3]);
        ret = gadget_ncm_set_ipv6(argv[2], prefix_len);
        if (ret) {
            im_shell_printf("ncm_dev: set ip6 failed %d\r\n", ret);
            return ret;
        }

        im_shell_printf("ncm_dev: ip6=%s/%d\r\n", argv[2], prefix_len);
        return 0;
    }

    cmd_ncm_dev_usage();
    return ret;
}
#endif

#ifdef CONFIG_USB_HOST_CDC_NCM
static void cmd_ncm_usage(void)
{
    im_shell_printf("Usage:\r\n");
    im_shell_printf("  ncm stats\r\n");
    im_shell_printf("  ncm params\r\n");
    im_shell_printf("  ncm quirk\r\n");
    im_shell_printf("  ncm txagg\r\n");
    im_shell_printf("  ncm txagg reset\r\n");
    im_shell_printf("  ncm txagg <1|4|8|16> [manual|auto]\r\n");
    im_shell_printf("  ncm ip <ipaddr> <netmask> <gateway>\r\n");
    im_shell_printf("  ncm ip6 <ipv6> <prefix_len>\r\n");
    im_shell_printf("  ncm ip6 clear\r\n");
    im_shell_printf("  ncm dhcp\r\n");
    im_shell_printf("  ncm ra\r\n");
    im_shell_printf("  ncm ra start <prefix/64>\r\n");
    im_shell_printf("  ncm ra once\r\n");
    im_shell_printf("  ncm ra stop\r\n");
    im_shell_printf("Example:\r\n");
    im_shell_printf("  ncm ip 192.168.7.1 255.255.255.0 192.168.7.1\r\n");
    im_shell_printf("  ncm ip6 fd12:3456:789a:7::1 64\r\n");
    im_shell_printf("  ncm ra start fd12:3456:789a:7::/64\r\n");
    im_shell_printf("  ping 192.168.7.2\r\n");
}

static int cmd_ncm_parse_txagg_mode(const char *mode, bool *auto_fallback)
{
    if (!mode || !auto_fallback)
        return -EINVAL;

    if (!strcmp(mode, "manual")) {
        *auto_fallback = false;
        return 0;
    }

    if (!strcmp(mode, "auto")) {
        *auto_fallback = true;
        return 0;
    }

    return -EINVAL;
}

static int cmd_ncm_parse_txagg_datagrams(const char *text, u16 *datagrams)
{
    if (!text || !datagrams)
        return -EINVAL;

    if (!strcmp(text, "1"))
        *datagrams = 1;
    else if (!strcmp(text, "4"))
        *datagrams = 4;
    else if (!strcmp(text, "8"))
        *datagrams = 8;
    else if (!strcmp(text, "16"))
        *datagrams = 16;
    else
        return -EINVAL;

    return 0;
}

static int im_shell_usb_host_ncm_handler(int argc, char *argv[], void *user_ctx)
{
    int ret = 0;

    (void)user_ctx;

    if (argc < 2) {
        cmd_ncm_usage();
        return 0;
    }

    if (!strcmp(argv[1], "stats")) {
        usb_host_cdc_ncm_dump_stats();
        return 0;
    }

    if (!strcmp(argv[1], "params")) {
        usb_host_cdc_ncm_dump_params();
        return 0;
    }

    if (!strcmp(argv[1], "quirk")) {
        usb_host_cdc_ncm_dump_quirks();
        return 0;
    }

    if (!strcmp(argv[1], "txagg")) {
        bool auto_fallback = false;
        u16 datagrams;

        if (argc == 2) {
            usb_host_cdc_ncm_dump_tx_agg();
            return 0;
        }

        if (argc == 3 && !strcmp(argv[2], "reset")) {
            ret = usb_host_cdc_ncm_reset_tx_agg();
            if (ret) {
                im_shell_printf("ncm: txagg reset failed %d\r\n", ret);
                return ret;
            }

            usb_host_cdc_ncm_dump_tx_agg();
            return ret;
        }

        if (argc != 3 && argc != 4) {
            cmd_ncm_usage();
            return 0;
        }

        ret = cmd_ncm_parse_txagg_datagrams(argv[2], &datagrams);
        if (ret) {
            im_shell_printf("ncm: txagg datagrams must be 1, 4, 8, or 16\r\n");
            return ret;
        }

        if (argc == 4) {
            ret = cmd_ncm_parse_txagg_mode(argv[3], &auto_fallback);
            if (ret) {
                im_shell_printf("ncm: txagg mode must be manual or auto\r\n");
                return ret;
            }
        }

        ret = usb_host_cdc_ncm_set_tx_agg(datagrams, auto_fallback);
        if (ret) {
            im_shell_printf("ncm: txagg set failed %d\r\n", ret);
            return ret;
        }

        usb_host_cdc_ncm_dump_tx_agg();
        return ret;
    }

    if (!strcmp(argv[1], "ip")) {
        if (argc != 5) {
            cmd_ncm_usage();
            return ret;
        }

        ret = usb_host_cdc_ncm_set_ipv4(argv[2], argv[3], argv[4]);
        if (ret) {
            im_shell_printf("ncm: set ip failed %d\r\n", ret);
            return ret;
        }

        im_shell_printf("ncm: ip=%s netmask=%s gateway=%s\r\n",
               argv[2], argv[3], argv[4]);
        return ret;
    }

    if (!strcmp(argv[1], "ip6")) {
        int prefix_len;

        if (argc == 3 && !strcmp(argv[2], "clear")) {
            ret = usb_host_cdc_ncm_clear_ipv6();
            if (ret) {
                im_shell_printf("ncm: clear ip6 failed %d\r\n", ret);
                return ret;
            }

            im_shell_printf("ncm: ip6 clear\r\n");
            return ret;
        }

        if (argc != 4) {
            cmd_ncm_usage();
            return ret;
        }

        prefix_len = atoi(argv[3]);
        ret = usb_host_cdc_ncm_set_ipv6(argv[2], prefix_len);
        if (ret) {
            im_shell_printf("ncm: set ip6 failed %d\r\n", ret);
            return ret;
        }

        im_shell_printf("ncm: ip6=%s/%d\r\n", argv[2], prefix_len);
        return ret;
    }

    if (!strcmp(argv[1], "dhcp")) {
        ret = usb_host_cdc_ncm_start_dhcp();
        if (ret) {
            im_shell_printf("ncm: dhcp start failed %d\r\n", ret);
            return ret;
        }

        im_shell_printf("ncm: dhcp start\r\n");
        return ret;
    }

    if (!strcmp(argv[1], "ra")) {
        if (argc == 2) {
            usb_host_cdc_ncm_dump_ra();
            return ret;
        }

        if (argc == 4 && !strcmp(argv[2], "start")) {
            ret = usb_host_cdc_ncm_ra_start(argv[3]);
            if (ret) {
                im_shell_printf("ncm: ra start failed %d\r\n", ret);
                return ret;
            }

            usb_host_cdc_ncm_dump_ra();
            return ret;
        }

        if (argc == 3 && !strcmp(argv[2], "once")) {
            ret = usb_host_cdc_ncm_ra_once();
            if (ret) {
                im_shell_printf("ncm: ra once failed %d\r\n", ret);
                return ret;
            }

            im_shell_printf("ncm: ra sent once\r\n");
            return ret;
        }

        if (argc == 3 && !strcmp(argv[2], "stop")) {
            ret = usb_host_cdc_ncm_ra_stop();
            if (ret) {
                im_shell_printf("ncm: ra stop failed %d\r\n", ret);
                return ret;
            }

            im_shell_printf("ncm: ra stop\r\n");
            return ret;
        }

        cmd_ncm_usage();
        return ret;
    }

    cmd_ncm_usage();
    return ret;
}
#endif

#if defined(CONFIG_USB_GADGET_MASS_STORAGE) && defined(CONFIG_DFS_MSC_ADAPTER)
extern error_code_t im_usb_example_emmc_mode(bool usb) __attribute__((weak));

static int im_shell_emmc_mode_handler(int argc, char *argv[], void *user_ctx)
{
    error_code_t ret;
    (void)user_ctx;

    if (argc != 2 || (strcmp(argv[1], "dfs") && strcmp(argv[1], "usb"))) {
        im_shell_printf("Usage: emmc_mode dfs|usb\r\n");
        im_shell_printf("  dfs  controlled by the RTOS filesystem\r\n");
        im_shell_printf("  usb  exposed as a USB Mass Storage device\r\n");
        return 0;
    }
    ret = im_usb_example_emmc_mode ?
        im_usb_example_emmc_mode(strcmp(argv[1], "usb") == 0) : IM_ERR_UNSUPPORTED;
    if (ret != IM_OK) {
        im_shell_printf("eMMC switch to %s failed ret=%d\r\n", argv[1], ret);
    } else {
        im_shell_printf("eMMC mode: %s (%s)\r\n", argv[1],
                        strcmp(argv[1], "usb") == 0 ?
                        "USB Mass Storage device" : "RTOS filesystem control");
    }
    return ret;
}
#endif

static const im_shell_command_t s_usb_commands[] = {
#if defined(CONFIG_USB_GADGET_MASS_STORAGE) && defined(CONFIG_DFS_MSC_ADAPTER)
    {
        .name = "emmc_mode",
        .usage = "emmc_mode dfs|usb",
        .help = "switch eMMC: dfs = RTOS filesystem, usb = USB Mass Storage device",
        .handler = im_shell_emmc_mode_handler,
        .user_ctx = NULL,
    },
#endif
#ifdef CONFIG_USB_DUAL_ROLE
    {
        .name = "usb_role",
        .usage = "usb_role <func> [optional]",
        .help = "set the USB role",
        .handler = im_shell_usb_role_handler,
        .user_ctx = NULL,
    },
#endif
#ifdef CONFIG_USB_GADGET_NCM
    {
        .name = "ncm_dev",
        .usage = "ncm_dev <func> [optional]",
        .help = "set gadget ncm",
        .handler = im_shell_usb_gadget_ncm_handler,
        .user_ctx = NULL,
    },
#endif
#ifdef CONFIG_USB_HOST_CDC_NCM
    {
        .name = "ncm",
        .usage = "ncm <func> [optional_1] [optional_2] [optional_3]",
        .help = "set host ncm",
        .handler = im_shell_usb_host_ncm_handler,
        .user_ctx = NULL,
    },
#endif
    { .name = NULL },
};

error_code_t im_shell_cmd_usb_register(void)
{
    size_t index;
    error_code_t ret;

    for (index = 0U; s_usb_commands[index].name != NULL; index++) {
        ret = im_shell_register_command(&s_usb_commands[index]);
        if (ret != IM_OK) {
            return ret;
        }
    }
    return IM_OK;
}
