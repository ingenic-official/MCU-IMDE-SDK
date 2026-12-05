#include "../composite.h"
#include "f_accessory.h"
#include "common.h"
#include <os.h>
#include <usb/gadget_common.h>

#define ACCESSORY_DRIVER_DESC "Android Accessory Gadget"

/*-------------------------------------------------------------------------*/
static struct usb_device_descriptor s_acc_device_desc = {
    .bLength = sizeof s_acc_device_desc,
    .bDescriptorType = USB_DT_DEVICE,
    /* .bcdUSB          =   DYNAMIC */
    .bDeviceClass = USB_CLASS_PER_INTERFACE,
    /* .idVendor        =   DYNAMIC */
    /* .idProduct       =   DYNAMIC */
    .bNumConfigurations = 1,
};

static struct usb_string s_acc_strings_dev[] = {
    [USB_GADGET_MANUFACTURER_IDX].s = "INGENIC",
    [USB_GADGET_PRODUCT_IDX].s = ACCESSORY_DRIVER_DESC,
    [USB_GADGET_SERIAL_IDX].s = "ingenic",
    {} /* end of list */
};

static struct usb_gadget_strings s_acc_stringtab_dev = {
    .language = 0x0409, /* en-us */
    .strings = s_acc_strings_dev,
};
static struct usb_gadget_strings *s_acc_dev_strings[] = {
    &s_acc_stringtab_dev,
    NULL,
};

static struct usb_configuration s_acc_config_driver = {
    .label = "Accessory Gadget",
    .bConfigurationValue = 1,
    /* .iConfiguration      =   DYNAMIC */
    .bmAttributes = USB_CONFIG_ATT_SELFPOWER,
};

/****************************** Configurations ******************************/

static struct accessory_config *s_acc_cfg;
static struct usb_function *s_f_acc;

static int accessory_do_config(struct usb_configuration *c)
{
    int ret;

    s_f_acc = accessory_function_alloc(s_acc_cfg);
    if (IS_ERR(s_f_acc)) {
        ret = PTR_ERR(s_f_acc);
        s_f_acc = NULL;
        return ret;
    }

    ret = usb_add_function(c, s_f_acc);
    if (ret < 0) {
        accessory_function_free(s_f_acc);
        s_f_acc = NULL;
    }

    return ret;
}

/****************************** Gadget Bind ******************************/

static int accessory_bind(struct usb_composite_dev *cdev)
{
    int status;

    s_acc_strings_dev[USB_GADGET_MANUFACTURER_IDX].s = "INGENIC";
    s_acc_strings_dev[USB_GADGET_PRODUCT_IDX].s = ACCESSORY_DRIVER_DESC;
    s_acc_strings_dev[USB_GADGET_SERIAL_IDX].s = "ingenic";

    if (s_acc_cfg->manufacturer)
        s_acc_strings_dev[USB_GADGET_MANUFACTURER_IDX].s = s_acc_cfg->manufacturer;
    if (s_acc_cfg->product)
        s_acc_strings_dev[USB_GADGET_PRODUCT_IDX].s = s_acc_cfg->product;
    else if (s_acc_cfg->model)
        s_acc_strings_dev[USB_GADGET_PRODUCT_IDX].s = s_acc_cfg->model;
    else if (s_acc_cfg->description)
        s_acc_strings_dev[USB_GADGET_PRODUCT_IDX].s = s_acc_cfg->description;
    if (s_acc_cfg->serialnumber)
        s_acc_strings_dev[USB_GADGET_SERIAL_IDX].s = s_acc_cfg->serialnumber;
    else if (s_acc_cfg->serial)
        s_acc_strings_dev[USB_GADGET_SERIAL_IDX].s = s_acc_cfg->serial;

    status = usb_string_ids_tab(cdev, s_acc_strings_dev);
    if (status < 0)
        return status;

    s_acc_device_desc.iManufacturer = s_acc_strings_dev[USB_GADGET_MANUFACTURER_IDX].id;
    s_acc_device_desc.iProduct = s_acc_strings_dev[USB_GADGET_PRODUCT_IDX].id;
    s_acc_device_desc.iSerialNumber = s_acc_strings_dev[USB_GADGET_SERIAL_IDX].id;

    return usb_add_config(cdev, &s_acc_config_driver, accessory_do_config);
}

static int accessory_unbind(struct usb_composite_dev *cdev)
{
    (void)cdev;

    if (s_f_acc) {
        accessory_function_free(s_f_acc);
        s_f_acc = NULL;
    }

    return 0;
}

static struct usb_composite_driver s_accessory_driver = {
    .name = "accessory",
    .dev = &s_acc_device_desc,
    .strings = s_acc_dev_strings,
    .max_speed = USB_SPEED_HIGH,
    .bind = accessory_bind,
    .unbind = accessory_unbind
};

int gadget_accessory_init(const struct gadget_id *id,
                          struct accessory_config *config)
{
    int ret;

    if (!id || !config)
        return -EINVAL;

    s_acc_device_desc.idVendor = id->vendor_id;
    s_acc_device_desc.idProduct = id->product_id;
    s_acc_cfg = config;

    ret = usb_composite_probe(&s_accessory_driver);
    if (ret < 0)
        s_acc_cfg = NULL;

    return ret;
}

void gadget_accessory_cleanup(void)
{
    if (!s_acc_cfg)
        return;

    usb_composite_unregister(&s_accessory_driver);
    s_acc_cfg = NULL;
}
