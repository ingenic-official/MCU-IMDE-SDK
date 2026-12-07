if(CONFIG_DRIVER_SFC)
    imde_component_register(NAME g32s10_sfc SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_sfc.c")
    imde_component_register_v0(NAME g32s10_sfc SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_sfc.c")
endif()
