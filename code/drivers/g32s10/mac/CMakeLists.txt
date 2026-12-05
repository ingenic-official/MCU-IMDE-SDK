if(CONFIG_DRIVER_MAC)
    imde_component_register(NAME g32s10_mac SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_mac.c")
endif()
