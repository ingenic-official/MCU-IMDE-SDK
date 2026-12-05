#include <common.h>
#include <os.h>
#include <im_time.h>
#ifdef CONFIG_DRIVER_DTRNG
#include <hal_dtrng.h>
#endif
#include <usb/gadget_rndis.h>

#include "../composite.h"

#define RNDIS_DEFAULT_MTU   1500
#define RNDIS_MAC_LEN       6U

enum rndis_mac_role_t { RNDIS_MAC_ROLE_DEVICE = 0x4dU, RNDIS_MAC_ROLE_HOST = 0xb2U };
static const uint8_t s_rndis_fallback_mac[RNDIS_MAC_LEN] =
    { 0x02U, 0x5aU, 0x5bU, 0x5cU, 0x5dU, 0x00U };
static uint32_t s_rndis_fallback_counter;

struct usb_function *rndis_device_alloc(struct usb_rndis_param *param);
void rndis_device_free(struct usb_function *f);

#define DRIVER_DESC		"Ethernet Gadget"
#define DRIVER_VERSION		"Memorial Day 2008"
#define PREFIX			"RNDIS/"

/*-------------------------------------------------------------------------*/

static struct usb_device_descriptor device_desc = {
    .bLength =        sizeof device_desc,
    .bDescriptorType =    USB_DT_DEVICE,

    /* .bcdUSB = DYNAMIC */

    .bDeviceClass =    USB_CLASS_PER_INTERFACE,
    .bDeviceSubClass =    0,
    .bDeviceProtocol =    0,
    /* .bMaxPacketSize0 = f(hardware) */

    /* .idVendor = DYNAMIC */
    /* .idProduct = DYNAMIC */
    /* .iManufacturer = DYNAMIC */
    /* .iProduct = DYNAMIC */
    .bNumConfigurations =    1,
};

static struct usb_string strings_dev[] = {
    [USB_GADGET_MANUFACTURER_IDX].s = "INGENIC",
    [USB_GADGET_PRODUCT_IDX].s = PREFIX DRIVER_DESC,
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

static struct usb_configuration rndis_config_driver = {
    .label            = "RNDIS",
    .bConfigurationValue    = 1,
    /* .iConfiguration = DYNAMIC */
    .bmAttributes        = USB_CONFIG_ATT_SELFPOWER,
};

/****************************** Configurations ******************************/

static struct usb_rndis_param rndis_param;
static struct usb_function *f_rndis;
#ifdef CONFIG_DRIVER_DTRNG
static bool rndis_dtrng_ready;
#endif

#ifdef CONFIG_DRIVER_DTRNG
static void rndis_dtrng_init(void)
{
	hal_dtrng_init_t init;

	if (hal_dtrng_init_config_default(&init) == IM_OK &&
		hal_dtrng_init(DTRNG, &init) == IM_OK)
		rndis_dtrng_ready = true;
}
#else
static void rndis_dtrng_init(void){}
#endif

static int rndis_do_config(struct usb_configuration *c)
{
    int status = 0;

    f_rndis = rndis_device_alloc(&rndis_param);
    if (IS_ERR(f_rndis))
        return PTR_ERR(f_rndis);

    status = usb_add_function(c, f_rndis);
    if (status < 0){
        printf( "usb_add_function f_rndis fail\n");
        rndis_device_free(f_rndis);
    }

    return status;
}

static int rndis_bind(struct usb_composite_dev *cdev)
{
    int status;

    status = usb_string_ids_tab(cdev, strings_dev);
    if (status < 0)
        return status;

    device_desc.iManufacturer = strings_dev[USB_GADGET_MANUFACTURER_IDX].id;
    device_desc.iProduct = strings_dev[USB_GADGET_PRODUCT_IDX].id;

    status = usb_add_config(cdev, &rndis_config_driver, rndis_do_config);
    return status;
}

static int rndis_unbind(struct usb_composite_dev *cdev)
{
    (void)cdev;
    rndis_device_free(f_rndis);
    return 0;
}

static struct usb_composite_driver rndisg_driver = {
    .name        = "g_rndis",
    .dev        = &device_desc,
    .strings    = dev_strings,
    .max_speed    = USB_SPEED_HIGH,
    .bind        = rndis_bind,
    .unbind        = rndis_unbind,
};

static bool rndis_mac_valid(const uint8_t mac[RNDIS_MAC_LEN])
{
    size_t i;
    bool zero = true, ff = true;
    if (mac == NULL)
        return false;

    for (i = 0; i < RNDIS_MAC_LEN; ++i) {
        zero &= mac[i] == 0U;
        ff &= mac[i] == 0xffU;
    }
    return !zero && !ff && !(mac[0] & 0x01U);
}

static void rndis_mac_local_unicast(uint8_t mac[RNDIS_MAC_LEN])
{
    mac[0] = (uint8_t)((mac[0] & 0xfeU) | 0x02U);
}

static void rndis_mac_fallback(uint8_t mac[RNDIS_MAC_LEN], enum rndis_mac_role_t role)
{
    uint64_t now = sys_time_get_us();
    uint32_t counter = __atomic_add_fetch(&s_rndis_fallback_counter, 1U,
                                          __ATOMIC_RELAXED);

    memcpy(mac, s_rndis_fallback_mac, RNDIS_MAC_LEN);
    mac[1] ^= (uint8_t)(now >> 8);
    mac[2] ^= (uint8_t)(now >> 16);
    mac[3] ^= (uint8_t)(now >> 24);
    mac[4] ^= (uint8_t)counter;
    mac[5] = (uint8_t)(role ^ (uint8_t)(counter >> 8));
    rndis_mac_local_unicast(mac);
}

static void rndis_mac_generate(uint8_t mac[RNDIS_MAC_LEN], enum rndis_mac_role_t role)
{
    if (mac == NULL)
        return;

#ifdef CONFIG_DRIVER_DTRNG
    uint32_t random;
    size_t i;

    if (rndis_dtrng_ready) {
        for (i = 0; i < RNDIS_MAC_LEN; ++i) {
            if (hal_dtrng_random_get(DTRNG, &random) != IM_OK)
                break;
            mac[i] = (uint8_t)random;
        }
        if (i == RNDIS_MAC_LEN) {
            rndis_mac_local_unicast(mac);
            if (rndis_mac_valid(mac))
                return;
        }
    }
#endif
    rndis_mac_fallback(mac, role);
}

int gadget_rndis_init(const struct gadget_id *id, struct usb_rndis_param *param)
{
    int ret;

    if (id == NULL)
        panic("gadget_rndis_init param id is NULL! \n");

    device_desc.idVendor = id->vendor_id;
    device_desc.idProduct = id ->product_id;

    if (param) {
        memcpy(&rndis_param, param, sizeof(rndis_param));
    }

    if (!rndis_param.mtu)
        rndis_param.mtu = RNDIS_DEFAULT_MTU;

    rndis_dtrng_init();
    if (!rndis_mac_valid(rndis_param.dev_mac))
        rndis_mac_generate(rndis_param.dev_mac, RNDIS_MAC_ROLE_DEVICE);
    if (!rndis_mac_valid(rndis_param.host_mac))
        rndis_mac_generate(rndis_param.host_mac, RNDIS_MAC_ROLE_HOST);
    if (!memcmp(rndis_param.dev_mac, rndis_param.host_mac, RNDIS_MAC_LEN)) {
        rndis_mac_generate(rndis_param.host_mac, RNDIS_MAC_ROLE_HOST);
        if (!memcmp(rndis_param.dev_mac, rndis_param.host_mac, RNDIS_MAC_LEN))
            rndis_param.host_mac[RNDIS_MAC_LEN - 1U] ^= 0x01U;
    }

    /* The final adjustment must remain a valid unicast, non-reserved MAC. */
    if (!rndis_mac_valid(rndis_param.dev_mac))
        rndis_mac_fallback(rndis_param.dev_mac, RNDIS_MAC_ROLE_DEVICE);
    if (!rndis_mac_valid(rndis_param.host_mac))
        rndis_mac_fallback(rndis_param.host_mac, RNDIS_MAC_ROLE_HOST);
    if (!memcmp(rndis_param.dev_mac, rndis_param.host_mac, RNDIS_MAC_LEN))
        rndis_param.host_mac[RNDIS_MAC_LEN - 1U] ^= 0x01U;

    ret = usb_composite_probe(&rndisg_driver);

    return ret;
}

void gadget_rndis_cleanup(void)
{
    usb_composite_unregister(&rndisg_driver);
    memset(&rndis_param, 0, sizeof(rndis_param));
#ifdef CONFIG_DRIVER_DTRNG
    if (rndis_dtrng_ready)
        (void)hal_dtrng_deinit(DTRNG);
    rndis_dtrng_ready = false;
#endif
}
