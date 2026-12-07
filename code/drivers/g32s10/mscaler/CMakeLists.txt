if(CONFIG_DRIVER_MSCALER)
    imde_component_register(NAME g32s10_mscaler SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_mscaler.c")
endif()
