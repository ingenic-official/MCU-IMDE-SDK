if(CONFIG_USB_HOST_HID_KEYBOARD)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_host_keyboard.c")
endif()

if(CONFIG_USB_HOST_HID_MOUSE)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_host_mouse.c")
endif()

if(CONFIG_USB_HOST_HID_VENDOR)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_host_hid_vendor.c")
endif()

if(CONFIG_USB_HOST_CDC_ACM)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_host_cdc_acm.c")
endif()

if(CONFIG_USB_HOST_CH341)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_host_ch341.c")
endif()

if(CONFIG_USB_HOST_UVC)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_host_uvc.c")
endif()

if(CONFIG_USB_HOST_MASS_STORAGE)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_host_msc.c")
endif()

if(CONFIG_USB_HOST_CDC_NCM)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_usb_example_host_ncm.c")
endif()
