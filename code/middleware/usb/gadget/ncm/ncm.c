#include <os.h>
#include <common.h>
#define NCM_USE_DTRNG_RANDOM_MAC    0

#if NCM_USE_DTRNG_RANDOM_MAC
#ifndef CONFIG_DRIVER_DTRNG
#error "NCM_USE_DTRNG_RANDOM_MAC requires CONFIG_DRIVER_DTRNG"
#endif
#include <hal_dtrng.h>
#endif
#include <usb/ch9.h>
#include <usb/gadget_ncm.h>
#include <lwip/netifapi.h>
#include <lwip/inet.h>
#include <lwip/ip6_addr.h>

#include "../composite.h"
#include "f_ncm.h"

#define NCM_DEFAULT_MTU     1500

#define DRIVER_DESC         "NCM Gadget"

/*-------------------------------------------------------------------------*/

static struct usb_device_descriptor device_desc = {
    .bLength =        sizeof device_desc,
    .bDescriptorType =    USB_DT_DEVICE,

    /* .bcdUSB = DYNAMIC */

    .bDeviceClass =        USB_CLASS_COMM,
    .bDeviceSubClass =    0,
    .bDeviceProtocol =    0,
    /* .bMaxPacketSize0 = f(hardware) */

    /* .idVendor = DYNAMIC */
    /* .idProduct = DYNAMIC */
    /* .bcdDevice = f(hardware) */
    /* .iManufacturer = DYNAMIC */
    /* .iProduct = DYNAMIC */
    .bNumConfigurations =    1,
};

/* string IDs are assigned dynamically */
static struct usb_string strings_dev[] = {
    [USB_GADGET_MANUFACTURER_IDX].s = "INGENIC",
    [USB_GADGET_PRODUCT_IDX].s = DRIVER_DESC,
    [USB_GADGET_SERIAL_IDX].s = "",
    {  } /* end of list */
};

static struct usb_gadget_strings stringtab_dev = {
    .language    = 0x0409,    /* en-us */
    .strings    = strings_dev,
};

static struct usb_gadget_strings *dev_strings[] = {
    &stringtab_dev,
    NULL,
};

static struct usb_configuration ncm_config_driver = {
    /* .label = f(hardware) */
    .label              = "CDC Ethernet (NCM)",
    .bConfigurationValue    = 1,
    /* .iConfiguration = DYNAMIC */
    .bmAttributes       = USB_CONFIG_ATT_SELFPOWER,
};

/****************************** Configurations ******************************/

static struct usb_ncm_param ncm_param;
static struct usb_function *f_ncm;
#if NCM_USE_DTRNG_RANDOM_MAC
static bool ncm_dtrng_ready;

static void ncm_dtrng_init(void)
{
    hal_dtrng_init_t init;

    if (hal_dtrng_init_config_default(&init) == IM_OK &&
        hal_dtrng_init(DTRNG, &init) == IM_OK)
        ncm_dtrng_ready = true;
}
#else
static void ncm_dtrng_init(void)
{
}
#endif

static int ncm_do_config(struct usb_configuration *c)
{
    int status;

    f_ncm = ncm_device_alloc(&ncm_param);
    if (IS_ERR(f_ncm))
        return PTR_ERR(f_ncm);

    status = usb_add_function(c, f_ncm);
    if (status < 0) {
        printf( "usb_add_function f_ncm fail\n");
        ncm_device_free(f_ncm);
    }

    return status;
}

static int ncm_bind(struct usb_composite_dev *cdev)
{
    int status;

    status = usb_string_ids_tab(cdev, strings_dev);
    if (status < 0)
        return status;

    device_desc.iManufacturer = strings_dev[USB_GADGET_MANUFACTURER_IDX].id;
    device_desc.iProduct = strings_dev[USB_GADGET_PRODUCT_IDX].id;

    status = usb_add_config(cdev, &ncm_config_driver, ncm_do_config);
    return status;
}

static int ncm_unbind(struct usb_composite_dev *cdev)
{
    ncm_device_free(f_ncm);
    f_ncm = NULL;
    return 0;
}

static struct usb_composite_driver ncmg_driver = {
    .name       = "g_ncm",
    .dev        = &device_desc,
    .strings    = dev_strings,
    .max_speed  = USB_SPEED_HIGH,
    .bind       = ncm_bind,
    .unbind     = ncm_unbind,
};

#if !NCM_USE_DTRNG_RANDOM_MAC
static int ncm_mac_is_zero(const unsigned char *mac)
{
    int i;

    for (i = 0; i < 6; i++)
        if (mac[i])
            return 0;

    return 1;
}
#endif

static void ncm_set_default_mac(unsigned char *mac, int host)
{
    static const unsigned char default_dev_mac[6] = {0x02, 0x12, 0x34, 0x56, 0x78, 0x9a};
    static const unsigned char default_host_mac[6] = {0x02, 0x12, 0x34, 0x56, 0x78, 0x9b};

    memcpy(mac, host ? default_host_mac : default_dev_mac, 6);
}

static void check_mac_valid(unsigned char *mac, int host)
{
#if NCM_USE_DTRNG_RANDOM_MAC
    uint32_t random;
    int i;

    (void)host;

    for (i = 0; i < 6 && ncm_dtrng_ready; i++) {
        if (hal_dtrng_random_get(DTRNG, &random) != IM_OK)
            break;
        mac[i] = (unsigned char)random;
    }

    if (i != 6) {
        ncm_set_default_mac(mac, host);
        return;
    }

    mac[0] &= 0xfe;    /* clear multicast bit */
    mac[0] |= 0x02;    /* set local assignment bit (IEEE802) */
#else
    if (!ncm_mac_is_zero(mac))
        return;

    ncm_set_default_mac(mac, host);
#endif
}

int gadget_ncm_init(const struct gadget_id *id, struct usb_ncm_param *param)
{
    int ret;

    if (id == NULL)
        panic("gadget_ncm_init param id is NULL! \n");

    device_desc.idVendor = id->vendor_id;
    device_desc.idProduct = id ->product_id;

    if (param)
        memcpy(&ncm_param, param, sizeof(ncm_param));

    if (!ncm_param.mtu)
        ncm_param.mtu = NCM_DEFAULT_MTU;

    ncm_dtrng_init();
    check_mac_valid(ncm_param.dev_mac, 0);
    check_mac_valid(ncm_param.host_mac, 1);

    ret = usb_composite_probe(&ncmg_driver);

    return ret;
}

void gadget_ncm_cleanup(void)
{
    usb_composite_unregister(&ncmg_driver);
    memset(&ncm_param, 0, sizeof(ncm_param));
#if NCM_USE_DTRNG_RANDOM_MAC
    if (ncm_dtrng_ready)
        (void)hal_dtrng_deinit(DTRNG);
    ncm_dtrng_ready = false;
#endif
}

struct netif *gadget_ncm_get_netif(void)
{
    return ncm_get_active_netif();
}

int gadget_ncm_set_link(bool up)
{
    struct netif *netif;
    err_t err;

    netif = gadget_ncm_get_netif();
    if (!netif)
        return -ENODEV;

    if (up && !ncm_netif_is_connected(netif))
        return -ENOLINK;

    if (up)
        err = netifapi_netif_set_link_up(netif);
    else
        err = netifapi_netif_set_link_down(netif);

    if (err != ERR_OK)
        return err;

    ncm_netif_link_state_changed(netif);
    return 0;
}

int gadget_ncm_set_ipv4(const char *ip, const char *netmask, const char *gw)
{
    struct netif *netif;
    ip4_addr_t ipaddr;
    ip4_addr_t nm;
    ip4_addr_t gateway;
    err_t err;

    netif = gadget_ncm_get_netif();
    if (!netif)
        return -ENODEV;

    if (!ip4addr_aton(ip, &ipaddr) ||
        !ip4addr_aton(netmask, &nm) ||
        !ip4addr_aton(gw, &gateway))
        return -EINVAL;

    err = netifapi_netif_set_addr(netif, &ipaddr, &nm, &gateway);
    if (err != ERR_OK)
        return err;

    netifapi_netif_set_up(netif);
    ncm_netif_link_state_changed(netif);
    return 0;
}

int gadget_ncm_set_ipv6(const char *ip6, int prefix_len)
{
#if LWIP_IPV6
    struct netif *netif;
    ip6_addr_t ipaddr;

    netif = gadget_ncm_get_netif();
    if (!netif)
        return -ENODEV;

    if (prefix_len != 64)
        return -EINVAL;

    if (!ip6addr_aton(ip6, &ipaddr))
        return -EINVAL;

    netif_ip6_addr_set(netif, 1, &ipaddr);
#if LWIP_IPV6_ADDRESS_LIFETIMES
    netif_ip6_addr_set_valid_life(netif, 1, IP6_ADDR_LIFE_STATIC);
    netif_ip6_addr_set_pref_life(netif, 1, IP6_ADDR_LIFE_STATIC);
#endif
    netif_ip6_addr_set_state(netif, 1, IP6_ADDR_PREFERRED);
    netifapi_netif_set_up(netif);
    ncm_netif_link_state_changed(netif);
    return 0;
#else
    (void)ip6;
    (void)prefix_len;
    return -EOPNOTSUPP;
#endif
}

int gadget_ncm_clear_ipv6(void)
{
#if LWIP_IPV6
    struct netif *netif;
    ip6_addr_t zero;

    netif = gadget_ncm_get_netif();
    if (!netif)
        return -ENODEV;

    ip6_addr_set_zero(&zero);
    netif_ip6_addr_set_state(netif, 1, IP6_ADDR_INVALID);
    netif_ip6_addr_set(netif, 1, &zero);
#if LWIP_IPV6_ADDRESS_LIFETIMES
    netif_ip6_addr_set_valid_life(netif, 1, IP6_ADDR_LIFE_STATIC);
    netif_ip6_addr_set_pref_life(netif, 1, IP6_ADDR_LIFE_STATIC);
#endif
    return 0;
#else
    return -EOPNOTSUPP;
#endif
}
