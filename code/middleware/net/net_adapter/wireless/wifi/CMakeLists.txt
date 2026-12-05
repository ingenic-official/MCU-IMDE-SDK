if(CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI)
    target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}")

    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_net_wifi.c")

    imde_component_register(NAME im_net_adapter
        REQUIRES im_net im_net_lwip im_msc)
endif()
