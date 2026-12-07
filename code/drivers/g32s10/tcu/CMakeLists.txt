if(CONFIG_DRIVER_TCU)
    imde_component_register(NAME g32s10_tcu SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_tcu.c")
    imde_component_register_v0(NAME g32s10_tcu SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_tcu.c")
endif()
