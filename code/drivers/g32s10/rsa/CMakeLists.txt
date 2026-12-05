if(CONFIG_DRIVER_RSA)
    imde_component_register(NAME g32s10_rsa SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_rsa.c")
endif()
