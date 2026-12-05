if(CONFIG_DRIVER_DTRNG)
    imde_component_register(NAME g32s10_dtrng SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_dtrng.c")
endif()
