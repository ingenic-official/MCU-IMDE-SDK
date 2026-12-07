if(CONFIG_USB_GADGET_SERIAL)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_cdc_serial.c")
endif()

if(CONFIG_USB_GADGET_BULK)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_generic_bulk.c")
endif()

if(CONFIG_USB_GADGET_ACCESSORY)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_accessory.c")
endif()

if(CONFIG_USB_GADGET_HID)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_hid_keyboard_mouse.c"
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_hid_keyboard_mouse2.c"
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_hid_keyboard.c"
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_hid_mouse.c"
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_hid_vendor.c"
        )
endif()

if(CONFIG_USB_GADGET_HID_WAKEUP)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_hid_wakeup_keyboard.c")
endif()

if(CONFIG_USB_GADGET_SERIAL_HID)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_serial_keyboard.c")
endif()

if(CONFIG_USB_GADGET_MASS_STORAGE)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_mass_storage.c")
    if(CONFIG_MIDDLEWARE_SFC_NOR)
        target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
            "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_mass_storage_nor.c")
    endif()
    if(CONFIG_MIDDLEWARE_MSC)
        target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
            "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_mass_storage_emmc.c")
        if(CONFIG_DFS_MSC_ADAPTER AND CONFIG_DFS_ELMFAT)
            target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
                "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_mass_storage_emmc_dfs.c")
        endif()
    endif()
endif()

if(CONFIG_USB_GADGET_MTP)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_mtp.c")
endif()

if(CONFIG_USB_GADGET_PRINTER)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_printer.c")
endif()

if(CONFIG_USB_GADGET_RNDIS)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_rndis.c")
endif()

if(CONFIG_USB_GADGET_NCM)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_ncm.c")
endif()

if(CONFIG_USB_GADGET_UAC)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_uac.c")
endif()

if(CONFIG_USB_GADGET_UVC)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_uvc.c"
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_uvc_mjpeg.c")
    if(CONFIG_DEVICE_SENSOR_GC0308_DVP)
        target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
            "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_uvc_gc0308.c")
    endif()
endif()

if(CONFIG_USB_GADGET_UVC_N)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_uvc_n.c")
endif()

if(CONFIG_USB_GADGET_UVC_HID)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_uvc_hid.c")
endif()

if(CONFIG_USB_GADGET_UVC_CDC)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_uvc_serial.c")
endif()

if(CONFIG_USB_GADGET_WINUSB)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_gadget_winusb.c")
endif()
