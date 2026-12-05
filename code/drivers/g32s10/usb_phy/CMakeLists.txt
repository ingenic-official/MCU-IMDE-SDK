if(CONFIG_DRIVER_USB_PHY)
    imde_component_register(NAME g32s10_usb_phy SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_cpm_usb.c"
        "${CMAKE_CURRENT_LIST_DIR}/hal_usb_phy.c")
endif()
