if(NOT CONFIG_USB_DRIVER)
    message(FATAL_ERROR "The usb example requires CONFIG_USB_DRIVER=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
