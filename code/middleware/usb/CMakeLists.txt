if(CONFIG_USB_DRIVER)
    set(_im_usb_sources
        "${CMAKE_CURRENT_LIST_DIR}/core.c"
        "${CMAKE_CURRENT_LIST_DIR}/core_intr.c"
        "${CMAKE_CURRENT_LIST_DIR}/platform.c"
        "${CMAKE_CURRENT_LIST_DIR}/params.c"
        "${CMAKE_CURRENT_LIST_DIR}/common.c"
        "${CMAKE_CURRENT_LIST_DIR}/utf8.c"
        "${CMAKE_CURRENT_LIST_DIR}/workqueue.c")

    set(_im_usb_requires "")
    set(_im_usb_include_dirs
        "${CMAKE_CURRENT_LIST_DIR}"
        "${CMAKE_CURRENT_LIST_DIR}/..")

    if(CONFIG_MIDDLEWARE_SHELL)
        list(APPEND _im_usb_include_dirs
            "${CMAKE_CURRENT_LIST_DIR}/../shell/include")
    endif()

    if(CONFIG_USB_IS_DEVICE)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/gadget.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/usbstring.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/config.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/epautoconf.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/composite.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/core.c")
    endif()

    if(CONFIG_USB_IS_HOST)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/hcd.c"
            "${CMAKE_CURRENT_LIST_DIR}/hcd_intr.c"
            "${CMAKE_CURRENT_LIST_DIR}/hcd_queue.c"
            "${CMAKE_CURRENT_LIST_DIR}/host/config.c"
            "${CMAKE_CURRENT_LIST_DIR}/host/hcd.c"
            "${CMAKE_CURRENT_LIST_DIR}/host/hub.c"
            "${CMAKE_CURRENT_LIST_DIR}/host/message.c"
            "${CMAKE_CURRENT_LIST_DIR}/host/urb.c"
            "${CMAKE_CURRENT_LIST_DIR}/host/usb.c")
    endif()

    if(CONFIG_USB_GADGET_SERIAL)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/gadget/serial/serial.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/serial/u_serial.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/serial/f_acm.c")
    endif()

    if(CONFIG_USB_GADGET_HID)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/gadget/hid/hid.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/hid/hid2.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/hid/f_hid.c")
    endif()

    if(CONFIG_USB_GADGET_HID_WAKEUP)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/gadget/hid_wakeup/hid.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/hid_wakeup/f_hid.c")
    endif()

    if(CONFIG_USB_GADGET_SERIAL_HID)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/gadget/cdc_hid/serial_hid.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/cdc_hid/u_serial.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/cdc_hid/f_acm.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/cdc_hid/f_hid.c")
    endif()

    if(CONFIG_USB_GADGET_UVC)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc/webcam.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc/f_uvc.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc/uvc_video.c")
    endif()

    if(CONFIG_USB_GADGET_UVC_N)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc_n/webcam.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc_n/f_uvc.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc_n/uvc_video.c")
    endif()

    if(CONFIG_USB_GADGET_UVC_HID)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc_hid/webcam_hid.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc_hid/f_uvc.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc_hid/uvc_video.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc_hid/f_hid.c")
    endif()

    if(CONFIG_USB_GADGET_BULK)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/gadget/generic_bulk/generic_bulk.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/generic_bulk/f_bulk.c")
    endif()

    if(CONFIG_USB_GADGET_ACCESSORY)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/gadget/accessory/accessory.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/accessory/f_accessory.c")
    endif()

    if(CONFIG_USB_GADGET_UAC)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uac1/audio.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uac1/f_uac1.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uac1/u_audio.c")
    endif()

    if(CONFIG_USB_GADGET_UVC_CDC)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc_cdc/webcam_cdc.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc_cdc/f_uvc.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc_cdc/uvc_video.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc_cdc/u_serial.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc_cdc/f_acm.c")
    endif()

    if(CONFIG_USB_GADGET_UVC_UAC)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc_uac1/webcam_uac1.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc_uac1/f_uvc.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc_uac1/uvc_video.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc_uac1/f_uac1.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc_uac1/u_audio.c")
    endif()

    if(CONFIG_USB_GADGET_UVC_N_UAC)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc_n_uac1/webcam_uac1.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc_n_uac1/f_uvc.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc_n_uac1/uvc_video.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc_n_uac1/f_uac1.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/uvc_n_uac1/u_audio.c")
    endif()

    if(CONFIG_USB_GADGET_MASS_STORAGE)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/gadget/mass_storage/mass_storage.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/mass_storage/f_mass_storage.c")
    endif()

    if(CONFIG_USB_GADGET_MTP)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/gadget/mtp/mtp.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/mtp/f_mtp.c")
    endif()

    if(CONFIG_USB_GADGET_PRINTER)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/gadget/printer/printer.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/printer/f_printer.c")
    endif()

    if(CONFIG_USB_GADGET_DISPLAY)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/gadget/display/display.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/display/f_display.c")
    endif()

    if(CONFIG_USB_GADGET_DISPLAY_AUDIO_HID)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/gadget/display_uac1_hid/display_uac1_hid.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/display_uac1_hid/f_display.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/display_uac1_hid/f_hid.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/display_uac1_hid/f_uac1.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/display_uac1_hid/u_audio.c")
    endif()

    if(CONFIG_USB_GADGET_RNDIS)
        if(NOT CONFIG_MIDDLEWARE_NET_LWIP)
            message(FATAL_ERROR
                "The USB RNDIS gadget requires CONFIG_MIDDLEWARE_NET_LWIP=y")
        endif()
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/gadget/rndis/f_rndis.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/rndis/rndis.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/rndis/u_ether.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/rndis/ether.c")
        list(APPEND _im_usb_requires im_net_lwip)
    endif()

    if(CONFIG_USB_GADGET_NCM)
        if(NOT CONFIG_MIDDLEWARE_NET_LWIP)
            message(FATAL_ERROR
                "The USB NCM gadget requires CONFIG_MIDDLEWARE_NET_LWIP=y")
        endif()
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/gadget/ncm/ncm.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/ncm/f_ncm.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/ncm/u_ether.c")
        list(APPEND _im_usb_requires im_net_lwip)
    endif()

    if(CONFIG_USB_GADGET_WINUSB)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/gadget/winusb/winusb.c"
            "${CMAKE_CURRENT_LIST_DIR}/gadget/winusb/f_winusb.c")
    endif()

    if(CONFIG_USB_HOST_HID_MOUSE)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/host/hid/usbmouse.c")
    endif()

    if(CONFIG_USB_HOST_HID_KEYBOARD)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/host/hid/usbkbd.c")
    endif()

    if(CONFIG_USB_HOST_HID_VENDOR)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/host/hid/usb_hid_vendor.c")
    endif()

    if(CONFIG_USB_HOST_CDC_ACM)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/host/cdc-acm/cdc-acm.c")
    endif()

    if(CONFIG_USB_HOST_CDC_NCM)
        if(NOT CONFIG_MIDDLEWARE_NET_LWIP)
            message(FATAL_ERROR
                "The USB NCM host driver requires CONFIG_MIDDLEWARE_NET_LWIP=y")
        endif()
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/host/cdc-ncm/cdc-ncm.c"
            "${CMAKE_CURRENT_LIST_DIR}/host/cdc-ncm/cdc-ncm-rx.c"
            "${CMAKE_CURRENT_LIST_DIR}/host/cdc-ncm/cdc-ncm-tx.c"
            "${CMAKE_CURRENT_LIST_DIR}/host/cdc-ncm/cdc-ncm-ntb.c"
            "${CMAKE_CURRENT_LIST_DIR}/host/cdc-ncm/cdc-ncm-netif.c"
            "${CMAKE_CURRENT_LIST_DIR}/host/cdc-ncm/cdc-ncm-debug.c"
            "${CMAKE_CURRENT_LIST_DIR}/host/cdc-ncm/cdc-ncm-ra.c")
        list(APPEND _im_usb_requires im_net_lwip)
    endif()

    if(CONFIG_USB_HOST_CH341)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/host/ch341/ch341.c")
    endif()

    if(CONFIG_USB_HOST_UVC)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/host/uvc/uvc.c"
            "${CMAKE_CURRENT_LIST_DIR}/host/uvc/uvc_driver.c"
            "${CMAKE_CURRENT_LIST_DIR}/host/uvc/uvc_queue.c"
            "${CMAKE_CURRENT_LIST_DIR}/host/uvc/uvc_status.c"
            "${CMAKE_CURRENT_LIST_DIR}/host/uvc/uvc_video.c")
    endif()

    if(CONFIG_USB_HOST_MASS_STORAGE)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/host/storage/protocol.c"
            "${CMAKE_CURRENT_LIST_DIR}/host/storage/scsiglue.c"
            "${CMAKE_CURRENT_LIST_DIR}/host/storage/storage.c"
            "${CMAKE_CURRENT_LIST_DIR}/host/storage/transport.c")
    endif()

    if(CONFIG_USB_HOST_MASS_STORAGE_AUTO_MOUNT)
        list(APPEND _im_usb_sources
            "${CMAKE_CURRENT_LIST_DIR}/host/storage/partition/partition.c")
        list(APPEND _im_usb_requires im_storage dfs)
    endif()

    imde_component_register(NAME im_usb
        SRCS ${_im_usb_sources}
        REQUIRES ${_im_usb_requires}
        INCLUDE_DIRS ${_im_usb_include_dirs})
endif()
