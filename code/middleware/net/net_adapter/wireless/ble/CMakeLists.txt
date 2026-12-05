if(CONFIG_MIDDLEWARE_NET_ADAPTER_BLE)
    target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}")

    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_ble.c")
endif()
