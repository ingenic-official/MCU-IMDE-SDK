if(CONFIG_DRIVER_CAN)
    imde_component_register(NAME g32s10_can SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_can.c")
endif()
