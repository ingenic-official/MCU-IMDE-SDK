if(CONFIG_DRIVER_AES)
    imde_component_register(NAME g32s10_aes SRCS
        "${CMAKE_CURRENT_LIST_DIR}/hal_aes.c"
        REQUIRES g32s10_cpm)
endif()
