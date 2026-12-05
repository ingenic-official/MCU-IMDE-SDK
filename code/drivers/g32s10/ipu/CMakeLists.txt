if(CONFIG_DRIVER_IPU)
    imde_component_register(NAME g32s10_ipu SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_ipu.c")
endif()
