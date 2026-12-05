#include "../composite.h"
#include "f_mtp.h"
#include <common.h>
#include <os.h>
#include <usb/gadget_common.h>

#define MTP_DRIVER_DESC "Media Transfer Protocol Gadget"

/*-------------------------------------------------------------------------*/
static struct usb_device_descriptor s_mtp_device_desc = {
    .bLength = sizeof s_mtp_device_desc,
    .bDescriptorType = USB_DT_DEVICE,
    /* .bcdUSB          =   DYNAMIC */
    .bDeviceClass = USB_CLASS_PER_INTERFACE,
    /* .idVendor        =   DYNAMIC */
    /* .idProduct       =   DYNAMIC */
    .bNumConfigurations = 1,
};

static struct usb_string s_mtp_strings_dev[] = {
    [USB_GADGET_MANUFACTURER_IDX].s = "INGENIC",
    [USB_GADGET_PRODUCT_IDX].s = MTP_DRIVER_DESC,
    [USB_GADGET_SERIAL_IDX].s = "ingenic",
    {} /* end of list */
};

static struct usb_gadget_strings s_mtp_stringtab_dev = {
    .language = 0x0409, /* en-us */
    .strings = s_mtp_strings_dev,
};
static struct usb_gadget_strings *s_mtp_dev_strings[] = {
    &s_mtp_stringtab_dev,
    NULL,
};

static struct usb_configuration s_mtp_config_driver = {
    .label = "MTP Gadget",
    .bConfigurationValue = 1,
    /* .iConfiguration      =   DYNAMIC */
    .bmAttributes = USB_CONFIG_ATT_SELFPOWER,
};

/****************************** Configurations ******************************/

static struct mtp_config *s_mtp_cfg;
static struct usb_function *s_f_mtp;

static int mtp_do_config(struct usb_configuration *c) {
    int ret;

    s_f_mtp = mtp_function_alloc(s_mtp_cfg);
    if (IS_ERR(s_f_mtp))
        return PTR_ERR(s_f_mtp);

    ret = usb_add_function(c, s_f_mtp);
    if (ret < 0) {
        mtp_function_free(s_f_mtp);
        s_f_mtp = NULL;
    }

    return ret;
}

/****************************** Gadget Bind ******************************/

static int mtp_bind(struct usb_composite_dev *cdev) {
    int status;

    if (s_mtp_cfg->manufacturer)
        s_mtp_strings_dev[USB_GADGET_MANUFACTURER_IDX].s =
            s_mtp_cfg->manufacturer;
    if (s_mtp_cfg->product)
        s_mtp_strings_dev[USB_GADGET_PRODUCT_IDX].s = s_mtp_cfg->product;
    if (s_mtp_cfg->serialnumber)
        s_mtp_strings_dev[USB_GADGET_SERIAL_IDX].s = s_mtp_cfg->serialnumber;

    status = usb_string_ids_tab(cdev, s_mtp_strings_dev);
    if (status < 0)
        return status;

    s_mtp_device_desc.iManufacturer =
        s_mtp_strings_dev[USB_GADGET_MANUFACTURER_IDX].id;
    s_mtp_device_desc.iProduct = s_mtp_strings_dev[USB_GADGET_PRODUCT_IDX].id;
    s_mtp_device_desc.iSerialNumber =
        s_mtp_strings_dev[USB_GADGET_SERIAL_IDX].id;

    return usb_add_config(cdev, &s_mtp_config_driver, mtp_do_config);
}

static int mtp_unbind(struct usb_composite_dev *cdev) {
    if (s_f_mtp) {
        mtp_function_free(s_f_mtp);
        s_f_mtp = NULL;
    }

    return 0;
}

static struct usb_composite_driver s_mtp_driver = {
    .name = "mtp",
    .dev = &s_mtp_device_desc,
    .strings = s_mtp_dev_strings,
    .max_speed = USB_SPEED_HIGH,
    .bind = mtp_bind,
    .unbind = mtp_unbind
};

int gadget_mtp_init(const struct gadget_id *id, struct mtp_config *config) {
    int ret;

    if (!id || !config)
        return -EINVAL;

    /* Unlike mass-storage, MTP does not create backing devices here.  The
     * caller owns the storage object, which must be the only usable store
     * before the function can enumerate as MTP. */
    if (!config->storage || config->storage_count != 1U)
        return -EINVAL;
    if (!config->storage[0].get_info || !config->storage[0].objects)
        return -EINVAL;

    s_mtp_device_desc.idVendor = id->vendor_id;
    s_mtp_device_desc.idProduct = id->product_id;
    s_mtp_cfg = config;
    ret = usb_composite_probe(&s_mtp_driver);
    if (ret < 0)
        s_mtp_cfg = NULL;
    return ret;
}

void gadget_mtp_cleanup(void) {
    usb_composite_unregister(&s_mtp_driver);
    s_mtp_cfg = NULL;
}
