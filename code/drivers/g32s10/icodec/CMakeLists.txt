if(CONFIG_DRIVER_ICODEC)
    imde_component_register(NAME g32s10_icodec SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_icodec.c")
endif()
