#include "im_usb_example.h"
#include "im_log.h"
#include <stdio.h>

/* Select one usage example. Valid values are listed in im_usb_example_id_t. */
#define IM_USB_EXAMPLE_SELECTION    IM_USB_EXAMPLE_GADGET_CDC_SERIAL

int main(void)
{
    error_code_t ret = IM_OK;

    switch (IM_USB_EXAMPLE_SELECTION) {
    case IM_USB_EXAMPLE_GADGET_MASS_STORAGE_NOR:
        IM_LOGI("USB gadget mass storage NOR example begin");
        ret = im_usb_example_gadget_mass_storage_nor_run();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget mass storage NOR example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_MASS_STORAGE_EMMC:
        IM_LOGI("USB gadget mass storage eMMC example begin");
        ret = im_usb_example_gadget_mass_storage_emmc_run();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget mass storage eMMC example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_MASS_STORAGE_EMMC_DFS:
        IM_LOGI("USB gadget mass storage eMMC DFS example begin");
        ret = im_usb_example_gadget_mass_storage_emmc_dfs_run();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget mass storage eMMC DFS example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_CDC_SERIAL:
        IM_LOGI("USB gadget CDC serial example begin");
        ret = im_usb_example_gadget_usb_serial_test();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget CDC serial example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_GENERIC_BULK:
        IM_LOGI("USB gadget generic bulk example begin");
        ret = im_usb_example_gadget_generic_bulk_test();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget generic bulk example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_ACCESSORY:
        IM_LOGI("USB gadget Android Open Accessory example begin");
        ret = im_usb_example_gadget_accessory_test();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget Android Open Accessory example failed ret=%d",
                    (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_HID_KEYBOARD_MOUSE:
        IM_LOGI("USB gadget HID keyboard and mouse example begin");
        ret = im_usb_example_gadget_hid_keyboard_mouse_test();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget HID keyboard and mouse example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_HID_KEYBOARD_MOUSE2:
        IM_LOGI("USB gadget HID keyboard and mouse2 example begin");
        ret = im_usb_example_gadget_hid_keyboard_mouse2_test();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget HID keyboard and mouse2 example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_HID_KEYBOARD:
        IM_LOGI("USB gadget HID keyboard example begin");
        ret = im_usb_example_gadget_hid_keyboard_test();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget HID keyboard example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_HID_MOUSE:
        IM_LOGI("USB gadget HID mouse example begin");
        ret = im_usb_example_gadget_hid_mouse_test();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget HID mouse example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_HID_VENDOR:
        IM_LOGI("USB gadget HID vendor example begin");
        ret = im_usb_example_gadget_hid_vendor_test();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget HID vendor example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_HID_WAKEUP:
        IM_LOGI("USB gadget HID wakeup example begin");
        ret = im_usb_example_gadget_hid_wakeup_test();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget HID wakeup example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_MASS_STORAGE:
        IM_LOGI("USB gadget mass storage example begin");
        ret = im_usb_example_gadget_mass_storage_test();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget mass storage example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_MTP:
        IM_LOGI("USB gadget MTP example begin");
        ret = im_usb_example_gadget_mtp_test();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget MTP example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_NCM:
        IM_LOGI("USB gadget NCM example begin");
        ret = im_usb_example_gadget_ncm_test();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget NCM example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_PRINTER:
        IM_LOGI("USB gadget printer example begin");
        ret = im_usb_example_gadget_printer_test();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget printer example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_RNDIS:
        IM_LOGI("USB gadget RNDIS example begin");
        ret = im_usb_example_gadget_rndis_test();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget RNDIS example failed ret=%d", (int) ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_SERIAL_HID:
        IM_LOGI("USB gadget serial HID example begin");
        ret = im_usb_example_gadget_serial_hid_test();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget serial HID example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_UAC:
        IM_LOGI("USB gadget UAC audio example begin");
        ret = im_usb_example_gadget_uac_audio_test();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget UAC audio example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_UVC_GC0308:
        IM_LOGI("USB gadget UVC GC0308 example begin");
        ret = im_usb_example_gadget_uvc_gc0308_test();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget UVC GC0308 example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_UVC_HID:
        IM_LOGI("USB gadget UVC HID example begin");
        ret = im_usb_example_gadget_uvc_hid_test();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget UVC HID example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_UVC_N:
        IM_LOGI("USB gadget UVC N example begin");
        ret = im_usb_example_gadget_uvc_n_test();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget UVC N example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_UVC_CDC:
        IM_LOGI("USB gadget UVC CDC example begin");
        ret = im_usb_example_gadget_uvc_cdc_test();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget UVC CDC example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_UVC:
        IM_LOGI("USB gadget UVC example begin");
        ret = im_usb_example_gadget_uvc_test();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget UVC example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_UVC_MJPEG:
        IM_LOGI("USB gadget UVC MJPEG example begin");
        ret = im_usb_example_gadget_uvc_mjpeg_test();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget UVC MJPEG example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_GADGET_WINUSB:
        IM_LOGI("USB gadget WinUSB example begin");
        ret = im_usb_example_gadget_winusb_test();
        if (ret != IM_OK) {
            IM_LOGE("USB gadget WinUSB example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_HOST_CDC_ACM:
        IM_LOGI("USB host CDC ACM example begin");
        ret = im_usb_example_host_cdc_acm_test();
        if (ret != IM_OK) {
            IM_LOGE("USB host CDC ACM example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_HOST_CH341:
        IM_LOGI("USB host CH341 example begin");
        ret = im_usb_example_host_ch341_test();
        if (ret != IM_OK) {
            IM_LOGE("USB host CH341 example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_HOST_HID_VENDOR:
        IM_LOGI("USB host HID vendor example begin");
        ret = im_usb_example_host_hid_vendor_test();
        if (ret != IM_OK) {
            IM_LOGE("USB host HID vendor example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_HOST_MOUSE:
        IM_LOGI("USB host mouse example begin");
        ret = im_usb_example_host_mouse_test();
        if (ret != IM_OK) {
            IM_LOGE("USB host mouse example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_HOST_KEYBOARD:
        IM_LOGI("USB host keyboard example begin");
        ret = im_usb_example_host_keyboard_test();
        if (ret != IM_OK) {
            IM_LOGE("USB host keyboard example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_HOST_UVC:
        IM_LOGI("USB host UVC example begin");
        ret = im_usb_example_host_uvc_test();
        if (ret != IM_OK) {
            IM_LOGE("USB host UVC example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_HOST_NCM:
        IM_LOGI("USB host cdc-ncm example begin");
        ret = im_usb_example_host_ncm();
        if (ret != IM_OK) {
            IM_LOGE("USB host cdc-ncm example failed ret=%d", (int)ret);
        }
        break;
    case IM_USB_EXAMPLE_HOST_MSC:
        IM_LOGI("USB host mass storage example begin");
        ret = im_usb_example_host_msc();
        if (ret != IM_OK) {
            IM_LOGE("USB host mass storage example failed ret=%d", (int)ret);
        }
        break;
    default:
        ret = IM_ERR_INVALID_PARAM;
        break;
    }

    /* Report the selected example result from the test application. */
    if (ret != IM_OK) {
        IM_LOGE("USB example failed ret=%d", (int)ret);
    }

    return (int)ret;
}
