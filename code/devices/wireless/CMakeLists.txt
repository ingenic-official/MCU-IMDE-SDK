if(CONFIG_DEVICE_WIRELESS)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_wireless_device_power_control.c")

    if(CONFIG_WIRELESS_SKW6621)
        include("${CMAKE_CURRENT_LIST_DIR}/skw6621/CMakeLists.txt")
    endif()
    if(CONFIG_WIRELESS_ATBM)
        include("${CMAKE_CURRENT_LIST_DIR}/atbm6162/CMakeLists.txt")
    endif()
endif()
