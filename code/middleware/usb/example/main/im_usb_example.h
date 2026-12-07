/**
 * @file im_usb_example.h
 * @brief Selectable USB middleware usage examples.
 */
#ifndef IM_USB_EXAMPLE_H
#define IM_USB_EXAMPLE_H

#include "im_error.h"
#include "common/im_include_bin.h"
#include <os.h>
#include <stdbool.h>
#include <string.h>
#include <usb/common.h>
#include <usb/usb_errno_compat.h>
#include <usb/little_things.h>
#include <usb/usb.h>

/** @brief USB Host/Device example selected by main.c. */
typedef enum {
    /** Expose the NOR data partition as a USB disk. */
    IM_USB_EXAMPLE_GADGET_MASS_STORAGE_NOR,
    /** Expose the eMMC user area as a USB disk. */
    IM_USB_EXAMPLE_GADGET_MASS_STORAGE_EMMC,
    /** Switch eMMC ownership between USB and DFS. */
    IM_USB_EXAMPLE_GADGET_MASS_STORAGE_EMMC_DFS,
    /** Expose a CDC serial endpoint to the host. */
    IM_USB_EXAMPLE_GADGET_CDC_SERIAL,
    /** Expose a generic bulk endpoint to the host. */
    IM_USB_EXAMPLE_GADGET_GENERIC_BULK,
    /** Expose an Android Open Accessory loopback device to the host. */
    IM_USB_EXAMPLE_GADGET_ACCESSORY,
    /** Expose a HID keyboard and mouse to the host. */
    IM_USB_EXAMPLE_GADGET_HID_KEYBOARD_MOUSE,
    /** Expose a HID keyboard and mouse to the host. */
    IM_USB_EXAMPLE_GADGET_HID_KEYBOARD_MOUSE2,
    /** Expose a HID keyboard to the host. */
    IM_USB_EXAMPLE_GADGET_HID_KEYBOARD,
    /** Expose a HID mouse to the host. */
    IM_USB_EXAMPLE_GADGET_HID_MOUSE,
    /** Expose a HID vendor device to the host. */
    IM_USB_EXAMPLE_GADGET_HID_VENDOR,
    /** Expose a HID keyboard wakeup device to the host. */
    IM_USB_EXAMPLE_GADGET_HID_WAKEUP,
    /** Expose a mass storage device to the host. */
    IM_USB_EXAMPLE_GADGET_MASS_STORAGE,
    /** Expose an MTP device to the host. */
    IM_USB_EXAMPLE_GADGET_MTP,
    /** Expose a NCM device to the host. */
    IM_USB_EXAMPLE_GADGET_NCM,
    /** Expose a printer device to the host. */
    IM_USB_EXAMPLE_GADGET_PRINTER,
    /** Expose a RNDIS device to the host. */
    IM_USB_EXAMPLE_GADGET_RNDIS,
    /** Expose a serial HID device to the host. */
    IM_USB_EXAMPLE_GADGET_SERIAL_HID,
    /** Expose a UAC audio device to the host. */
    IM_USB_EXAMPLE_GADGET_UAC,
    /** Expose a UVC device with GC0308 sensor to the host. */
    IM_USB_EXAMPLE_GADGET_UVC_GC0308,
    /** Expose a UVC device with HID to the host. */
    IM_USB_EXAMPLE_GADGET_UVC_HID,
    /** Expose a UVC device with N sensor to the host. */
    IM_USB_EXAMPLE_GADGET_UVC_N,
    /** Expose a UVC device with CDC to the host. */
    IM_USB_EXAMPLE_GADGET_UVC_CDC,
    /** Expose a UVC device to the host. */
    IM_USB_EXAMPLE_GADGET_UVC,
    /** Expose a UVC device with MJPEG support to the host. */
    IM_USB_EXAMPLE_GADGET_UVC_MJPEG,
    /** Expose a WinUSB device to the host. */
    IM_USB_EXAMPLE_GADGET_WINUSB,
    /** Use the CDC ACM host driver to communicate with a CDC ACM device. */
    IM_USB_EXAMPLE_HOST_CDC_ACM,
    /** Use the CH341 host driver to communicate with a CH341 device. */
    IM_USB_EXAMPLE_HOST_CH341,
    /** Use the HID vendor host driver to communicate with a HID vendor device. */
    IM_USB_EXAMPLE_HOST_HID_VENDOR,
    /** Use the mouse host driver to communicate with a HID mouse device. */
    IM_USB_EXAMPLE_HOST_MOUSE,
    /** Use the keyboard host driver to communicate with a HID keyboard device. */
    IM_USB_EXAMPLE_HOST_KEYBOARD,
    /** Use the UVC host driver to communicate with a UVC device. */
    IM_USB_EXAMPLE_HOST_UVC,
    /** Use the mass storage host driver to communicate with a mass storage device. */
    IM_USB_EXAMPLE_HOST_MSC,
    /** Use the NCM host driver to communicate with a NCM device. */
    IM_USB_EXAMPLE_HOST_NCM,
} im_usb_example_id_t;

/**
 * @brief Start the NOR-backed USB device mass storage example.
 * @return IM_OK on success, otherwise an SDK error code.
 * @note Call from thread context. The function initializes the USB device
 *       controller and the mass storage gadget, then returns while the
 *       gadget keeps serving the host. It requires
 *       CONFIG_MIDDLEWARE_SFC_NOR and returns IM_ERR_UNSUPPORTED when that
 *       option is disabled.
 */
error_code_t im_usb_example_gadget_mass_storage_nor_run(void);

/**
 * @brief Start the eMMC-backed USB device mass storage example.
 * @return IM_OK when the gadget is started (host enumeration may still be
 *         pending); IM_ERR_BUSY if already active or storage is in use;
 *         IM_ERR_NO_DEVICE if no device is available; IM_ERR_UNSUPPORTED for
 *         an unsupported board or media; IM_ERR_NOT_READY on USB initialization
 *         failure; otherwise an error from board/MSC initialization or claiming.
 * @note Requires the G32S107_FULL MSC1 eMMC configuration, MSC middleware and
 *       USB Mass Storage support. Call from thread context with the scheduler
 *       running; serialize run/stop calls and do not run another USB gadget.
 * @note Close local files, stop local storage access and unmount all eMMC DFS
 *       partitions before calling. The example keeps MSC running and holds an
 *       exclusive I/O claim until stop succeeds; do not bypass that claim.
 */
error_code_t im_usb_example_gadget_mass_storage_emmc_run(void);

/**
 * @brief Stop the eMMC USB gadget and release exclusive storage access.
 * @return IM_OK when stopped or already inactive; IM_ERR_BUSY if gadget
 *         cleanup cannot complete; otherwise an error from releasing the claim.
 * @note Available with the supported eMMC configuration. Call from thread
 *       context, outside USB storage callbacks, and serialize with run/stop.
 *       Safely eject on the host first; this function cannot flush host caches.
 * @note Waits for gadget teardown before releasing the claim. On failure, do
 *       not resume local storage access. Success leaves MSC running and does
 *       not mount DFS; use the mode API when the DFS example owns the device.
 */
error_code_t im_usb_example_gadget_mass_storage_emmc_stop(void);

/**
 * @brief Initialize DFS, then export eMMC as a USB disk with mode switching.
 * @return IM_OK when USB mode is started; IM_ERR_BUSY if already initialized
 *         or storage is in use; IM_ERR_UNSUPPORTED for an unsupported board or
 *         media; otherwise a filesystem, MSC or USB startup error.
 * @note Requires the supported eMMC USB configuration plus DFS_MSC_ADAPTER
 *       and DFS_ELMFAT. Call from thread context with the scheduler running,
 *       before other tasks access eMMC; do not start the raw example separately.
 * @note Tries to mount DFS, then unmounts it and claims eMMC for USB. An initial
 *       mount failure does not prevent USB export if storage can be claimed.
 *       Subsequent local access requires a successful switch to DFS mode and
 *       an ELM-compatible filesystem. Use im_usb_example_emmc_mode() to switch.
 * @note If initialization completes but the first USB switch fails, mode
 *       control remains available. Retry with emmc_mode usb, or try emmc_mode
 *       dfs to mount local filesystems; do not call this run function again.
 */
error_code_t im_usb_example_gadget_mass_storage_emmc_dfs_run(void);

/**
 * @brief Switch eMMC ownership after initializing the DFS example.
 * @param usb True for USB storage, false for local DFS access.
 * @return IM_OK on success; IM_ERR_NOT_READY if the example is not initialized
 *         or a device is not ready; IM_ERR_BUSY if local files/storage are busy
 *         or gadget cleanup cannot complete; IM_ERR_NOT_FOUND if no partition
 *         can be mounted; otherwise a mount, unmount, MSC or USB error.
 * @note Call from thread context after initializing the supported DFS example.
 *       Mode calls are serialized internally; do not mix them with direct
 *       eMMC run/stop calls. Stop local access and close files before switching
 *       to USB; safely eject on the host before switching to DFS.
 * @note USB and DFS access are mutually exclusive. Host open files cannot be
 *       detected here. Resume access only after the requested switch succeeds.
 */
error_code_t im_usb_example_emmc_mode(bool usb);

/** @brief Start the USB gadget CDC serial example. */
error_code_t im_usb_example_gadget_usb_serial_test(void);

/** @brief Start the USB gadget generic bulk example. */
error_code_t im_usb_example_gadget_generic_bulk_test(void);

/** @brief Start the USB gadget Android Open Accessory example. */
error_code_t im_usb_example_gadget_accessory_test(void);

/** @brief Start the USB gadget HID keyboard and mouse example. */
error_code_t im_usb_example_gadget_hid_keyboard_mouse_test(void);

/** @brief Start the USB gadget HID keyboard and mouse variant 2. */
error_code_t im_usb_example_gadget_hid_keyboard_mouse2_test(void);

/** @brief Start the USB gadget HID keyboard example. */
error_code_t im_usb_example_gadget_hid_keyboard_test(void);

/** @brief Start the USB gadget HID mouse example. */
error_code_t im_usb_example_gadget_hid_mouse_test(void);

/** @brief Start the USB gadget HID vendor example. */
error_code_t im_usb_example_gadget_hid_vendor_test(void);

/** @brief Start the USB gadget HID wakeup example. */
error_code_t im_usb_example_gadget_hid_wakeup_test(void);

/** @brief Start the USB gadget mass storage example. */
error_code_t im_usb_example_gadget_mass_storage_test(void);

/** @brief Start the USB gadget MTP example. */
error_code_t im_usb_example_gadget_mtp_test(void);

/** @brief Start the USB gadget NCM example. */
error_code_t im_usb_example_gadget_ncm_test(void);

/** @brief Start the USB gadget printer example. */
error_code_t im_usb_example_gadget_printer_test(void);

/** @brief Start the USB gadget RNDIS example. */
error_code_t im_usb_example_gadget_rndis_test(void);

/** @brief Start the USB gadget serial HID example. */
error_code_t im_usb_example_gadget_serial_hid_test(void);

/** @brief Start the USB gadget UAC audio example. */
error_code_t im_usb_example_gadget_uac_audio_test(void);

/** @brief Start the USB gadget UVC GC0308 camera example. */
error_code_t im_usb_example_gadget_uvc_gc0308_test(void);

/** @brief Start the USB gadget UVC HID example. */
error_code_t im_usb_example_gadget_uvc_hid_test(void);

/** @brief Start the USB gadget UVC N-sensor example. */
error_code_t im_usb_example_gadget_uvc_n_test(void);

/** @brief Start the USB gadget UVC CDC example. */
error_code_t im_usb_example_gadget_uvc_cdc_test(void);

/** @brief Start the USB gadget UVC example. */
error_code_t im_usb_example_gadget_uvc_test(void);

/** @brief Start the USB gadget UVC MJPEG example. */
error_code_t im_usb_example_gadget_uvc_mjpeg_test(void);

/** @brief Start the USB gadget WinUSB example. */
error_code_t im_usb_example_gadget_winusb_test(void);

/** @brief Start the USB host CDC ACM example. */
error_code_t im_usb_example_host_cdc_acm_test(void);

/** @brief Start the USB host CH341 example. */
error_code_t im_usb_example_host_ch341_test(void);

/** @brief Start the USB host HID vendor example. */
error_code_t im_usb_example_host_hid_vendor_test(void);

/** @brief Start the USB host HID mouse example. */
error_code_t im_usb_example_host_mouse_test(void);

/** @brief Start the USB host HID keyboard example. */
error_code_t im_usb_example_host_keyboard_test(void);

/** @brief Start the USB host UVC example. */
error_code_t im_usb_example_host_uvc_test(void);

/** @brief Start the USB host mass storage example. */
error_code_t im_usb_example_host_msc(void);

/** @brief Start the USB host cdc-ncm example. */
error_code_t im_usb_example_host_ncm(void);
#endif /* IM_USB_EXAMPLE_H */
